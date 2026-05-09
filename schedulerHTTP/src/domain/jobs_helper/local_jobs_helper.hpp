#pragma once

#include <domain/app_config.hpp>
#include <domain/jobs_helper/jobs_helper.hpp>

namespace schedulerHTTP::domain {

class TLocalJobsHelper final : public IJobsHelper {
public:
    using IJobsHelper::IJobsHelper;
    ~TLocalJobsHelper() override = default;

    std::vector<Job> Launch(const DemandPerModel& demand) override;

    JobMetaStats GetMetaStats(const JobHost& host) override;

private:
    JobHost Launch(const std::string& model_name);
};

}  // namespace schedulerHTTP::domain
