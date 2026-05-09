#pragma once

#include <userver/server/handlers/exceptions.hpp>

namespace schedulerHTTP::domain::exceptions {

class ModelNotFoundException: public userver::server::handlers::ResourceNotFound
{};

class JobNotFoundException: public userver::server::handlers::ResourceNotFound
{};

} // namespace armai::domain::utils::exceptions
