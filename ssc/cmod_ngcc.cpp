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
#include <cmath>

#include "core.h"
#include "ngcc_offdesign.h"
#include "lib_weatherfile.h"
#include "common.h"



static var_info _cm_vtab_ngcc[] = {
    /*  VARTYPE     DATATYPE        NAME                   LABEL                                            UNITS          META          GROUP                  REQUIRED_IF          CONSTRAINTS   UI_HINTS*/

    //--- Input parameters
    { SSC_INPUT,    SSC_NUMBER,     "cycle_type",          "Cycle type, 1: GT simple cycle, 2: NGCC",       "",            "",          "Simulation",          "*",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "ng_lhv",              "Natural gas LHV",                               "kJ/kg",       "",          "Simulation",          "?=47217",           "",              ""},

    { SSC_INPUT,        SSC_STRING,      "resource_file",            "Weather file path",                          "",           "",                                             "Resource",      "",                       "",                              "" },
    { SSC_INPUT,        SSC_TABLE,       "resource_data",            "Weather data",                               "",           "pressure,temperature,relativehumidity",              "Resource",      "",                       "",                              "" },



    /*
    //--- Ambient conditions - single value option
    { SSC_INPUT,    SSC_NUMBER,     "P_amb",               "Ambient pressure",                              "mbar",        "",          "weather",             "",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "T_amb",               "Ambient temperature",                           "C",           "",          "weather",             "",                 "",              ""},
    { SSC_INPUT,    SSC_NUMBER,     "rh",                  "Relative humidity",                             "%",           "",          "weather",             "",                 "",              ""},

    //--- Outputs - single value option
    { SSC_OUTPUT,   SSC_NUMBER,     "power_output",        "Net power output",                              "MWe",         "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "efficiency",          "LHV efficiency",                                "",            "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "heat_rate",           "Heat rate",                                     "kJ/kWh",      "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "mdot_fuel",           "Fuel flow rate",                                "kg/s",        "",          "",                    "*",                 "",              ""},
    */
    // Outputs
    { SSC_OUTPUT,   SSC_ARRAY,     "power_output",        "Net power output",                              "MWe",         "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_ARRAY,     "efficiency",          "LHV efficiency",                                "",            "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_ARRAY,     "heat_rate",           "Heat rate",                                     "kJ/kWh",      "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_ARRAY,     "mdot_fuel",           "Fuel flow rate",                                "kg/s",        "",          "",                    "*",                 "",              ""},
    { SSC_OUTPUT,   SSC_NUMBER,     "annual_energy",        "Net power output",                              "kWhe",         "",          "",                    "",                 "",              ""},
    { SSC_OUTPUT,   SSC_ARRAY,     "monthly_energy",        "Net power output",                              "kWhe",         "",          "",                    "",                 "",              ""},


var_info_invalid };

class cm_ngcc : public compute_module
{
public:

    cm_ngcc()
    {
        add_var_info(_cm_vtab_ngcc);
        add_var_info(vtab_technology_outputs); // "gen"
    }

    void exec() override
    {
        if (as_integer("cycle_type") != 1)
            throw exec_error("ngcc", "Gas turbine simple cycle (cycle_type = 2) is not implemented");

        NGCC_power_cycle ngcc;
        ngcc.init(as_integer("cycle_type"), as_double("ng_lhv"));

        std::unique_ptr<weather_data_provider> wdprov;

        if (is_assigned("resource_file"))
        {
            const char* file = as_string("resource_file");
            wdprov = std::unique_ptr<weather_data_provider>(new weatherfile(file));
            weatherfile* wfile = dynamic_cast<weatherfile*>(wdprov.get());

            if (!wfile->ok()) throw exec_error("ngcc", wfile->message());
            if (wfile->has_message()) log(wfile->message(), SSC_WARNING);
        }
        else if (is_assigned("resource_data"))
        {
            wdprov = std::unique_ptr<weather_data_provider>(new weatherdata(lookup("resource_data")));
            if (!wdprov->ok()) throw exec_error("ngcc", wdprov->message());
            if (wdprov->has_message()) log(wdprov->message(), SSC_WARNING);
        }
        else
            throw exec_error("ngcc", "No weather data supplied.");

        auto nrecords = wdprov->nrecords();
        size_t step_per_hour = 1; //default to 1 step per hour for non-annual simulations
        if (wdprov->annualSimulation())
            step_per_hour = nrecords / 8760; //overwrite with real value for annual simulations
        if (wdprov->annualSimulation() && (step_per_hour < 1 || step_per_hour > 60 || step_per_hour * 8760 != nrecords))
            throw exec_error("ngcc", util::format("Invalid number of data records (%d): must be an integer multiple of 8760.", (int)nrecords));
        double ts_hour = 1.0 / step_per_hour; //timestep in fraction of hours (decimal)


        /* allocate output arrays */
        ssc_number_t* p_gen = allocate("gen", nrecords);
        ssc_number_t* p_power_output = allocate("power_output", nrecords);
        ssc_number_t* p_efficiency = allocate("efficiency", nrecords);
        ssc_number_t* p_heat_rate = allocate("heat_rate", nrecords);
        ssc_number_t* p_mdot_fuel = allocate("mdot_fuel", nrecords);

        for (size_t i = 0; i < nrecords; i++)
        {
            weather_record r;
            if (!wdprov->read(&r))
                throw exec_error("ngcc", "Error reading weather data");
            double power, efficiency, heat_rate, mdot = std::numeric_limits<double>::quiet_NaN();
            if (r.rhum < 0.0 || r.rhum > 100.0 || std::isnan(r.rhum))
                throw exec_error("ngcc", util::format("Invalid relative humidity (%lg) at record %d: must be between 0 and 100.", r.rhum, (int)i + 1));
            if (r.pres <= 0.0 || std::isnan(r.pres))
                throw exec_error("ngcc", util::format("Invalid pressure (%lg) at record %d: must be greater than 0.", r.pres, (int)i + 1));
            if (r.tdry < -100.0 || r.tdry > 100.0 || std::isnan(r.tdry))
                throw exec_error("ngcc", util::format("Invalid dry bulb temperature (%lg) at record %d: must be between -100 and 100.", r.tdry, (int)i + 1));
            ngcc.get_performance(r.tdry, r.pres * 1e-3, r.rhum, power, efficiency, heat_rate, mdot);
            p_gen[i] = (ssc_number_t)power * 1000.0; // MWe to kWe
            p_power_output[i] = (ssc_number_t)power;
            p_efficiency[i] = (ssc_number_t)efficiency;
            p_heat_rate[i] = (ssc_number_t)heat_rate;
            p_mdot_fuel[i] = (ssc_number_t)mdot;
        }

        // monthly and annual outputs
        if (wdprov->annualSimulation())
        {
            // heatmap if we want to do a heatmap of the annual energy distribution 
            ssc_number_t* p_annual_energy_dist_time = gen_heatmap(this, step_per_hour);

            accumulate_monthly_for_year("gen", "monthly_energy", ts_hour, step_per_hour);
            accumulate_annual_for_year("gen", "annual_energy", ts_hour, step_per_hour);
        }

        /*
        double tamb, pamb, rh, power, efficiency, heat_rate, mdot = std::numeric_limits<double>::quiet_NaN();

        tamb = as_double("T_amb");              // Ambient temperature (C)
        pamb = as_double("P_amb")*1e-3;         // Ambient pressure (bar)
        rh = as_double("rh");                   // Relative humidity (%, 1-100)
        ngcc.get_performance(tamb, pamb, rh, power, efficiency, heat_rate, mdot);

        assign("power_output", (ssc_number_t)power);
        assign("efficiency", (ssc_number_t)efficiency);
        assign("heat_rate", (ssc_number_t)heat_rate);
        assign("mdot_fuel", (ssc_number_t)mdot);
        */

        return;
    }
};

DEFINE_MODULE_ENTRY(ngcc, "Gas turbine simple cycle or combined cycle off-design performance", 1)
