#ifndef __LIB_PV_TANDEM_H__
#define __LIB_PV_TANDEM_H__

#include "lib_pvmodel.h"

#include <cstddef>
#include <string>
#include <vector>

struct tandem_worker_result_t
{
    size_t record_count = 0;
    double timestep_hours = 0.0;
    std::vector<int> month;
    std::vector<int> day;
    std::vector<int> hour;
    std::vector<int> minute;
    std::vector<double> voltage_mpp_v;
    std::vector<double> current_mpp_a;
    std::vector<double> power_mpp_kw;
    std::vector<double> voltage_oc_v;
    std::vector<double> current_sc_a;
    std::vector<double> cell_temperature_c;
    std::vector<double> spectral_irradiance_w_m2;
    std::vector<std::vector<double>> iv_voltage_v;
    std::vector<std::vector<double>> iv_current_a;
    double module_voltage_mpp_stc_v = 0.0;
    double module_current_mpp_stc_a = 0.0;
    double module_voltage_oc_stc_v = 0.0;
    double module_current_sc_stc_a = 0.0;
    double module_power_mpp_stc_w = 0.0;
    double dc_capacity_stc_kw = 0.0;
};

tandem_worker_result_t run_tandem_dc_worker(
    const std::string& worker_path,
    const std::string& device_name,
    const std::string& spectral_weather_path,
    double module_active_area_m2,
    int cells_per_module,
    int modules_per_string,
    int string_count,
    const std::string& cm_name);

class tandem_module_t : public pvmodule_t
{
public:
    void set_data(
        tandem_worker_result_t result,
        double module_active_area_m2,
        int modules_per_string,
        int string_count);

    size_t record_count() const;
    double timestep_hours() const;
    bool calendar_matches(size_t record, int month, int day, int hour, double minute) const;
    void set_record(size_t record);
    double cell_temperature() const;

    double AreaRef() const override;
    double VmpRef() const override;
    double ImpRef() const override;
    double VocRef() const override;
    double IscRef() const override;
    bool operator()(pvinput_t const& input, double TcellC, double opvoltage, pvoutput_t& output) const override;

private:
    double current_at_voltage(size_t record, double voltage) const;

    size_t m_record = 0;
    double m_area_m2 = 0.0;
    double m_vmp_ref = 0.0;
    double m_imp_ref = 0.0;
    double m_voc_ref = 0.0;
    double m_isc_ref = 0.0;
    std::vector<double> m_voltage_mpp_v;
    std::vector<double> m_current_mpp_a;
    std::vector<double> m_voltage_oc_v;
    std::vector<double> m_current_sc_a;
    std::vector<double> m_cell_temperature_c;
    std::vector<double> m_spectral_irradiance_w_m2;
    std::vector<int> m_month;
    std::vector<int> m_day;
    std::vector<int> m_hour;
    std::vector<int> m_minute;
    std::vector<std::vector<double>> m_iv_voltage_v;
    std::vector<std::vector<double>> m_iv_current_a;
    double m_timestep_hours = 0.0;
};

#endif
