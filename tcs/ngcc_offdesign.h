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

#include "interpolation_routines.h"

class NGCC_power_cycle
{
private:

    enum cycle_config
    {
        E_GT_SIMPLE = 1,
        E_NGCC = 2,
    };

    int m_cycle_type;               // Cycle type (1 = simple cycle, 2 = combined cycle)
    double m_fuel_lhv;              // Natural gas LHV (kJ/kg)

    // Design conditions
    double m_tamb_des;              // Ambient temperature at design conditions (C)
    double m_pamb_des;              // Ambient pressure at design conditions (bar)
    double m_rh_des;                // Relative humidity at design conditions (%, 0-100)
    double m_power_des;             // Power output at design conditions (MWe)
    double m_efficiency_des;        // Efficiency at design conditions


    // Lookup tables
    std::vector<double> m_tamb_pts;                 // Ambient temperature (C) corresponding to points in lookup table
    std::vector<double> m_pamb_pts;                 // Ambient pressure (bar) corresponding to points in lookup table
    std::vector<double> m_rh_pts;                    // Relative humidity (%, 0-100) corresponding to points in lookup table

    Trilinear_Interp m_relative_power_table;         // Lookup table of power output relative to design point power output
    Trilinear_Interp m_relative_efficiency_table;    // Lookup table of efficiency relative to design point efficiency


    void set_up_cycle_performance_tables();
    bool create_interpolation_table(const std::vector<double>& v1, const std::vector<double>& v2, const std::vector<double>& v3, const util::block_t<double>& table, Trilinear_Interp& interp3d);


public:

    NGCC_power_cycle();

    ~NGCC_power_cycle(){};

    void init(int cycle_type, double fuel_lhv);

    void get_performance(double tamb, double pamb, double rh, double& power_output, double& efficiency, double& heat_rate, double& fuel_flow);

};
