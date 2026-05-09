#include "local_jobs_helper.hpp"

#include <filesystem>
#include <stdexcept>

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <userver/engine/subprocess/process_starter.hpp>
#include <userver/engine/task/current_task.hpp>
#include <userver/formats/yaml.hpp>
#include <userver/fs/blocking/write.hpp>

#include <domain/exceptions/not_found.hpp>
#include <domain/jobs_helper/mappers.hpp>
#include <domain/logging.hpp>

namespace schedulerHTTP::domain {

namespace {

int GetFreePort() {
    int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) throw std::runtime_error("Failed to create socket for port selection");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;

    if (::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(sock);
        throw std::runtime_error("Failed to bind socket for port selection");
    }

    socklen_t len = sizeof(addr);
    if (::getsockname(sock, reinterpret_cast<sockaddr*>(&addr), &len) < 0) {
        ::close(sock);
        throw std::runtime_error("Failed to get socket name for port selection");
    }

    int port = ntohs(addr.sin_port);
    ::close(sock);
    return port;
}

}  // namespace

JobHost TLocalJobsHelper::Launch(const std::string& model_name) {
    const int grpc_port = GetFreePort();
    const int http_port = GetFreePort();
    const auto host = "localhost:" + std::to_string(http_port);

    LOG_INFO_WITH_MODEL_AND_HOST() << "Choose port for local jobs: grpc_port = " << grpc_port << ", http_port = " << http_port;

    const auto& model_config = app_config_->models.at(model_name);
    const auto& pool_config = model_config.local_pool;
    JobConfig job_config{
        .model_path = model_config.local_path,
        .replicas = pool_config.replicas_per_job,
        .batch_size = pool_config.batch_size,
        .batch_time_window_ms = pool_config.batch_time_window_ms,
        .queue_size = app_config_->inference_server.queue_size,
        .scheduler_mode = GetSchedulerMode(),
        .grpc_port = grpc_port,
        .http_port = http_port,
        .clients = app_config_->clients,
    };

    const auto& executable_path = app_config_->inference_server.local_path;

    const std::string server_dir = "servers/" + std::to_string(http_port);
    const std::string abs_server_dir =
        std::filesystem::absolute(server_dir).string();
    const std::string config_path = abs_server_dir + "/static_config.yaml";
    const std::string stdout_path = abs_server_dir + "/stdout.log";
    const std::string stderr_path = abs_server_dir + "/stderr.log";

    userver::fs::blocking::CreateDirectories(abs_server_dir);
    userver::fs::blocking::RewriteFileContents(
        config_path,
        userver::formats::yaml::ToString(
            userver::formats::yaml::ValueBuilder(job_config).ExtractValue())
    );
    LOG_INFO_WITH_MODEL_AND_HOST() << "Config file successfully writed: " << config_path;

    userver::engine::subprocess::ProcessStarter starter(
        userver::engine::current_task::GetTaskProcessor()
    );
    starter.Exec(
        "/bin/sh",
        {"-c", "cd " + abs_server_dir + " && exec " + executable_path + " > " + stdout_path + " 2> " + stderr_path}
    );
    LOG_INFO_WITH_MODEL_AND_HOST() << "Inference server successfully started: " << host;

    return host;
}

std::vector<Job> TLocalJobsHelper::Launch(const DemandPerModel& demand) {
    const auto& models_config = app_config_->models;
    if (models_config.find(demand.model) == models_config.end()) {
        throw exceptions::ModelNotFoundException();
    }

    const auto& model_config = models_config.at(demand.model);
    auto parallel_factor = demand.parallel_factor;

    const auto& pool_config = model_config.local_pool;
    std::vector<Job> jobs;
    while (parallel_factor > 0) {
        const auto parallel_factor_on_job = std::min(pool_config.workload_max / demand.workload_base, parallel_factor);
        parallel_factor -= parallel_factor_on_job;

        Job job;
        job.pool = "local";
        job.host = Launch(demand.model);
        job.workload_max = pool_config.workload_max;
        job.workload_full = parallel_factor_on_job * demand.workload_base;
        job.parallel_factor = parallel_factor_on_job;
        jobs.push_back(job);
    }

    return jobs;
}

JobMetaStats TLocalJobsHelper::GetMetaStats(const JobHost&) { return {}; }

}  // namespace schedulerHTTP::domain
