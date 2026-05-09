#pragma once

#include <vector>

#include <domain/client.hpp>
#include <domain/db_models.hpp>
#include <domain/job.hpp>

namespace schedulerHTTP::domain {

class JobsScheduler {
public:
    std::vector<Job> DistributeJobsForClient(const std::vector<db_models::JobForDistribution>& jobs,
                                           DemandPerModel& demand);
    std::pair<std::vector<db_models::ClientJob>, std::vector<int>> RedistributeJobs(const std::vector<db_models::ClientJobForRedistribution>& jobs);
};

}  // namespace schedulerHTTP::domain
