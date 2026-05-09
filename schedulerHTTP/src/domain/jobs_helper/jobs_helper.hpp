#pragma once

#include <string>
#include <vector>

#include <userver/clients/http/client.hpp>

#include <domain/app_config.hpp>
#include <domain/demand.hpp>
#include <domain/job.hpp>

namespace schedulerHTTP::domain {

using JobHost = std::string;

class IJobsHelper {
public:
    IJobsHelper(std::shared_ptr<AppConfig> config, userver::clients::http::Client& http_client);
    virtual ~IJobsHelper() = default;

    virtual std::vector<Job> Launch(const DemandPerModel& demand) = 0;
    virtual JobMetaStats GetMetaStats(const JobHost& host) = 0;

    void Abort(const JobHost& host);
    bool Ping(const JobHost& host);
    JobConfig GetConfig(const JobHost& host);
    JobStats GetStats(const JobHost& host);

protected:
    std::string GetSchedulerMode();

    std::shared_ptr<AppConfig> app_config_;
    userver::clients::http::Client& http_client_;
};

class JobsHelperComponent final : public userver::components::ComponentBase {
public:
    static constexpr std::string_view kName = "jobs-helper";

    JobsHelperComponent(const userver::components::ComponentConfig&,
                              const userver::components::ComponentContext&);

    const std::shared_ptr<IJobsHelper>& GetHelper() const { return helper_; }

private:
    std::shared_ptr<IJobsHelper> helper_;
};

}  // namespace schedulerHTTP::domain
