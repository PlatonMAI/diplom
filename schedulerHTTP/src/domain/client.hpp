#pragma once

#include <optional>
#include <string>
#include <vector>

#include <userver/formats/json/value.hpp>
#include <userver/formats/parse/to.hpp>

#include <domain/demand.hpp>
#include <domain/job.hpp>

namespace schedulerHTTP::domain {

struct Client {
    std::optional<int> id;
    std::optional<std::string> name;
    std::optional<std::vector<DemandPerModel>> demands;

    bool ValidateRegistration() const;
    bool ValidateUpdate() const;
};

struct RegisteredClient {
    int id;
    std::unordered_map<std::string, std::vector<domain::Job>> jobs_for_models;
};

}  // namespace schedulerHTTP::domain
