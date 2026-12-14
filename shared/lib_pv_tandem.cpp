#include "lib_pv_tandem.h"

#include "lib_util.h"
#include "../ssc/core.h"
#include "../rapidjson/document.h"
#include "../rapidjson/error/en.h"
#include "../rapidjson/istreamwrapper.h"
#include "../rapidjson/stringbuffer.h"
#include "../rapidjson/writer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>

namespace
{
    class temporary_file_t
    {
    public:
        explicit temporary_file_t(const std::string& prefix)
        {
            static std::atomic<unsigned long long> sequence{ 0 };
            static std::mt19937_64 random_engine{ std::random_device{}() };
            static std::mutex random_mutex;

            const auto directory = std::filesystem::temp_directory_path();
            for (int attempt = 0; attempt < 64; ++attempt)
            {
                unsigned long long random_value;
                {
                    std::lock_guard<std::mutex> lock(random_mutex);
                    random_value = random_engine();
                }
                const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
                std::ostringstream name;
                name << prefix << "_" << tick << "_" << sequence++ << "_" << random_value << ".json";
                m_path = directory / name.str();
                if (std::filesystem::exists(m_path))
                    continue;

                std::ofstream file(m_path, std::ios::binary | std::ios::out);
                if (file)
                    return;
            }
            throw std::runtime_error("could not create a temporary tandem worker file");
        }

        ~temporary_file_t()
        {
            std::error_code error;
            std::filesystem::remove(m_path, error);
        }

        const std::filesystem::path& path() const { return m_path; }

    private:
        std::filesystem::path m_path;
    };

    class tandem_process_t : public util::sync_piped_process
    {
    public:
        void on_stdout(const std::string&) override {}
    };

    std::string quote_argument(const std::string& argument)
    {
#ifdef _WIN32
        std::string quoted = "\"";
        size_t backslashes = 0;
        for (char character : argument)
        {
            if (character == '\\')
            {
                ++backslashes;
            }
            else if (character == '"')
            {
                quoted.append(backslashes * 2 + 1, '\\');
                quoted += '"';
                backslashes = 0;
            }
            else
            {
                quoted.append(backslashes, '\\');
                quoted += character;
                backslashes = 0;
            }
        }
        quoted.append(backslashes * 2, '\\');
        quoted += '"';
        return quoted;
#else
        std::string quoted = "'";
        for (char character : argument)
        {
            if (character == '\'')
                quoted += "'\\''";
            else
                quoted += character;
        }
        quoted += "'";
        return quoted;
#endif
    }

    void add_string(
        rapidjson::Value& object,
        const char* key,
        const std::string& value,
        rapidjson::Document::AllocatorType& allocator)
    {
        rapidjson::Value json_value;
        json_value.SetString(value.c_str(), static_cast<rapidjson::SizeType>(value.size()), allocator);
        object.AddMember(rapidjson::StringRef(key), json_value, allocator);
    }

    const rapidjson::Value& required_member(
        const rapidjson::Value& object,
        const char* key,
        const std::string& cm_name)
    {
        if (!object.IsObject() || !object.HasMember(key))
            throw exec_error(cm_name, std::string("Tandem worker response is missing '") + key + "'.");
        return object[key];
    }

    double read_number(const rapidjson::Value& value, const std::string& label, const std::string& cm_name)
    {
        if (!value.IsNumber() || !std::isfinite(value.GetDouble()))
            throw exec_error(cm_name, "Tandem worker returned an invalid " + label + ".");
        return value.GetDouble();
    }

    int read_integer(const rapidjson::Value& value, const std::string& label, const std::string& cm_name)
    {
        if (!value.IsInt())
            throw exec_error(cm_name, "Tandem worker returned an invalid " + label + ".");
        return value.GetInt();
    }

    std::vector<double> read_number_array(
        const rapidjson::Value& value,
        const std::string& label,
        const std::string& cm_name,
        size_t expected_size)
    {
        if (!value.IsArray() || value.Size() != expected_size)
            throw exec_error(cm_name, "Tandem worker returned an invalid " + label + " record count.");

        std::vector<double> result;
        result.reserve(value.Size());
        for (rapidjson::SizeType i = 0; i < value.Size(); ++i)
            result.push_back(read_number(value[i], label, cm_name));
        return result;
    }

