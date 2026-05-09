#include "view.hpp"

#include <userver/formats/serialize/common_containers.hpp>

#include <domain/exceptions/validation.hpp>
#include <domain/logging.hpp>
#include <handlers/clients/mappers.hpp>

namespace schedulerHTTP::handlers {

ClientsDrop::ClientsDrop(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : HttpHandlerBase(config, context),
      repository_(context.FindComponent<infrastructure::repositories::Repository>()) {}

std::string ClientsDrop::HandleRequestThrow(
    const userver::server::http::HttpRequest& request,
    userver::server::request::RequestContext&) const {
    const auto client_id = stoi(request.GetArg("client_id"));

    repository_.DropClient(client_id);

    return "ok";
}

}  // namespace schedulerHTTP::handlers
