#include "jobs_helper.hpp"

#include <userver/clients/http/component.hpp>
#include <userver/components/component.hpp>
#include <userver/formats/json/serialize.hpp>

#include <domain/jobs_helper/mappers.hpp>
#include <domain/jobs_helper/local_jobs_helper.hpp>
#include <domain/jobs_helper/yt_jobs_helper.hpp>
#include <domain/logging.hpp>

namespace schedulerHTTP::domain {

IJobsHelper::IJobsHelper(std::shared_ptr<AppConfig> app_config, userver::clients::http::Client& http_client)
    : app_config_(app_config), http_client_(http_client) {}

void IJobsHelper::Abort(const JobHost& host) {
    http_client_.CreateRequest()
        .post("http://" + host + "/abort")
        .timeout(std::chrono::seconds(5))
        .perform()
        ->raise_for_status();
}

bool IJobsHelper::Ping(const JobHost& host) {
    auto response = http_client_.CreateRequest()
        .get("http://" + host + "/ping")
        .timeout(std::chrono::seconds(5))
        .perform();
    return response->status_code() == 200;
}

JobConfig IJobsHelper::GetConfig(const JobHost& host) {
    auto response = http_client_.CreateRequest()
        .get("http://" + host + "/config")
        .timeout(std::chrono::seconds(5))
        .perform();
    response->raise_for_status();
    return userver::formats::json::FromString(response->body()).As<JobConfig>();
}

JobStats IJobsHelper::GetStats(const JobHost& host) {
    auto response = http_client_.CreateRequest()
        .get("http://" + host + "/stats")
        .timeout(std::chrono::seconds(5))
        .perform();
    response->raise_for_status();
    return userver::formats::json::FromString(response->body()).As<JobStats>();
}

std::string IJobsHelper::GetSchedulerMode() {
    if (app_config_->inference_server.enable_client_prioritization) {
        return "weighted_priority";
    }
    return "fifo";
}

JobsHelperComponent::JobsHelperComponent(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : ComponentBase(config, context) {
    const auto app_config =
        context.FindComponent<domain::AppConfigComponent>().GetConfig();
    auto& http_client =
        context.FindComponent<userver::components::HttpClient>().GetHttpClient();

    if (app_config->scheduler.local_mode) {
        helper_ = std::make_shared<TLocalJobsHelper>(app_config, http_client);
        LOG_INFO() << "LocalJobsHelper successfully initialized";
    } else {
        helper_ = std::make_shared<TYtJobsHelper>(app_config, http_client);
        LOG_INFO() << "YtJobsHelper successfully initialized";
    }
}

}  // namespace schedulerHTTP::domain
