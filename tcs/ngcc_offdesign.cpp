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


#include "ngcc_offdesign.h"



NGCC_power_cycle::NGCC_power_cycle()
{
    m_cycle_type = 1;
    m_fuel_lhv = std::numeric_limits<double>::quiet_NaN();
    m_tamb_des = std::numeric_limits<double>::quiet_NaN();
    m_pamb_des = std::numeric_limits<double>::quiet_NaN();
    m_rh_des = std::numeric_limits<double>::quiet_NaN();
    m_power_des = std::numeric_limits<double>::quiet_NaN();
    m_efficiency_des = std::numeric_limits<double>::quiet_NaN();
    

    m_pamb_pts.resize(0);
    m_tamb_pts.resize(0);
    m_tamb_pts.resize(0);
};

void NGCC_power_cycle::init(int cycle_type, double fuel_lhv)
{
    m_cycle_type = cycle_type;
    m_fuel_lhv = fuel_lhv;
    set_up_cycle_performance_tables();
    return;
}



// Set up Trilinear interpolation object from arrays of independent variable and table of results
bool NGCC_power_cycle::create_interpolation_table(const std::vector<double>& vrows, const std::vector<double>& vcols, const std::vector<double>& vlayers, 
                                                  const util::block_t<double>& table, Trilinear_Interp &interp3d)
{
    int n1 = table.nrows();
    int n2 = table.ncols();
    int n3 = table.nlayers();
    if (n1 != vrows.size() || n2 != vcols.size() || n3 != vlayers.size())
        return false;

    util::block_t<double> full_table(n1 * n2, 4, n3, 0.0);
    for (int i = 0; i < n1; i++)
    {
        for (int j = 0; j < n2; j++)
        {
            int r = j * n1 + i;
            for (int k = 0; k < n3; k++)
            {
                full_table.at(r, 0, k) = vrows.at(i);
                full_table.at(r, 1, k) = vcols.at(j);
                full_table.at(r, 2, k) = vlayers.at(k);
                full_table.at(r, 3, k) = table.at(i, j, k);
            }
        }
    }
    interp3d.Set_3D_Lookup_Table(full_table);
    return true;
}




