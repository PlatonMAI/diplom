#include "mappers.hpp"

#include <userver/formats/json/value_builder.hpp>
#include <userver/formats/parse/common_containers.hpp>

namespace schedulerHTTP::domain {

// config

userver::formats::json::Value Serialize(
    const ClientConfig& config,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["weight"] = config.weight;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const JobConfig& config,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["replicas"] = config.replicas;
    builder["batch_size"] = config.batch_size;
    builder["batch_time_window_ms"] = config.batch_time_window_ms;
    builder["queue_size"] = config.queue_size;
    builder["scheduler_mode"] = config.scheduler_mode;
    builder["grpc_port"] = config.grpc_port;
    builder["http_port"] = config.http_port;
    builder["clients"] = config.clients;
    return builder.ExtractValue();
}

// stats

userver::formats::json::Value Serialize(
    const LatencyPercentiles& percentiles,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    if (percentiles.p50.has_value()) {
        builder["p50"] = percentiles.p50.value();
    }
    if (percentiles.p75.has_value()) {
        builder["p75"] = percentiles.p75.value();
    }
    if (percentiles.p90.has_value()) {
        builder["p90"] = percentiles.p90.value();
    }
    if (percentiles.p95.has_value()) {
        builder["p95"] = percentiles.p95.value();
    }
    if (percentiles.p99.has_value()) {
        builder["p99"] = percentiles.p99.value();
    }
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const LatencyStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["queue_wait_ms"] = stats.queue_wait_ms;
    builder["inference_ms"] = stats.inference_ms;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const ClientStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["requests"] = stats.requests;
    builder["queue_wait_ms"] = stats.queue_wait_ms;
    builder["inference_ms"] = stats.inference_ms;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const JobStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["uptime_seconds"] = stats.uptime_seconds;
    builder["total_requests"] = stats.total_requests;
    builder["global"] = stats.global;
    builder["clients"] = stats.clients;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const JobMetaStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["gpu_utilization"] = stats.gpu_utilization;
    builder["sm_gpu_utilization"] = stats.sm_gpu_utilization;
    builder["gpu_memory_usage"] = stats.gpu_memory_usage;
    return builder.ExtractValue();
}

userver::formats::json::Value Serialize(
    const JobAllStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>) {
    userver::formats::json::ValueBuilder builder;
    builder["stats"] = stats.stats;
    builder["meta_stats"] = stats.meta_stats;
    return builder.ExtractValue();
}

}  // namespace schedulerHTTP::domain
