#pragma once

#include <string>

namespace schedulerHTTP::domain {

struct DemandPerModel {
    std::string model;
    int workload_base;
    int parallel_factor;
};

}  // namespace schedulerHTTP::domain
