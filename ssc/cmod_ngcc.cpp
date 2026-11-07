/*
BSD 3-Clause License

Copyright (c) Alliance for Energy Innovation, LLC. See also https://github.com/NatLabRockies/ssc/blob/develop/LICENSE
All rights reserved.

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

#include "core.h"
#include "ngcc_offdesign.h"

static var_info _cm_vtab_ngcc[] = {
    /*  VARTYPE     DATATYPE        NAME                   LABEL                                            UNITS          META          GROUP                  REQUIRED_IF          CONSTRAINTS   UI_HINTS*/

    //--- Input parameters
    { SSC_INPUT,    SSC_NUMBER,     "cycle_type",          "Cycle type, 1: GT simple cycle, 2: NGCC",       "",            "",          "Simulation",          "*",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "ng_lhv",              "Natural gas LHV",                               "kJ/kg",       "",          "Simulation",          "?=47217",           "",              ""},



    //--- Ambient conditions
    { SSC_INPUT,    SSC_NUMBER,     "P_amb",               "Ambient pressure",                              "mbar",        "",          "weather",             "*",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "T_amb",               "Ambient temperature",                           "C",           "",          "weather",             "*",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "rh",                  "Relative humidity",                             "%",           "",          "weather",             "*",                 "",              ""},

    //--- Outputs
    { SSC_OUTPUT,   SSC_NUMBER,     "power_output",        "Net power output",                              "MWe",         "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "efficiency",          "LHV efficiency",                                "",            "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "heat_rate",           "Heat rate",                                     "kJ/kWh",      "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "mdot_fuel",           "Fuel flow rate",                                "kg/s",        "",          "",                    "*",                 "",              ""},

var_info_invalid };

class cm_ngcc : public compute_module
{
public:

    cm_ngcc()
    {
        add_var_info(_cm_vtab_ngcc);
    }

    void exec() override
    {

        if (as_integer("cycle_type") != 1)
            throw exec_error("ngcc", "Gas turbine simple cycle (cycle_type = 2) is not implemented");

        NGCC_power_cycle ngcc;
        ngcc.init(as_integer("cycle_type"), as_double("ng_lhv"));

        double tamb, pamb, rh, power, efficiency, heat_rate, mdot;
        power, efficiency, heat_rate, mdot = std::numeric_limits<double>::quiet_NaN();

        tamb = as_double("T_amb");              // Ambient temperature (C)
        pamb = as_double("P_amb")*1e-3;         // Ambient pressure (bar)
        rh = as_double("rh");                   // Relative humidity (%, 1-100)
        ngcc.get_performance(tamb, pamb, rh, power, efficiency, heat_rate, mdot);

        assign("power_output", (ssc_number_t)power);
        assign("efficiency", (ssc_number_t)efficiency);
        assign("heat_rate", (ssc_number_t)heat_rate);
        assign("mdot_fuel", (ssc_number_t)mdot);

        return;
    }
};

DEFINE_MODULE_ENTRY(ngcc, "Gas turbine simple cycle or combined cycle off-design performance", 1)