    std::vector<int> read_integer_array(
        const rapidjson::Value& value,
        const std::string& label,
        const std::string& cm_name,
        size_t expected_size)
    {
        if (!value.IsArray() || value.Size() != expected_size)
            throw exec_error(cm_name, "Tandem worker returned an invalid " + label + " record count.");

        std::vector<int> result;
        result.reserve(value.Size());
        for (rapidjson::SizeType i = 0; i < value.Size(); ++i)
            result.push_back(read_integer(value[i], label, cm_name));
        return result;
    }

    std::vector<std::vector<double>> read_curve_array(
        const rapidjson::Value& value,
        const std::string& label,
        const std::string& cm_name,
        size_t expected_size)
    {
        if (!value.IsArray() || value.Size() != expected_size)
            throw exec_error(cm_name, "Tandem worker returned an invalid " + label + " record count.");

        std::vector<std::vector<double>> result;
        result.reserve(value.Size());
        for (rapidjson::SizeType row = 0; row < value.Size(); ++row)
        {
            if (!value[row].IsArray())
                throw exec_error(cm_name, "Tandem worker returned an invalid " + label + " curve.");
            std::vector<double> curve;
            curve.reserve(value[row].Size());
            for (rapidjson::SizeType point = 0; point < value[row].Size(); ++point)
            {
                double number = read_number(value[row][point], label, cm_name);
                if (number < 0.0)
                    throw exec_error(cm_name, "Tandem worker returned a negative value in " + label + ".");
                curve.push_back(number);
            }
            result.push_back(std::move(curve));
        }
        return result;
    }

    tandem_worker_result_t parse_worker_response(
        rapidjson::Document& document,
        const std::string& cm_name)
    {
        if (!document.IsObject())
            throw exec_error(cm_name, "Tandem worker response must be a JSON object.");

        const rapidjson::Value& status = required_member(document, "status", cm_name);
        if (!status.IsString())
            throw exec_error(cm_name, "Tandem worker returned an invalid status.");
        if (std::string(status.GetString()) != "success")
        {
            const rapidjson::Value& message = required_member(document, "message", cm_name);
            throw exec_error(cm_name, std::string("Tandem worker failed: ") + (message.IsString() ? message.GetString() : "unknown error"));
        }

        if (read_integer(required_member(document, "protocol_version", cm_name), "protocol version", cm_name) != 1)
            throw exec_error(cm_name, "Tandem worker protocol version is not supported.");

        tandem_worker_result_t result;
        int record_count = read_integer(required_member(document, "record_count", cm_name), "record count", cm_name);
        if (record_count < 2)
            throw exec_error(cm_name, "Tandem worker must return at least two records.");
        result.record_count = static_cast<size_t>(record_count);
        result.timestep_hours = read_number(required_member(document, "timestep_hours", cm_name), "timestep", cm_name);
        if (result.timestep_hours <= 0.0)
            throw exec_error(cm_name, "Tandem worker returned a non-positive timestep.");

        const rapidjson::Value& calendar = required_member(document, "calendar", cm_name);
        result.month = read_integer_array(required_member(calendar, "month", cm_name), "month", cm_name, result.record_count);
        result.day = read_integer_array(required_member(calendar, "day", cm_name), "day", cm_name, result.record_count);
        result.hour = read_integer_array(required_member(calendar, "hour", cm_name), "hour", cm_name, result.record_count);
        result.minute = read_integer_array(required_member(calendar, "minute", cm_name), "minute", cm_name, result.record_count);

        const rapidjson::Value& dc = required_member(document, "dc", cm_name);
        result.voltage_mpp_v = read_number_array(required_member(dc, "voltage_mpp_v", cm_name), "MPP voltage", cm_name, result.record_count);
        result.current_mpp_a = read_number_array(required_member(dc, "current_mpp_a", cm_name), "MPP current", cm_name, result.record_count);
        result.power_mpp_kw = read_number_array(required_member(dc, "power_mpp_kw", cm_name), "MPP power", cm_name, result.record_count);
        result.voltage_oc_v = read_number_array(required_member(dc, "voltage_oc_v", cm_name), "open-circuit voltage", cm_name, result.record_count);
        result.current_sc_a = read_number_array(required_member(dc, "current_sc_a", cm_name), "short-circuit current", cm_name, result.record_count);
        const rapidjson::Value& iv_curve = required_member(dc, "iv_curve", cm_name);
        result.iv_voltage_v = read_curve_array(required_member(iv_curve, "voltage_v", cm_name), "IV voltage", cm_name, result.record_count);
        result.iv_current_a = read_curve_array(required_member(iv_curve, "current_a", cm_name), "IV current", cm_name, result.record_count);
        for (size_t i = 0; i < result.record_count; ++i)
        {
            if (result.iv_voltage_v[i].size() != result.iv_current_a[i].size())
                throw exec_error(cm_name, "Tandem worker returned mismatched IV curve arrays.");
            if (result.voltage_mpp_v[i] < 0.0 || result.current_mpp_a[i] < 0.0
                || result.power_mpp_kw[i] < 0.0 || result.voltage_oc_v[i] < 0.0
                || result.current_sc_a[i] < 0.0)
                throw exec_error(cm_name, "Tandem worker returned negative DC output.");
        }

        result.cell_temperature_c = read_number_array(
            required_member(document, "cell_temperature_c", cm_name),
            "cell temperature",
            cm_name,
            result.record_count);
        result.spectral_irradiance_w_m2 = read_number_array(
            required_member(document, "spectral_irradiance_w_m2", cm_name),
            "spectral irradiance",
            cm_name,
            result.record_count);

        const rapidjson::Value& module_stc = required_member(document, "module_stc", cm_name);
        result.module_voltage_mpp_stc_v = read_number(required_member(module_stc, "voltage_mpp_v", cm_name), "STC module MPP voltage", cm_name);
        result.module_current_mpp_stc_a = read_number(required_member(module_stc, "current_mpp_a", cm_name), "STC module MPP current", cm_name);
        result.module_voltage_oc_stc_v = read_number(required_member(module_stc, "voltage_oc_v", cm_name), "STC module open-circuit voltage", cm_name);
        result.module_current_sc_stc_a = read_number(required_member(module_stc, "current_sc_a", cm_name), "STC module short-circuit current", cm_name);
        result.module_power_mpp_stc_w = read_number(required_member(module_stc, "power_mpp_w", cm_name), "STC module MPP power", cm_name);
        result.dc_capacity_stc_kw = read_number(required_member(document, "dc_capacity_stc_kw", cm_name), "STC DC capacity", cm_name);
        if (result.module_voltage_mpp_stc_v <= 0.0 || result.module_current_mpp_stc_a <= 0.0
            || result.module_voltage_oc_stc_v <= 0.0 || result.module_current_sc_stc_a <= 0.0
            || result.module_power_mpp_stc_w <= 0.0 || result.dc_capacity_stc_kw <= 0.0)
            throw exec_error(cm_name, "Tandem worker returned non-positive STC module characteristics.");

        return result;
    }

