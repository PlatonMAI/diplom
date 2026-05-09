#include "view.hpp"

#include <userver/formats/serialize/common_containers.hpp>

#include <domain/exceptions/validation.hpp>
#include <domain/logging.hpp>
#include <handlers/clients/mappers.hpp>

namespace schedulerHTTP::handlers {

ClientsRegister::ClientsRegister(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : HttpHandlerBase(config, context),
      repository_(context.FindComponent<infrastructure::repositories::Repository>()) {}

std::string ClientsRegister::HandleRequestThrow(
    const userver::server::http::HttpRequest& request,
    userver::server::request::RequestContext&) const {
    const auto body = userver::formats::json::FromString(request.RequestBody());
    const auto client = body.As<domain::Client>();
    if (!client.ValidateRegistration()) {
        throw domain::exceptions::RegistrationClientValidationFailed();
    }

    const auto client_name = client.name;
    LOG_INFO_WITH_CLIENT_NAME() << "Successful client registration validation";

    const auto registered_client = repository_.RegisterClient(client);

    return userver::formats::json::ToString(
        userver::formats::json::ValueBuilder(registered_client).ExtractValue()
    );
}

}  // namespace schedulerHTTP::handlers
