#ifndef __LIB_CEC_DEGRADATION_H__
#define __LIB_CEC_DEGRADATION_H__

#include <vector>

#include "lib_cec6par.h"

struct cec_degradation_input_t
{
    int analysis_period;
    std::vector<double> voltage_degradation;
    std::vector<double> current_degradation;
    cec6par_module_t baseline;
    double gamma_pmp;
};

std::vector<cec6par_module_t> solve_cec_degradation(const cec_degradation_input_t& input);

#endif
