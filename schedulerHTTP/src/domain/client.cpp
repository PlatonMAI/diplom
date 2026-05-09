#include "client.hpp"

namespace schedulerHTTP::domain {

bool Client::ValidateRegistration() const {
    return name.has_value();
};

bool Client::ValidateUpdate() const {
    return id.has_value() && demands.has_value() && demands.value().size() != 0;
};

}  // namespace schedulerHTTP::domain
