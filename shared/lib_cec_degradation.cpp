#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include "lib_cec_degradation.h"
#include "lib_util.h"

#ifdef _WIN32
#define CEC_DEGRADATION_BINARY "cec_degradation.exe"
#elif defined(__APPLE__)
#if defined(__arm64__) || defined(__aarch64__)
#define CEC_DEGRADATION_BINARY "cec_degradation_arm64.bin"
#elif defined(__x86_64__)
#define CEC_DEGRADATION_BINARY "cec_degradation_x86_64.bin"
#else
#error "Unsupported macOS architecture for the CEC degradation worker"
#endif
#else
#define CEC_DEGRADATION_BINARY "cec_degradation.bin"
#endif

namespace {
int cec_worker_module_anchor;

std::filesystem::path cec_worker_executable_path()
{
    std::filesystem::path ssc_module_path;
#ifdef _WIN32
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&cec_worker_module_anchor), &module))
        throw std::runtime_error("Cannot locate the SSC module for the CEC degradation worker");

    std::vector<wchar_t> module_path(512);
    for (;;) {
        const DWORD length = GetModuleFileNameW(module, module_path.data(), static_cast<DWORD>(module_path.size()));
        if (length == 0)
            throw std::runtime_error("Cannot read the SSC module path for the CEC degradation worker");
        if (length < module_path.size()) {
            ssc_module_path = std::filesystem::path(std::wstring(module_path.data(), length)).parent_path();
            break;
        }
        if (module_path.size() >= 32768)
            throw std::runtime_error("SSC module path is too long to locate the CEC degradation worker");
        module_path.resize(module_path.size() * 2);
    }
#else
    Dl_info module_info{};
    if (dladdr(&cec_worker_module_anchor, &module_info) == 0 || !module_info.dli_fname)
        throw std::runtime_error("Cannot locate the SSC module for the CEC degradation worker");
    ssc_module_path = std::filesystem::path(module_info.dli_fname).parent_path();
#endif

    const auto sam_worker = (ssc_module_path.parent_path() / "runtime" / "bin" / CEC_DEGRADATION_BINARY).lexically_normal();
    const auto ssc_worker = ssc_module_path / CEC_DEGRADATION_BINARY;
    if (std::filesystem::is_regular_file(sam_worker))
        return sam_worker;
    if (std::filesystem::is_regular_file(ssc_worker))
        return ssc_worker;
    throw std::runtime_error("CEC degradation executable does not exist: checked " +
        sam_worker.string() + " and " + ssc_worker.string());
}

class CecWorkerDirectory
{
public:
    std::filesystem::path path;

    CecWorkerDirectory()
    {
        std::random_device random;
        for (int attempt = 0; attempt < 64; ++attempt) {
            path = std::filesystem::temp_directory_path() / ("ssc-cec-" + std::to_string(random()));
            if (std::filesystem::create_directory(path)) return;
        }
        throw std::runtime_error("Cannot create a temporary CEC worker directory");
    }

    ~CecWorkerDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

std::string cec_worker_argument(const std::string& value)
{
#ifdef _WIN32
    if (value.find('"') != std::string::npos)
        throw std::runtime_error("Invalid quote in CEC worker path");
    return "\"" + value + "\"";
#else
    std::string quoted = "'";
    for (char character : value)
        quoted += character == '\'' ? "'\"'\"'" : std::string(1, character);
    return quoted + "'";
#endif
}

class CecWorkerProcess : public util::sync_piped_process
{
public:
    void on_stdout(const std::string&) override {}
};
}

