#include "mappers.hpp"

#include <userver/formats/json/value_builder.hpp>
#include <userver/formats/parse/common_containers.hpp>
#include <userver/formats/serialize/common_containers.hpp>

namespace schedulerHTTP::domain {

DemandPerModel Parse(const userver::formats::json::Value& value,
                   userver::formats::parse::To<DemandPerModel>) {
    return {
        value["model"].As<std::string>(),
        value["workload_base"].As<int>(),
        value["parallel_factor"].As<int>(),
    };
}

Client Parse(const userver::formats::json::Value& value,
             userver::formats::parse::To<Client>) {
    return {
        value["id"].As<std::optional<int>>(),
        value["name"].As<std::optional<std::string>>(),
        value["demands"].As<std::vector<DemandPerModel>>(),
    };
}

userver::formats::json::Value Serialize(
    const Job& job,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["host"] = job.host;
    builder["parallel_factor"] = job.parallel_factor;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const RegisteredClient& client,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["id"] = client.id;
    builder["jobs_for_models"] = client.jobs_for_models;
    return builder.ExtractValue();
}

}  // namespace schedulerHTTP::domain
