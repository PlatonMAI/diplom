#pragma once

#include <domain/app_config.hpp>
#include <domain/jobs_helper/jobs_helper.hpp>

namespace schedulerHTTP::domain {

class TYtJobsHelper final : public IJobsHelper {
public:
    using IJobsHelper::IJobsHelper;
    ~TYtJobsHelper() override = default;

    std::vector<Job> Launch(const DemandPerModel& demand) override;

    JobMetaStats GetMetaStats(const JobHost& host) override;

private:
};

}  // namespace schedulerHTTP::domain