void NGCC_power_cycle::set_up_cycle_performance_tables()
{
    switch (m_cycle_type)
    {
    case E_GT_SIMPLE:
    {
        m_tamb_des = 15;
        m_pamb_des = 1.01325;
        m_rh_des = 60;
        m_power_des = 216.405; 
        m_efficiency_des = 0.38747;

        // Ambient conditions corresponding to points in lookup tables
        m_rh_pts = { 10., 30., 50., 80., 100. };                                                                                // Relative humidity (%)
        m_pamb_pts = { 0.76, 0.79857143, 0.83714286, 0.87571429, 0.91428571, 0.95285714, 0.99142857, 1.03 };                    // Ambient pressure (bar)
        m_tamb_pts = { -20. , -12.820513, -3.8461538, 3.3333333, 10.512821, 19.487179, 26.666667, 33.846154, 42.820513, 50. };  // Ambient temperature points (C)

        // Power output normalized to power output at design conditions [relative humidity, ambient pressure, ambient temperature]
        const double relative_power[5][8][10] =
        {
            {
                { 0.794837, 0.794821, 0.788716, 0.783642, 0.763019, 0.744497, 0.716244, 0.682581, 0.637301, 0.596546 },
                { 0.835889, 0.835854, 0.829410, 0.824024, 0.802253, 0.782744, 0.753078, 0.717750, 0.670366, 0.627919 },
                { 0.876684, 0.876627, 0.869845, 0.864143, 0.841222, 0.820730, 0.789662, 0.752678, 0.703202, 0.659069 },
                { 0.917133, 0.917051, 0.909927, 0.903898, 0.879812, 0.858332, 0.825876, 0.787253, 0.735703, 0.689897 },
                { 0.958607, 0.958491, 0.951010, 0.944632, 0.919334, 0.896825, 0.862945, 0.822649, 0.768978, 0.721457 },
                { 0.999339, 0.999192, 0.991360, 0.984628, 0.958111, 0.934581, 0.899306, 0.857357, 0.801601, 0.752405 },
                { 1.040777, 1.040589, 1.032389, 1.025283, 0.997511, 0.972928, 0.936230, 0.892599, 0.834720, 0.783821 },
                { 1.082191, 1.081961, 1.073393, 1.065905, 1.036859, 1.011214, 0.973096, 0.927781, 0.867778, 0.815174 }
            },
            {
                { 0.794868, 0.794889, 0.788830, 0.783924, 0.763605, 0.745278, 0.717002, 0.683227, 0.637262, 0.595136 },
                { 0.835920, 0.835924, 0.829529, 0.824319, 0.802867, 0.783564, 0.753873, 0.718428, 0.670324, 0.626434 },
                { 0.876715, 0.876699, 0.869968, 0.864451, 0.841865, 0.821589, 0.790494, 0.753388, 0.703157, 0.657509 },
                { 0.917164, 0.917125, 0.910055, 0.904218, 0.880483, 0.859228, 0.826745, 0.787994, 0.735655, 0.688263 },
                { 0.958649, 0.958578, 0.951152, 0.944976, 0.920043, 0.897771, 0.863862, 0.823431, 0.768935, 0.719756 },
                { 0.999381, 0.999281, 0.991507, 0.984984, 0.958849, 0.935565, 0.900259, 0.858171, 0.801555, 0.750629 },
                { 1.040819, 1.040680, 1.032540, 1.025653, 0.998277, 0.973950, 0.937221, 0.893445, 0.834670, 0.781969 },
                { 1.082191, 1.082054, 1.073549, 1.066287, 1.037655, 1.012276, 0.974125, 0.928659, 0.867725, 0.813247 }
            },
            {
                { 0.794904, 0.794961, 0.788945, 0.784204, 0.764185, 0.746015, 0.717671, 0.683783, 0.637066, 0.593418 },
                { 0.835958, 0.836000, 0.829650, 0.824613, 0.803477, 0.784339, 0.754577, 0.719012, 0.670118, 0.624625 },
                { 0.876755, 0.876779, 0.870095, 0.864759, 0.842504, 0.822401, 0.791232, 0.754001, 0.702940, 0.655611 },
                { 0.917207, 0.917208, 0.910188, 0.904541, 0.881152, 0.860078, 0.827517, 0.788635, 0.735428, 0.686276 },
                { 0.958693, 0.958665, 0.951291, 0.945314, 0.920742, 0.898659, 0.864668, 0.824101, 0.768698, 0.717678 },
                { 0.999427, 0.999372, 0.991652, 0.985336, 0.959577, 0.936490, 0.901100, 0.858870, 0.801308, 0.748462 },
                { 1.040866, 1.040774, 1.032691, 1.026019, 0.999036, 0.974913, 0.938096, 0.894171, 0.834413, 0.779712 },
                { 1.082260, 1.082152, 1.073706, 1.066668, 1.038443, 1.013277, 0.975034, 0.929414, 0.867458, 0.810899 }
            },
            {
                { 0.794933, 0.795061, 0.789113, 0.784637, 0.765105, 0.747153, 0.718640, 0.684500, 0.636473, 0.590272 },
                { 0.835988, 0.836105, 0.829827, 0.825068, 0.804444, 0.785536, 0.755596, 0.719767, 0.669494, 0.621314 },
                { 0.876786, 0.876889, 0.870280, 0.865237, 0.843518, 0.823656, 0.792300, 0.754792, 0.702286, 0.652135 },
                { 0.917239, 0.917324, 0.910381, 0.905041, 0.882212, 0.861390, 0.828634, 0.789463, 0.734744, 0.682638 },
                { 0.958727, 0.958786, 0.951494, 0.945836, 0.921850, 0.900030, 0.865836, 0.824965, 0.767983, 0.713873 },
                { 0.999463, 0.999498, 0.991863, 0.985880, 0.960732, 0.937919, 0.902317, 0.859770, 0.800562, 0.744494 },
                { 1.040904, 1.040905, 1.032911, 1.026585, 1.000238, 0.976401, 0.939363, 0.895109, 0.833637, 0.775578 },
                { 1.082322, 1.082239, 1.073934, 1.067257, 1.039693, 1.014823, 0.976351, 0.930389, 0.866651, 0.806600 }
            },
            {
                { 0.794962, 0.795129, 0.789222, 0.784820, 0.765404, 0.747667, 0.719200, 0.684591, 0.635557, 0.587884 },
                { 0.836020, 0.836176, 0.829941, 0.825261, 0.804758, 0.786075, 0.756185, 0.719863, 0.668531, 0.618801 },
                { 0.876819, 0.876964, 0.870400, 0.865439, 0.843848, 0.824222, 0.792918, 0.754893, 0.701276, 0.649498 },
                { 0.917274, 0.917402, 0.910507, 0.905252, 0.882557, 0.861982, 0.829280, 0.789568, 0.733686, 0.679877 },
                { 0.958763, 0.958867, 0.951625, 0.946056, 0.922211, 0.900648, 0.866511, 0.825076, 0.766877, 0.710986 },
                { 0.999500, 0.999583, 0.991999, 0.986110, 0.961108, 0.938563, 0.903020, 0.859885, 0.799410, 0.741483 },
                { 1.040942, 1.040994, 1.033053, 1.026825, 1.000629, 0.977071, 0.940095, 0.895229, 0.832437, 0.772441 },
                { 1.082391, 1.082330, 1.074082, 1.067506, 1.040100, 1.015520, 0.977112, 0.930513, 0.865403, 0.803338 }
            }
        };

        // LHV efficiency normalized to efficiency at design conditions [relative humidity, ambient pressure, ambient temperature]
        const double relative_efficiency[5][8][10] =
        {
            {
                { 1.011477, 1.011184, 1.006794, 1.003316, 1.001779, 0.992361, 0.984817, 0.975310, 0.957642, 0.937573 },
                { 1.011762, 1.011469, 1.007078, 1.003619, 1.002125, 0.992794, 0.985380, 0.976112, 0.958877, 0.939384 },
                { 1.012020, 1.011723, 1.007326, 1.003885, 1.002436, 0.993188, 0.985898, 0.976857, 0.960031, 0.941082 },
                { 1.012221, 1.011917, 1.007509, 1.004081, 1.002668, 0.993494, 0.986314, 0.977473, 0.961010, 0.942544 },
                { 1.012388, 1.012073, 1.007651, 1.004235, 1.002860, 0.993754, 0.986675, 0.978024, 0.961905, 0.943897 },
                { 1.012522, 1.012197, 1.007762, 1.004352, 1.003001, 0.993958, 0.986973, 0.978482, 0.962664, 0.945068 },
                { 1.012633, 1.012293, 1.007839, 1.004434, 1.003112, 0.994126, 0.987226, 0.978880, 0.963342, 0.946140 },
                { 1.012727, 1.012370, 1.007896, 1.004495, 1.003200, 0.994265, 0.987437, 0.979228, 0.963949, 0.947107 }
            },
            {
                { 1.011393, 1.011065, 1.006632, 1.003073, 1.001402, 0.991650, 0.983575, 0.973113, 0.953663, 0.931157 },
                { 1.011678, 1.011350, 1.006915, 1.003376, 1.001748, 0.992082, 0.984137, 0.973913, 0.954893, 0.932955 },
                { 1.011935, 1.011603, 1.007163, 1.003642, 1.002058, 0.992476, 0.984654, 0.974656, 0.956042, 0.934641 },
                { 1.012136, 1.011797, 1.007347, 1.003838, 1.002290, 0.992782, 0.985070, 0.975271, 0.957017, 0.936094 },
                { 1.012303, 1.011953, 1.007489, 1.003992, 1.002482, 0.993042, 0.985431, 0.975820, 0.957908, 0.937438 },
                { 1.012438, 1.012077, 1.007600, 1.004108, 1.002624, 0.993245, 0.985729, 0.976278, 0.958664, 0.938600 },
                { 1.012549, 1.012173, 1.007677, 1.004190, 1.002734, 0.993414, 0.985980, 0.976675, 0.959340, 0.939665 },
                { 1.012727, 1.012251, 1.007734, 1.004251, 1.002822, 0.993552, 0.986192, 0.977022, 0.959944, 0.940626 }
            },
            {
                { 1.011319, 1.010956, 1.006479, 1.002836, 1.001021, 0.990930, 0.982319, 0.970876, 0.949587, 0.924568 },
                { 1.011603, 1.011240, 1.006762, 1.003138, 1.001367, 0.991362, 0.982880, 0.971674, 0.950812, 0.926354 },
                { 1.011861, 1.011494, 1.007010, 1.003404, 1.001677, 0.991756, 0.983396, 0.972415, 0.951956, 0.928028 },
                { 1.012062, 1.011688, 1.007194, 1.003600, 1.001909, 0.992061, 0.983812, 0.973029, 0.952927, 0.929470 },
                { 1.012229, 1.011844, 1.007336, 1.003754, 1.002101, 0.992321, 0.984172, 0.973577, 0.953814, 0.930805 },
                { 1.012363, 1.011968, 1.007447, 1.003871, 1.002242, 0.992524, 0.984469, 0.974034, 0.954567, 0.931959 },
                { 1.012474, 1.012064, 1.007524, 1.003953, 1.002353, 0.992693, 0.984721, 0.974430, 0.955240, 0.933016 },
                { 1.012603, 1.012141, 1.007581, 1.004014, 1.002441, 0.992831, 0.984932, 0.974776, 0.955841, 0.933970 }
            },
            {
                { 1.011235, 1.010781, 1.006237, 1.002478, 1.000477, 0.989863, 0.980396, 0.967434, 0.943283, 0.914363 },
                { 1.011519, 1.011065, 1.006520, 1.002781, 1.000823, 0.990295, 0.980956, 0.968229, 0.944499, 0.916129 },
                { 1.011777, 1.011319, 1.006768, 1.003047, 1.001133, 0.990688, 0.981471, 0.968967, 0.945636, 0.917785 },
                { 1.011978, 1.011513, 1.006951, 1.003242, 1.001365, 0.990993, 0.981886, 0.969579, 0.946600, 0.919211 },
                { 1.012145, 1.011669, 1.007093, 1.003396, 1.001556, 0.991253, 0.982245, 0.970125, 0.947482, 0.920531 },
                { 1.012279, 1.011793, 1.007204, 1.003513, 1.001698, 0.991456, 0.982542, 0.970580, 0.948230, 0.921672 },
                { 1.012390, 1.011889, 1.007281, 1.003595, 1.001808, 0.991624, 0.982793, 0.970975, 0.948898, 0.922717 },
                { 1.012483, 1.012022, 1.007338, 1.003656, 1.001896, 0.991762, 0.983004, 0.971319, 0.949495, 0.923661 }
            },
            {
                { 1.011158, 1.010667, 1.006083, 1.002214, 1.000013, 0.989071, 0.979081, 0.964960, 0.938842, 0.907490 },
                { 1.011443, 1.010952, 1.006366, 1.002517, 1.000359, 0.989503, 0.979641, 0.965753, 0.940053, 0.909243 },
                { 1.011701, 1.011206, 1.006614, 1.002783, 1.000669, 0.989896, 0.980155, 0.966490, 0.941184, 0.910886 },
                { 1.011902, 1.011399, 1.006798, 1.002978, 1.000900, 0.990200, 0.980569, 0.967099, 0.942144, 0.912302 },
                { 1.012069, 1.011555, 1.006940, 1.003132, 1.001092, 0.990460, 0.980928, 0.967644, 0.943021, 0.913612 },
                { 1.012203, 1.011679, 1.007051, 1.003249, 1.001233, 0.990663, 0.981225, 0.968098, 0.943766, 0.914744 },
                { 1.012314, 1.011775, 1.007127, 1.003331, 1.001344, 0.990831, 0.981475, 0.968492, 0.944430, 0.915782 },
                { 1.012367, 1.011910, 1.007185, 1.003391, 1.001431, 0.990969, 0.981686, 0.968836, 0.945025, 0.916718 }
            }
        };


        bool ok;
        util::block_t<double> relative_power_table, relative_efficiency_table;

        relative_power_table.assign(relative_power[0][0], 8, 10, 5);
        ok = create_interpolation_table(m_pamb_pts, m_tamb_pts, m_rh_pts, relative_power_table, m_relative_power_table);

        relative_efficiency_table.assign(relative_efficiency[0][0], 8, 10, 5);
        ok = create_interpolation_table(m_pamb_pts, m_tamb_pts, m_rh_pts, relative_efficiency_table, m_relative_efficiency_table);

        return;
    }

    }
}


void NGCC_power_cycle::get_performance(double tamb, double pamb, double rh,
                                 double & power_output, double & efficiency, double & heat_rate, double & fuel_flow)
{
    // Interpolate performance to provided ambient temperature (tamb, C), pressure (pamb, bar), relative humdity (rh, 0-100)

    double rel_power_output = m_relative_power_table.trilinear_3D_interp(pamb, tamb, rh);
    double rel_efficiency = m_relative_efficiency_table.trilinear_3D_interp(pamb, tamb, rh);

    power_output = rel_power_output * m_power_des;              // Net power output (MWe)
    efficiency = rel_efficiency * m_efficiency_des;             // LHV efficiency
    heat_rate = 3600. / efficiency;                             // Heat rate (kJ/kWh)
    fuel_flow = power_output*1000 / (m_fuel_lhv * efficiency);  // Fuel flow rate (kg/s)

    return;

}




