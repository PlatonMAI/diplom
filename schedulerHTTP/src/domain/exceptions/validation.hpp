#pragma once

#include <userver/server/handlers/exceptions.hpp>

namespace schedulerHTTP::domain::exceptions {

class ValidationFailedException: public userver::server::handlers::CustomHandlerException
{
public:
    ValidationFailedException()
        : CustomHandlerException(userver::server::handlers::HandlerErrorCode::kClientError) {}
};

class RegistrationClientValidationFailed : public ValidationFailedException {};
class UpdateClientValidationFailed : public ValidationFailedException {};

} // namespace armai::domain::utils::exceptions
