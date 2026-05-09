#include "yt_jobs_helper.hpp"

namespace schedulerHTTP::domain {

std::vector<Job> TYtJobsHelper::Launch(const DemandPerModel&) { return {}; }

JobMetaStats TYtJobsHelper::GetMetaStats(const JobHost&) { return {}; }

}  // namespace schedulerHTTP::domain
