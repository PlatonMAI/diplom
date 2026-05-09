#pragma once

#include <userver/components/component.hpp>
#include <userver/server/handlers/http_handler_base.hpp>

#include <infrastructure/repositories/repository.hpp>

namespace schedulerHTTP::handlers {

class ClientsRegister final : public userver::server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "clients-register";

    ClientsRegister(const userver::components::ComponentConfig&,
                    const userver::components::ComponentContext&);

    std::string HandleRequestThrow(const userver::server::http::HttpRequest&,
                                   userver::server::request::RequestContext&) const override;

private:
    infrastructure::repositories::Repository& repository_;
};

}  // namespace schedulerHTTP::handlers
