#include "mappers.hpp"

#include <userver/formats/parse/common_containers.hpp>

namespace schedulerHTTP::domain {

ClientConfig Parse(const userver::formats::json::Value& value,
                      userver::formats::parse::To<ClientConfig>) {
    return {value["weight"].As<int>()};
}

LatencyPercentiles Parse(const userver::formats::json::Value& value,
                         userver::formats::parse::To<LatencyPercentiles>) {
    return {
        value["p50"].As<std::optional<double>>(),
        value["p75"].As<std::optional<double>>(),
        value["p90"].As<std::optional<double>>(),
        value["p95"].As<std::optional<double>>(),
        value["p99"].As<std::optional<double>>(),
    };
}

LatencyStats Parse(const userver::formats::json::Value& value,
                   userver::formats::parse::To<LatencyStats>) {
    return {
        value["queue_wait_ms"].As<LatencyPercentiles>(),
        value["inference_ms"].As<LatencyPercentiles>(),
    };
}

ClientStats Parse(const userver::formats::json::Value& value,
                  userver::formats::parse::To<ClientStats>) {
    return {
        value["requests"].As<int>(),
        value["queue_wait_ms"].As<LatencyPercentiles>(),
        value["inference_ms"].As<LatencyPercentiles>(),
    };
}

JobConfig Parse(const userver::formats::json::Value& value,
                userver::formats::parse::To<JobConfig>) {
    return {
        value["model_path"].As<std::string>(),
        value["replicas"].As<int>(),
        value["batch_size"].As<int>(),
        value["batch_time_window_ms"].As<int>(),
        value["queue_size"].As<int>(),
        value["scheduler_mode"].As<std::string>(),
        value["grpc_port"].As<int>(),
        value["http_port"].As<int>(),
        value["clients"].As<std::unordered_map<std::string, ClientConfig>>(),
    };
}

JobStats Parse(const userver::formats::json::Value& value,
               userver::formats::parse::To<JobStats>) {
    return {
        value["uptime_seconds"].As<double>(),
        value["queue_size_current"].As<int>(),
        value["total_requests"].As<int>(),
        value["global"].As<LatencyStats>(),
        value["clients"].As<std::unordered_map<std::string, ClientStats>>(),
    };
}

userver::formats::yaml::Value Serialize(
    const JobConfig& config,
    userver::formats::serialize::To<userver::formats::yaml::Value>) {
    userver::formats::yaml::ValueBuilder builder;
    builder["model_path"] = config.model_path;
    builder["replicas"] = config.replicas;
    builder["batch_size"] = config.batch_size;
    builder["batch_time_window_ms"] = config.batch_time_window_ms;
    builder["queue_size"] = config.queue_size;
    builder["scheduler_mode"] = config.scheduler_mode;
    builder["grpc_port"] = config.grpc_port;
    builder["http_port"] = config.http_port;
    for (const auto& [name, client_cfg] : config.clients) {
        builder["clients"][name]["weight"] = client_cfg.weight;
    }
    return builder.ExtractValue();
}

}  // namespace schedulerHTTP::domain
