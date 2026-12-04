/*
BSD 3-Clause License

Copyright (c) Alliance for Energy Innovation, LLC. See also https://github.com/NatLabRockies/ssc/blob/develop/LICENSE
All rights reserved.
*/

#include "core.h"

#include "lib_cec_degradation.h"

static var_info _cm_vtab_cecdegradation[] = {
    { SSC_INPUT, SSC_NUMBER, "analysis_period", "Lifetime analysis period", "years", "", "CEC Degradation", "*", "INTEGER,POSITIVE", "" },
    { SSC_INPUT, SSC_ARRAY, "voltage_degradation", "Annual voltage degradation", "%/year", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_ARRAY, "current_degradation", "Annual current degradation", "%/year", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_area", "Module area", "m2", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_v_mp_ref", "Maximum power point voltage", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_i_mp_ref", "Maximum power point current", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_v_oc_ref", "Open circuit voltage", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_i_sc_ref", "Short circuit current", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_alpha_sc", "Short circuit current temperature coefficient", "A/C", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_beta_oc", "Open circuit voltage temperature coefficient", "V/C", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_gamma_pmp", "Maximum power temperature coefficient", "%/C", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_a_ref", "Modified ideality factor", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_i_l_ref", "Light current", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_i_o_ref", "Saturation current", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_r_s", "Series resistance", "ohm", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_r_sh_ref", "Shunt resistance", "ohm", "", "CEC Degradation", "*", "", "" },
    { SSC_INPUT, SSC_NUMBER, "cec_adjust", "Temperature coefficient adjustment", "%", "", "CEC Degradation", "*", "", "" },

    { SSC_OUTPUT, SSC_ARRAY, "year", "Analysis year", "", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_v_mp_ref_year", "Maximum power point voltage by year", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_i_mp_ref_year", "Maximum power point current by year", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_v_oc_ref_year", "Open circuit voltage by year", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_i_sc_ref_year", "Short circuit current by year", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_a_ref_year", "Modified ideality factor by year", "V", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_i_l_ref_year", "Light current by year", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_i_o_ref_year", "Saturation current by year", "A", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_r_s_year", "Series resistance by year", "ohm", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_r_sh_ref_year", "Shunt resistance by year", "ohm", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_adjust_year", "Temperature coefficient adjustment by year", "%", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_alpha_sc_year", "Short circuit current temperature coefficient by year", "A/C", "", "CEC Degradation", "*", "", "" },
    { SSC_OUTPUT, SSC_ARRAY, "cec_beta_oc_year", "Open circuit voltage temperature coefficient by year", "V/C", "", "CEC Degradation", "*", "", "" },

    var_info_invalid
};

class cm_cecdegradation : public compute_module
{
public:
    cm_cecdegradation()
    {
        add_var_info(_cm_vtab_cecdegradation);
    }

    void exec()
    {
        cec_degradation_input_t input;
        input.analysis_period = as_integer("analysis_period");
        input.voltage_degradation = as_vector_double("voltage_degradation");
        input.current_degradation = as_vector_double("current_degradation");
        input.gamma_pmp = as_double("cec_gamma_pmp");

        input.baseline.Area = as_double("cec_area");
        input.baseline.Vmp = as_double("cec_v_mp_ref");
        input.baseline.Imp = as_double("cec_i_mp_ref");
        input.baseline.Voc = as_double("cec_v_oc_ref");
        input.baseline.Isc = as_double("cec_i_sc_ref");
        input.baseline.alpha_isc = as_double("cec_alpha_sc");
        input.baseline.beta_voc = as_double("cec_beta_oc");
        input.baseline.a = as_double("cec_a_ref");
        input.baseline.Il = as_double("cec_i_l_ref");
        input.baseline.Io = as_double("cec_i_o_ref");
        input.baseline.Rs = as_double("cec_r_s");
        input.baseline.Rsh = as_double("cec_r_sh_ref");
        input.baseline.Adj = as_double("cec_adjust");

        try {
            const std::vector<cec6par_module_t> models = solve_cec_degradation(input);
            const size_t count = models.size();

            std::vector<ssc_number_t> years(count), Vmp(count), Imp(count), Voc(count), Isc(count);
            std::vector<ssc_number_t> a(count), Il(count), Io(count), Rs(count), Rsh(count), Adj(count);
            std::vector<ssc_number_t> alpha(count), beta(count);
            for (size_t i = 0; i < count; ++i) {
                years[i] = static_cast<ssc_number_t>(i + 1);
                Vmp[i] = static_cast<ssc_number_t>(models[i].Vmp);
                Imp[i] = static_cast<ssc_number_t>(models[i].Imp);
                Voc[i] = static_cast<ssc_number_t>(models[i].Voc);
                Isc[i] = static_cast<ssc_number_t>(models[i].Isc);
                a[i] = static_cast<ssc_number_t>(models[i].a);
                Il[i] = static_cast<ssc_number_t>(models[i].Il);
                Io[i] = static_cast<ssc_number_t>(models[i].Io);
                Rs[i] = static_cast<ssc_number_t>(models[i].Rs);
                Rsh[i] = static_cast<ssc_number_t>(models[i].Rsh);
                Adj[i] = static_cast<ssc_number_t>(models[i].Adj);
                alpha[i] = static_cast<ssc_number_t>(models[i].alpha_isc);
                beta[i] = static_cast<ssc_number_t>(models[i].beta_voc);
            }

            assign("year", var_data(&years[0], static_cast<int>(count)));
            assign("cec_v_mp_ref_year", var_data(&Vmp[0], static_cast<int>(count)));
            assign("cec_i_mp_ref_year", var_data(&Imp[0], static_cast<int>(count)));
            assign("cec_v_oc_ref_year", var_data(&Voc[0], static_cast<int>(count)));
            assign("cec_i_sc_ref_year", var_data(&Isc[0], static_cast<int>(count)));
            assign("cec_a_ref_year", var_data(&a[0], static_cast<int>(count)));
            assign("cec_i_l_ref_year", var_data(&Il[0], static_cast<int>(count)));
            assign("cec_i_o_ref_year", var_data(&Io[0], static_cast<int>(count)));
            assign("cec_r_s_year", var_data(&Rs[0], static_cast<int>(count)));
            assign("cec_r_sh_ref_year", var_data(&Rsh[0], static_cast<int>(count)));
            assign("cec_adjust_year", var_data(&Adj[0], static_cast<int>(count)));
            assign("cec_alpha_sc_year", var_data(&alpha[0], static_cast<int>(count)));
            assign("cec_beta_oc_year", var_data(&beta[0], static_cast<int>(count)));
        }
        catch (const std::exception& error) {
            throw exec_error("cecdegradation", error.what());
        }
    }
};

DEFINE_MODULE_ENTRY(cecdegradation, "Calculates CEC module parameters for each analysis year", 1)
