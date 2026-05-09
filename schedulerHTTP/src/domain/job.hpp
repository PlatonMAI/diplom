#pragma once

#include <optional>
#include <string>
#include <unordered_map>

#include <domain/app_config.hpp>
#include <domain/db_models.hpp>

namespace schedulerHTTP::domain {

struct Job {
    int id;
    std::string pool;
    std::string host;
    int workload_max;
    int workload_full;
    int parallel_factor;

    Job() = default;
    Job(const db_models::JobForDistribution& job) : id(job.id), host(job.host) {}
    Job(const db_models::JobForClient& job)
        : id(job.id), host(job.host), workload_full(job.workload_full), parallel_factor(job.parallel_factor) {}
};

struct JobConfig {
    std::string model_path;
    int replicas;
    int batch_size;
    int batch_time_window_ms;
    int queue_size;
    std::string scheduler_mode;
    int grpc_port;
    int http_port;
    std::unordered_map<std::string, ClientConfig> clients;
};

struct LatencyPercentiles {
    std::optional<double> p50;
    std::optional<double> p75;
    std::optional<double> p90;
    std::optional<double> p95;
    std::optional<double> p99;
};

struct LatencyStats {
    LatencyPercentiles queue_wait_ms;
    LatencyPercentiles inference_ms;
};

struct ClientStats {
    int requests;
    LatencyPercentiles queue_wait_ms;
    LatencyPercentiles inference_ms;
};

struct JobStats {
    double uptime_seconds;
    int queue_size_current;
    int total_requests;
    LatencyStats global;
    std::unordered_map<std::string, ClientStats> clients;
};

struct JobMetaStats {
    double gpu_utilization;
    double sm_gpu_utilization;
    double gpu_memory_usage;
};

struct JobAllStats {
    JobStats stats;
    JobMetaStats meta_stats;
};

}  // namespace schedulerHTTP::domain
