#include <domain/app_config.hpp>

#include <userver/components/component_config.hpp>
#include <userver/formats/parse/common_containers.hpp>
#include <userver/yaml_config/merge_schemas.hpp>

namespace schedulerHTTP::domain {

PoolConfig Parse(const userver::yaml_config::YamlConfig& value,
                 userver::formats::parse::To<PoolConfig>) {
    return {
        value["replicas_per_job"].As<int>(),
        value["batch_size"].As<int>(),
        value["batch_time_window_ms"].As<int>(),
        value["workload_max"].As<int>(),
    };
}

ModelConfig Parse(const userver::yaml_config::YamlConfig& value,
                  userver::formats::parse::To<ModelConfig>) {
    return {
        value["local_pool"].As<PoolConfig>(),
        value["default_yt_pool"].As<PoolConfig>(),
        value["yt_pools"].As<std::unordered_map<std::string, PoolConfig>>(),
        value["local_path"].As<std::string>(),
        value["yt_path"].As<std::string>(),
    };
}

ClientConfig Parse(const userver::yaml_config::YamlConfig& value,
                   userver::formats::parse::To<ClientConfig>) {
    return {
        value["weight"].As<int>(),
    };
}

YtConfig Parse(const userver::yaml_config::YamlConfig& value,
                   userver::formats::parse::To<YtConfig>) {
    return {
        value["proxy"].As<std::string>(),
        value["pool"].As<std::string>(),
        value["pool_trees"].As<std::vector<std::string>>(),
    };
}

SchedulerConfig Parse(const userver::yaml_config::YamlConfig& value,
                        userver::formats::parse::To<SchedulerConfig>) {
    return {
        value["local_mode"].As<bool>(),
        value["yt"].As<YtConfig>(),
        value["jobs_ping_interval_ms"].As<int>(),
    };
}

InferenceServerConfig Parse(const userver::yaml_config::YamlConfig& value,
                             userver::formats::parse::To<InferenceServerConfig>) {
    return {
        value["local_path"].As<std::string>(),
        value["yt_path"].As<std::string>(),
        value["enable_client_prioritization"].As<bool>(),
        value["queue_size"].As<int>(),
    };
}

AppConfigComponent::AppConfigComponent(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : ComponentBase(config, context) {
    config_ = std::make_shared<AppConfig>(
        config["clients"].As<std::unordered_map<std::string, ClientConfig>>(),
        config["clients_ping_timeout_ms"].As<int>(),
        config["models"].As<std::unordered_map<std::string, ModelConfig>>(),
        config["scheduler"].As<SchedulerConfig>(),
        config["inference_server"].As<InferenceServerConfig>()
    );
}

userver::yaml_config::Schema AppConfigComponent::GetStaticConfigSchema() {
    return userver::yaml_config::MergeSchemas<ComponentBase>(R"(
type: object
description: App configuration
additionalProperties: false
properties:
    clients:
        type: object
        properties: {}
        description: List of clients
        additionalProperties:
            type: object
            description: Client in list
            additionalProperties: false
            properties:
                name:
                    type: string
                    description: Client name
                weight:
                    type: integer
                    description: Client weight
    clients_ping_timeout_ms:
        type: integer
        description: Client ping timeout in milliseconds
    models:
        type: object
        description: List of models
        properties: {}
        additionalProperties:
            type: object
            description: Model in list
            additionalProperties: false
            properties:
                name:
                    type: string
                    description: Model name
                local_pool:
                    type: object
                    description: Local pool config
                    additionalProperties: false
                    properties:
                        name:
                            type: string
                            description: Pool name
                        replicas_per_job:
                            type: integer
                            description: Number of replicas per job
                        batch_size:
                            type: integer
                            description: Batch size
                        batch_time_window_ms:
                            type: integer
                            description: Time window for batch
                        workload_max:
                            type: integer
                            description: Maximum workload units this pool can handle
                default_yt_pool:
                    type: object
                    description: Default yt pool config
                    additionalProperties: false
                    properties:
                        name:
                            type: string
                            description: Pool name
                        replicas_per_job:
                            type: integer
                            description: Number of replicas per job
                        batch_size:
                            type: integer
                            description: Batch size
                        batch_time_window_ms:
                            type: integer
                            description: Time window for batch
                        workload_max:
                            type: integer
                            description: Maximum workload units this pool can handle
                yt_pools:
                    type: object
                    description: Yt pools config
                    properties: {}
                    additionalProperties:
                        type: object
                        description: Yt pool config
                        additionalProperties: false
                        properties:
                            name:
                                type: string
                                description: Pool name
                            replicas_per_job:
                                type: integer
                                description: Number of replicas per job
                            batch_size:
                                type: integer
                                description: Batch size
                            batch_time_window_ms:
                                type: integer
                                description: Time window for batch
                            workload_max:
                                type: integer
                                description: Maximum workload units this pool can handle
                yt_path:
                    type: string
                    description: YTSaurus path
                local_path:
                    type: string
                    description: Local filesystem path
    scheduler:
        type: object
        description: Scheduler algorithm settings
        additionalProperties: false
        properties:
            local_mode:
                type: boolean
                description: Run inference server locally instead of via YTSaurus
            yt:
                type: object
                description: YTsaurus config
                additionalProperties: false
                properties:
                    proxy:
                        type: string
                        description: YTSaurus proxy for remote inference
                    pool:
                        type: string
                        description: YTSaurus pool for remote inference
                    pool_trees:
                        type: array
                        description: YTSaurus pool trees for remote inference
                        items:
                            type: string
                            description: YTSaurus pool tree for remote inference
            jobs_ping_interval_ms:
                type: integer
                description: Interval between job health pings in milliseconds
    inference_server:
        type: object
        description: Inference server binary location
        additionalProperties: false
        properties:
            yt_path:
                type: string
                description: YTSaurus path to inference server binary
            local_path:
                type: string
                description: Local filesystem path to inference server binary
            enable_client_prioritization:
                type: boolean
                description: Run inference servers with scheduler_mode = 'weighted_priority'
            queue_size:
                type: integer
                description: Size of the request queue on the server
)");
}

}  // namespace schedulerHTTP::domain