    rapidjson::Document make_worker_request(
        const std::string& device_name,
        const std::string& spectral_weather_path,
        double module_active_area_m2,
        int cells_per_module,
        int modules_per_string,
        int string_count)
    {
        rapidjson::Document request;
        request.SetObject();
        auto& allocator = request.GetAllocator();
        add_string(request, "device_name", device_name, allocator);
        add_string(request, "spectral_weather_file", spectral_weather_path, allocator);

        rapidjson::Value plant(rapidjson::kObjectType);
        plant.AddMember("module_active_area_m2", module_active_area_m2, allocator);
        plant.AddMember("cells_per_module", cells_per_module, allocator);
        plant.AddMember("modules_per_string", modules_per_string, allocator);
        plant.AddMember("string_count", string_count, allocator);
        request.AddMember("plant", plant, allocator);
        return request;
    }

    void write_json_file(const std::filesystem::path& path, const rapidjson::Document& document, const std::string& cm_name)
    {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        if (!document.Accept(writer))
            throw exec_error(cm_name, "Could not serialize tandem worker request.");

        std::ofstream file(path, std::ios::binary | std::ios::out | std::ios::trunc);
        if (!file)
            throw exec_error(cm_name, "Could not open temporary tandem worker request file.");
        file.write(buffer.GetString(), static_cast<std::streamsize>(buffer.GetSize()));
        if (!file)
            throw exec_error(cm_name, "Could not write temporary tandem worker request file.");
    }
}

