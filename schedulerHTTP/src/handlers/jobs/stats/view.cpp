#include "view.hpp"

#include <userver/formats/serialize/common_containers.hpp>

#include <domain/exceptions/validation.hpp>
#include <domain/logging.hpp>
#include <handlers/jobs/mappers.hpp>

namespace schedulerHTTP::handlers {

GetJobsStats::GetJobsStats(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : HttpHandlerBase(config, context),
      repository_(context.FindComponent<infrastructure::repositories::Repository>()) {}

std::string GetJobsStats::HandleRequestThrow(
    const userver::server::http::HttpRequest&,
    userver::server::request::RequestContext&) const {
    const auto stats = repository_.GetJobsStats();

    return userver::formats::json::ToString(
        userver::formats::json::ValueBuilder(stats).ExtractValue()
    );
}

}  // namespace schedulerHTTP::handlers
