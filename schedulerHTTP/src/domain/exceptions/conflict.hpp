#pragma once

#include <userver/server/handlers/exceptions.hpp>

namespace schedulerHTTP::domain::exceptions {

class ClientAlreadyExistsException: public userver::server::handlers::ConflictError
{};

} // namespace armai::domain::utils::exceptions