tandem_worker_result_t run_tandem_dc_worker(
    const std::string& worker_path,
    const std::string& device_name,
    const std::string& spectral_weather_path,
    double module_active_area_m2,
    int cells_per_module,
    int modules_per_string,
    int string_count,
    const std::string& cm_name)
{
    if (!util::file_exists(worker_path.c_str()))
        throw exec_error(cm_name, "Tandem DC worker executable was not found: " + worker_path);
    if (device_name.empty())
        throw exec_error(cm_name, "Tandem device name must not be empty.");
    if (spectral_weather_path.empty() || !util::file_exists(spectral_weather_path.c_str()))
        throw exec_error(cm_name, "Tandem spectral weather file was not found: " + spectral_weather_path);
    if (!std::isfinite(module_active_area_m2) || module_active_area_m2 <= 0.0)
        throw exec_error(cm_name, "Tandem module active area must be a positive finite number.");
    if (cells_per_module <= 0 || modules_per_string <= 0 || string_count <= 0)
        throw exec_error(cm_name, "Tandem cells per module, modules per string, and string count must be positive.");

    temporary_file_t request_file("petcore_tandem_request");
    temporary_file_t response_file("petcore_tandem_response");
    rapidjson::Document request = make_worker_request(
        device_name,
        spectral_weather_path,
        module_active_area_m2,
        cells_per_module,
        modules_per_string,
        string_count);
    write_json_file(request_file.path(), request, cm_name);

    const std::string command = quote_argument(worker_path)
        + " --input " + quote_argument(request_file.path().string())
        + " --output " + quote_argument(response_file.path().string());
    tandem_process_t process;
    const int exit_code = process.spawn(command);

    std::ifstream response_stream(response_file.path(), std::ios::binary);
    if (!response_stream)
        throw exec_error(cm_name, util::format("Tandem DC worker produced no response (exit code %d).", exit_code));

    rapidjson::IStreamWrapper wrapper(response_stream);
    rapidjson::Document response;
    response.ParseStream(wrapper);
    if (response.HasParseError())
        throw exec_error(cm_name, std::string("Could not parse tandem worker response: ") + rapidjson::GetParseError_En(response.GetParseError()));

    tandem_worker_result_t result = parse_worker_response(response, cm_name);
    if (exit_code != 0)
        throw exec_error(cm_name, util::format("Tandem DC worker exited with code %d.", exit_code));
    return result;
}

void tandem_module_t::set_data(
    tandem_worker_result_t result,
    double module_active_area_m2,
    int modules_per_string,
    int string_count)
{
    if (modules_per_string <= 0 || string_count <= 0 || module_active_area_m2 <= 0.0)
        throw std::invalid_argument("Tandem module geometry must be positive.");
    if (result.record_count == 0)
        throw std::invalid_argument("Tandem worker response must contain records.");

    m_area_m2 = module_active_area_m2;
    m_vmp_ref = result.module_voltage_mpp_stc_v;
    m_imp_ref = result.module_current_mpp_stc_a;
    m_voc_ref = result.module_voltage_oc_stc_v;
    m_isc_ref = result.module_current_sc_stc_a;
    m_timestep_hours = result.timestep_hours;
    m_month = std::move(result.month);
    m_day = std::move(result.day);
    m_hour = std::move(result.hour);
    m_minute = std::move(result.minute);
    m_cell_temperature_c = std::move(result.cell_temperature_c);
    m_spectral_irradiance_w_m2 = std::move(result.spectral_irradiance_w_m2);
    m_voltage_mpp_v.reserve(result.record_count);
    m_current_mpp_a.reserve(result.record_count);
    m_voltage_oc_v.reserve(result.record_count);
    m_current_sc_a.reserve(result.record_count);
    m_iv_voltage_v.reserve(result.record_count);
    m_iv_current_a.reserve(result.record_count);

    for (size_t record = 0; record < result.record_count; ++record)
    {
        m_voltage_mpp_v.push_back(result.voltage_mpp_v[record] / modules_per_string);
        m_current_mpp_a.push_back(result.current_mpp_a[record] / string_count);
        m_voltage_oc_v.push_back(result.voltage_oc_v[record] / modules_per_string);
        m_current_sc_a.push_back(result.current_sc_a[record] / string_count);

        std::vector<double> voltage;
        std::vector<double> current;
        voltage.reserve(result.iv_voltage_v[record].size());
        current.reserve(result.iv_current_a[record].size());
        for (size_t point = 0; point < result.iv_voltage_v[record].size(); ++point)
        {
            voltage.push_back(result.iv_voltage_v[record][point] / modules_per_string);
            current.push_back(result.iv_current_a[record][point] / string_count);
            if (point > 0 && voltage[point] <= voltage[point - 1])
                throw std::invalid_argument("Tandem worker IV voltages must be strictly increasing.");
        }
        m_iv_voltage_v.push_back(std::move(voltage));
        m_iv_current_a.push_back(std::move(current));
    }

    if (m_month.size() != result.record_count || m_day.size() != result.record_count
        || m_hour.size() != result.record_count || m_minute.size() != result.record_count
        || m_cell_temperature_c.size() != result.record_count
        || m_spectral_irradiance_w_m2.size() != result.record_count)
        throw std::invalid_argument("Tandem worker metadata arrays must match the record count.");
    m_record = 0;
}

