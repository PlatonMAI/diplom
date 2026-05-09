#include "view.hpp"

#include <userver/formats/serialize/common_containers.hpp>

#include <domain/exceptions/validation.hpp>
#include <domain/logging.hpp>
#include <handlers/jobs/mappers.hpp>

namespace schedulerHTTP::handlers {

GetJobStats::GetJobStats(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : HttpHandlerBase(config, context),
      repository_(context.FindComponent<infrastructure::repositories::Repository>()) {}

std::string GetJobStats::HandleRequestThrow(
    const userver::server::http::HttpRequest& request,
    userver::server::request::RequestContext&) const {
    const auto job_id = std::stoi(request.GetPathArg(0));

    const auto stats = repository_.GetJobStats(job_id);

    return userver::formats::json::ToString(
        userver::formats::json::ValueBuilder(stats).ExtractValue()
    );
}

}  // namespace schedulerHTTP::handlers
