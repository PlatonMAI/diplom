#pragma once

#include <string>
#include <unordered_map>

#include <userver/components/component_base.hpp>
#include <userver/yaml_config/schema.hpp>
#include <userver/yaml_config/yaml_config.hpp>

namespace schedulerHTTP::domain {

struct PoolConfig {
    int replicas_per_job;
    int batch_size;
    int batch_time_window_ms;
    int workload_max;
};

struct ModelConfig {
    PoolConfig local_pool;
    PoolConfig default_yt_pool;
    std::unordered_map<std::string, PoolConfig> yt_pools;
    std::string local_path;
    std::string yt_path;
};

struct ClientConfig {
    int weight;
};

struct YtConfig {
    std::string proxy;
    std::string pool;
    std::vector<std::string> pool_trees;
};

struct SchedulerConfig {
    bool local_mode;
    YtConfig yt_config;
    int jobs_ping_interval_ms;
};

struct InferenceServerConfig {
    std::string local_path;
    std::string yt_path;
    bool enable_client_prioritization;
    int queue_size;
};

struct AppConfig {
    std::unordered_map<std::string, ClientConfig> clients;
    int clients_ping_timeout_ms;
    std::unordered_map<std::string, ModelConfig> models;
    SchedulerConfig scheduler;
    InferenceServerConfig inference_server;
};

// Parse overloads — must be in the same namespace as the structs for ADL
PoolConfig Parse(const userver::yaml_config::YamlConfig& value,
                 userver::formats::parse::To<PoolConfig>);
ModelConfig Parse(const userver::yaml_config::YamlConfig& value,
                  userver::formats::parse::To<ModelConfig>);
ClientConfig Parse(const userver::yaml_config::YamlConfig& value,
                   userver::formats::parse::To<ClientConfig>);
SchedulerConfig Parse(const userver::yaml_config::YamlConfig& value,
                        userver::formats::parse::To<SchedulerConfig>);
InferenceServerConfig Parse(const userver::yaml_config::YamlConfig& value,
                             userver::formats::parse::To<InferenceServerConfig>);

class AppConfigComponent final : public userver::components::ComponentBase {
public:
    static constexpr std::string_view kName = "app-config";

    AppConfigComponent(const userver::components::ComponentConfig&,
                              const userver::components::ComponentContext&);

    const std::shared_ptr<AppConfig>& GetConfig() const { return config_; }

    static userver::yaml_config::Schema GetStaticConfigSchema();

private:
    std::shared_ptr<AppConfig> config_;
};

}  // namespace schedulerHTTP::domain