std::vector<cec6par_module_t> solve_cec_degradation(const cec_degradation_input_t& input)
{
    if (input.analysis_period < 1)
        throw std::runtime_error("analysis_period must be positive");

    const size_t years = static_cast<size_t>(input.analysis_period);
    if (input.voltage_degradation.size() != 1 && input.voltage_degradation.size() != years)
        throw std::runtime_error("voltage_degradation must contain one or analysis_period entries");
    if (input.current_degradation.size() != 1 && input.current_degradation.size() != years)
        throw std::runtime_error("current_degradation must contain one or analysis_period entries");

    const bool voltageFlatZero = std::all_of(input.voltage_degradation.begin(), input.voltage_degradation.end(),
        [](double value) { return value == 0.0; });
    const bool currentFlatZero = std::all_of(input.current_degradation.begin(), input.current_degradation.end(),
        [](double value) { return value == 0.0; });
    if (voltageFlatZero && currentFlatZero)
        return std::vector<cec6par_module_t>(years, input.baseline);

    const auto executable = cec_worker_executable_path();

    rapidjson::Document request;
    request.SetObject();
    rapidjson::Document::AllocatorType& allocator = request.GetAllocator();
    request.AddMember("analysis_period", input.analysis_period, allocator);

    const std::vector<double>* schedules[] = { &input.voltage_degradation, &input.current_degradation };
    const char* json_names[] = { "V_deg", "I_deg" };
    for (size_t index = 0; index < 2; ++index) {
        const std::vector<double>& schedule = *schedules[index];
        rapidjson::Value rates(rapidjson::kArrayType);
        for (double value : schedule) {
            if (!std::isfinite(value) || value < 0 || value >= 100)
                throw std::runtime_error(std::string(json_names[index]) + " must contain finite percentages in [0, 100)");
            rates.PushBack(value, allocator);
        }
        if (schedule.size() > 1 && schedule.front() != 0)
            throw std::runtime_error(std::string(json_names[index]) + " must start with zero for the baseline year");
        request.AddMember(rapidjson::Value(json_names[index], allocator).Move(), rates, allocator);
    }

    const cec6par_module_t& baseline = input.baseline;
    rapidjson::Value module(rapidjson::kObjectType);
    const char* keys[] = { "Vmp", "Imp", "Voc", "Isc", "a", "IL", "Io", "Rs", "Rsh", "Adj", "alpha_sc", "beta_oc", "gamma_pmp" };
    const double values[] = { baseline.Vmp, baseline.Imp, baseline.Voc, baseline.Isc,
        baseline.a, baseline.Il, baseline.Io, baseline.Rs, baseline.Rsh, baseline.Adj,
        baseline.alpha_isc, baseline.beta_voc, input.gamma_pmp };
    for (size_t index = 0; index < 13; ++index) {
        if (!std::isfinite(values[index]))
            throw std::runtime_error(std::string("Nonfinite CEC input: ") + keys[index]);
        module.AddMember(rapidjson::Value(keys[index], allocator).Move(), values[index], allocator);
    }
    request.AddMember("cec_model", module, allocator);

    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    if (!request.Accept(writer))
        throw std::runtime_error("Could not serialize CEC degradation request");

    CecWorkerDirectory directory;
    const std::filesystem::path input_path = directory.path / "request.json";
    const std::filesystem::path output_path = directory.path / "response.json";

    {
        std::ofstream stream(input_path, std::ios::binary);
        stream << buffer.GetString();
        stream.close();
        if (!stream) throw std::runtime_error("Could not write CEC degradation request");
    }

    CecWorkerProcess process;
    const int exit_code = process.spawn(cec_worker_argument(executable.string()) +
        " --input " + cec_worker_argument(input_path.string()) +
        " --output " + cec_worker_argument(output_path.string()));

    std::ifstream stream(output_path, std::ios::binary);
    const std::string payload((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    rapidjson::Document response;
    response.Parse(payload.c_str());
    if (response.HasParseError() || !response.IsObject() || !response.HasMember("status") || !response["status"].IsString())
        throw std::runtime_error("CEC degradation worker returned no valid JSON response (exit " + std::to_string(exit_code) + ")");
    if (std::string(response["status"].GetString()) != "success") {
        const std::string message = response.HasMember("message") && response["message"].IsString()
            ? response["message"].GetString() : "Unknown worker error";
        throw std::runtime_error("CEC degradation worker: " + message);
    }
    if (exit_code != 0 || !response.HasMember("years") || !response["years"].IsArray() ||
        response["years"].Size() != static_cast<rapidjson::SizeType>(years))
        throw std::runtime_error("CEC degradation worker failed or returned the wrong number of years");

    std::vector<cec6par_module_t> models(years, baseline);
    for (size_t year = 0; year < years; ++year) {
        const rapidjson::Value& row = response["years"][year];
        if (!row.IsObject() || !row.HasMember("year") || !row["year"].IsInt() || row["year"].GetInt() != year + 1)
            throw std::runtime_error("CEC degradation worker returned an invalid year index");

        double* fields[] = { &models[year].Vmp, &models[year].Imp, &models[year].Voc, &models[year].Isc,
            &models[year].a, &models[year].Il, &models[year].Io, &models[year].Rs, &models[year].Rsh,
            &models[year].Adj, &models[year].alpha_isc, &models[year].beta_voc };
        for (size_t index = 0; index < 12; ++index) {
            if (!row.HasMember(keys[index]) || !row[keys[index]].IsNumber() || !std::isfinite(row[keys[index]].GetDouble()))
                throw std::runtime_error(std::string("Invalid CEC worker result: ") + keys[index]);
            *fields[index] = row[keys[index]].GetDouble();
        }

        const cec6par_module_t& model = models[year];
        if (model.Vmp <= 0 || model.Imp <= 0 || model.Voc <= model.Vmp || model.Isc < model.Imp ||
            model.a <= 0 || model.Il <= 0 || model.Io <= 0 || model.Rs < 0 || model.Rsh <= 0)
            throw std::runtime_error("CEC degradation worker returned nonphysical module parameters");
    }
    return models;
}
