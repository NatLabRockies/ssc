/*
BSD 3-Clause License

Copyright Alliance for Energy Innovation, LLC. See also https://github.com/NatLabRockies/ssc/blob/develop/LICENSE


Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/


#include "gtest/gtest.h"

#include "cmod_ngcc_test.h"
#include "input_cases/weather_inputs.h"

TEST_F(CM_NGCC, WeatherFile_cmod_ngcc) {

    ssc_data_set_number(data, "cycle_type", 1);

    char file_path[256];
    int nfc1 = sprintf(file_path, "%s/test/input_cases/general_data/phoenix_az_33.450495_-111.983688_psmv3_60_tmy.csv", SSCDIR);
    ssc_data_set_string(data, "resource_file", file_path);
    // fails because relative humidity nan in weather file
    int ngcc_errors = run_module(data, "ngcc");
    ASSERT_EQ(ngcc_errors, -1);

    // change to weather file with all values required - temperature, pressure, and relative humdity
    nfc1 = sprintf(file_path, "%s/test/input_cases/general_data/fargo_nd_46.9_-96.8_mts1_60_tmy.csv", SSCDIR);
    ssc_data_set_string(data, "resource_file", file_path);

    ngcc_errors = run_module(data, "ngcc");
    ASSERT_EQ(ngcc_errors, 0);

    ssc_number_t annual_energy;
    ssc_data_get_number(data, "annual_energy", &annual_energy);
    EXPECT_NEAR(annual_energy, 1889322297.87, 0.1);

}

TEST_F(CM_NGCC, WeahterData_cmod_ngcc) {

    ssc_data_set_number(data, "cycle_type", 1);

    size_t length = 2;
    var_table* vt = new var_table;
    vt->assign("lat", -34.82);
    vt->assign("lon", -58.53);
    vt->assign("tz", -3);
    vt->assign("elev", 20);
    auto year = vt->allocate("year", length);
    auto month = vt->allocate("month", length);
    auto day = vt->allocate("day", length);
    auto hour = vt->allocate("hour", length);
    auto minute = vt->allocate("minute", length);
    auto dn = vt->allocate("dn", length);
    auto gh = vt->allocate("gh", length);
    auto rhum = vt->allocate("rhum", length);
    auto pres = vt->allocate("pres", length);
    auto tdry = vt->allocate("tdry", length);

    for (size_t i=0;i<length;i++) {
        year[i] = 2020;
        month[i] = 2;
        day[i] = 1;
        hour[i] = i;
        minute[i] = 0;
        dn[i] = 1000.0;
        gh[i] = 800.0;
        rhum[i] = 60.0;
        pres[i] = 1000.0;
        tdry[i] = 15.0;
    }
    ssc_data_set_table(data, "resource_data", vt);

    int ngcc_errors = run_module(data, "ngcc");
    ASSERT_EQ(ngcc_errors, 0);

    int len;
    auto power_output = ssc_data_get_array(data, "power_output", &len);
    auto efficiency = ssc_data_get_array(data, "efficiency", &len);
    auto heat_rate = ssc_data_get_array(data, "heat_rate", &len);
    auto mdot_fuel = ssc_data_get_array(data, "mdot_fuel", &len);

    EXPECT_NEAR(power_output[0], 215.554, 0.1);
    EXPECT_NEAR(efficiency[0], 0.386416, 0.1);
    EXPECT_NEAR(heat_rate[0], 9316.39, 0.1);
    EXPECT_NEAR(mdot_fuel[0], 11.8142, 0.1);

    ssc_data_free(vt);
}
