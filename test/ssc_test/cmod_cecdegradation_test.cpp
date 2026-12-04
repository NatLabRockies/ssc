/*
BSD 3-Clause License

Copyright (c) Alliance for Energy Innovation, LLC. See also https://github.com/NatLabRockies/ssc/blob/develop/LICENSE
All rights reserved.
*/

#include <gtest/gtest.h>

#include "vartab.h"
#include "../input_cases/sscapi.h"
#include "../input_cases/code_generator_utilities.h"

TEST(CMCecDegradation_cmod_cecdegradation, BaselineSingleYear) {
    var_table data;

    data.assign("analysis_period", 1);
    data.assign("voltage_degradation", 0.0);
    data.assign("current_degradation", 0.0);
    data.assign("cec_area", 1.0);
    data.assign("cec_v_mp_ref", 30.0);
    data.assign("cec_i_mp_ref", 8.0);
    data.assign("cec_v_oc_ref", 38.0);
    data.assign("cec_i_sc_ref", 9.0);
    data.assign("cec_alpha_sc", 0.004);
    data.assign("cec_beta_oc", -0.12);
    data.assign("cec_gamma_pmp", -0.4);
    data.assign("cec_a_ref", 1.5);
    data.assign("cec_i_l_ref", 9.1);
    data.assign("cec_i_o_ref", 1e-10);
    data.assign("cec_r_s", 0.3);
    data.assign("cec_r_sh_ref", 300.0);
    data.assign("cec_adjust", 2.0);

    int errors = run_module(static_cast<ssc_data_t>(&data), "cecdegradation");
    EXPECT_FALSE(errors);
}
