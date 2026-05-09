#include "view.hpp"

#include <userver/formats/serialize/common_containers.hpp>

#include <domain/exceptions/validation.hpp>
#include <domain/logging.hpp>
#include <handlers/clients/mappers.hpp>

namespace schedulerHTTP::handlers {

ClientsUpdate::ClientsUpdate(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : HttpHandlerBase(config, context),
      repository_(context.FindComponent<infrastructure::repositories::Repository>()) {}

std::string ClientsUpdate::HandleRequestThrow(
    const userver::server::http::HttpRequest& request,
    userver::server::request::RequestContext&) const {
    const auto body = userver::formats::json::FromString(request.RequestBody());
    const auto client = body.As<domain::Client>();
    if (!client.ValidateUpdate()) {
        throw domain::exceptions::UpdateClientValidationFailed();
    }

    const auto client_name = client.name;
    LOG_INFO_WITH_CLIENT_NAME() << "Successful client update validation";

    const auto jobs_for_models = repository_.UpdateClient(client);

    return userver::formats::json::ToString(
        userver::formats::json::ValueBuilder(jobs_for_models).ExtractValue()
    );
}

}  // namespace schedulerHTTP::handlers
