#pragma once

#include <string>

namespace schedulerHTTP::domain::db_models {

// read

struct JobWithHost {
    int id;
    std::string host;
};

struct JobForDistribution {
    int id;
    std::string host;
    int workload_free;
};

struct JobForClient {
    int id;
    std::string host;
    int workload_full;
    int parallel_factor;
};

struct ClientJobForRedistribution {
    int job_id;
    int client_id;
    int workload_max;
    int workload_full;
    int parallel_factor;
};

// create

struct Job {
    std::string host;
    std::string model;
    int workload_max;
};

struct ClientJob {
    int job_id;
    int client_id;
    int workload_full;
    int parallel_factor;
};

// update

struct ClientJobUpdate {
    int job_id;
    int client_id;
    int workload_full;
    int parallel_factor;
};

// delete

struct ClientJobDelete {
    int job_id;
    int client_id;
};

}  // namespace schedulerHTTP::domain