size_t tandem_module_t::record_count() const
{
    return m_voltage_mpp_v.size();
}

double tandem_module_t::timestep_hours() const
{
    return m_timestep_hours;
}

bool tandem_module_t::calendar_matches(size_t record, int month, int day, int hour, double minute) const
{
    return record < record_count()
        && m_month[record] == month
        && m_day[record] == day
        && m_hour[record] == hour
        && std::abs(m_minute[record] - minute) < 1e-6;
}

void tandem_module_t::set_record(size_t record)
{
    m_record = record;
}

double tandem_module_t::cell_temperature() const
{
    return m_record < m_cell_temperature_c.size()
        ? m_cell_temperature_c[m_record]
        : std::numeric_limits<double>::quiet_NaN();
}

double tandem_module_t::AreaRef() const { return m_area_m2; }
double tandem_module_t::VmpRef() const { return m_vmp_ref; }
double tandem_module_t::ImpRef() const { return m_imp_ref; }
double tandem_module_t::VocRef() const { return m_voc_ref; }
double tandem_module_t::IscRef() const { return m_isc_ref; }

double tandem_module_t::current_at_voltage(size_t record, double voltage) const
{
    if (record >= record_count())
        return std::numeric_limits<double>::quiet_NaN();
    if (voltage <= 0.0)
        return m_current_sc_a[record];
    if (voltage >= m_voltage_oc_v[record])
        return 0.0;

    const auto& curve_voltage = m_iv_voltage_v[record];
    const auto& curve_current = m_iv_current_a[record];
    if (curve_voltage.empty())
        return 0.0;
    if (voltage <= curve_voltage.front())
        return m_current_sc_a[record];
    if (voltage >= curve_voltage.back())
    {
        const double voltage_span = m_voltage_oc_v[record] - curve_voltage.back();
        if (voltage_span <= 0.0)
            return 0.0;
        return curve_current.back() * (m_voltage_oc_v[record] - voltage) / voltage_span;
    }

    const auto upper = std::lower_bound(curve_voltage.begin(), curve_voltage.end(), voltage);
    const size_t high = static_cast<size_t>(upper - curve_voltage.begin());
    const size_t low = high - 1;
    const double fraction = (voltage - curve_voltage[low]) / (curve_voltage[high] - curve_voltage[low]);
    return curve_current[low] + fraction * (curve_current[high] - curve_current[low]);
}

bool tandem_module_t::operator()(pvinput_t const& input, double TcellC, double opvoltage, pvoutput_t& output) const
{
    if (m_record >= record_count())
    {
        m_err = "Tandem module record index is out of range.";
        return false;
    }

    const double voltage = opvoltage < 0.0 ? m_voltage_mpp_v[m_record] : opvoltage;
    const double current = opvoltage < 0.0
        ? m_current_mpp_a[m_record]
        : current_at_voltage(m_record, opvoltage);
    if (!std::isfinite(voltage) || !std::isfinite(current) || voltage < 0.0 || current < 0.0)
    {
        m_err = "Tandem module returned a non-finite or negative operating point.";
        return false;
    }

    const double power = voltage * current;
    const double irradiance = m_spectral_irradiance_w_m2[m_record];
    output.Power = power;
    output.Voltage = voltage;
    output.Current = current;
    output.Efficiency = irradiance > 0.0 ? power / (irradiance * m_area_m2) : 0.0;
    output.Voc_oper = m_voltage_oc_v[m_record];
    output.Isc_oper = m_current_sc_a[m_record];
    output.CellTemp = TcellC;
    output.AOIModifier = 1.0;
    (void)input;
    return true;
}
