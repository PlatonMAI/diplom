#include "repository.hpp"

#include <algorithm>

#include <userver/clients/http/component.hpp>
#include <userver/components/component.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/engine/async.hpp>
#include <userver/engine/wait_all_checked.hpp>
#include <userver/logging/log.hpp>

#include <domain/app_config.hpp>
#include <domain/db_models.hpp>
#include <domain/demand.hpp>
#include <domain/exceptions/conflict.hpp>
#include <domain/jobs_helper/local_jobs_helper.hpp>
#include <domain/jobs_helper/yt_jobs_helper.hpp>
#include <domain/logging.hpp>
#include <infrastructure/queries/queries.hpp>
#include "domain/exceptions/not_found.hpp"

namespace schedulerHTTP::infrastructure::repositories {

Repository::Repository(const userver::components::ComponentConfig& config,
                       const userver::components::ComponentContext& context)
    : ComponentBase(config, context),
      pg_cluster_(
          context.FindComponent<userver::components::Postgres>("postgres-db-1").GetCluster()),
      jobs_helper_(
          context.FindComponent<domain::JobsHelperComponent>().GetHelper()),
      jobs_scheduler_(std::make_unique<domain::JobsScheduler>()) {}

std::vector<int> Repository::CreateJobs(userver::storages::postgres::Transaction& txn,
                                const std::string& model, const std::vector<domain::Job>& jobs) {
    std::vector<std::string> pools;
    pools.reserve(jobs.size());
    std::vector<std::string> hosts;
    hosts.reserve(jobs.size());
    std::vector<std::string> models(jobs.size(), model);
    std::vector<int> workloads_max;
    workloads_max.reserve(jobs.size());
    for (const auto& job : jobs) {
        pools.push_back(job.pool);
        hosts.push_back(job.host);
        workloads_max.push_back(job.workload_max);
    }

    auto result = txn.Execute(
        queries::kInsertJobs,
        pools,
        hosts,
        models,
        workloads_max
    );
    return result.AsContainer<std::vector<int>>();
}

void Repository::CreateClientJobs(userver::storages::postgres::Transaction& txn,
                                  int client_id, const std::vector<domain::Job>& jobs) {
    std::vector<domain::db_models::ClientJob> client_jobs(jobs.size());
    std::transform(jobs.begin(), jobs.end(), client_jobs.begin(),
        [&client_id](const auto& job){ return domain::db_models::ClientJob{
        .job_id = job.id,
        .client_id = client_id,
        .workload_full = job.workload_full,
        .parallel_factor = job.parallel_factor
    }; });
    txn.ExecuteDecomposeBulk(
        queries::kInsertClientsJobs,
        client_jobs
    );
}

std::vector<domain::Job> Repository::GiveJobs(userver::storages::postgres::Transaction& txn,
                                              int client_id, domain::DemandPerModel demand) {
    const auto model_name = demand.model;
    auto result = txn.Execute(
        queries::kGetFreeJobsForModel,
        demand.model,
        demand.workload_base,
        demand.parallel_factor
    );
    auto jobs_for_distribution = result.AsContainer<std::vector<domain::db_models::JobForDistribution>>(userver::storages::postgres::kRowTag);
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << jobs_for_distribution.size() << " Jobs for distribution successfully received";

    auto jobs = jobs_scheduler_->DistributeJobsForClient(jobs_for_distribution, demand);
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << jobs.size() << " Jobs successfully distributed; parallel_factor = " << demand.parallel_factor;

    const auto launched_jobs = jobs_helper_->Launch(demand);
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << launched_jobs.size() << " Jobs successfully launched";
    const auto job_ids = CreateJobs(txn, demand.model, launched_jobs);
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Launched jobs successfully created";

    for (size_t i = 0; i < launched_jobs.size(); ++i) {
        auto job = launched_jobs[i];
        job.id = job_ids[i];
        jobs.push_back(job);
    }

    CreateClientJobs(txn, client_id, jobs);
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Client jobs successfully created";

    return jobs;
}

void Repository::TakeAwayJobs(userver::storages::postgres::Transaction& txn, int client_id,
                              std::vector<domain::Job>& jobs, const domain::DemandPerModel& demand) {
    const auto& model_name = demand.model;
    auto parallel_factor = demand.parallel_factor;
    std::vector<domain::db_models::ClientJobUpdate> jobs_for_reduce;
    std::vector<domain::db_models::ClientJobDelete> jobs_for_delete;
    for (size_t i = 0; i < jobs.size() && parallel_factor > 0; ++i) {
        const auto take = std::min(jobs[i].parallel_factor, parallel_factor);
        jobs[i].parallel_factor -= take;
        jobs[i].workload_full -= take * demand.workload_base;
        parallel_factor -= take;

        if (jobs[i].workload_full == 0) {
            jobs_for_delete.push_back(domain::db_models::ClientJobDelete{
        jobs[i].id, client_id
            });
            jobs.erase(jobs.begin() + i);
            --i;
            continue;
        }
        jobs_for_reduce.emplace_back(domain::db_models::ClientJobUpdate{
            jobs[i].id, client_id, jobs[i].workload_full, jobs[i].parallel_factor
        });
    }

    txn.ExecuteDecomposeBulk(
        queries::kUpdateClientJobs,
        jobs_for_reduce
    );
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << jobs_for_reduce.size() << " Old jobs successfully reduced";

    txn.ExecuteDecomposeBulk(
        queries::kDeleteClientJobs,
        jobs_for_delete
    );
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << jobs_for_delete.size() << " Old jobs successfully deleted";
}

std::vector<domain::Job> Repository::RegisterDemand(int client_id, const domain::DemandPerModel& demand) {
    auto txn = pg_cluster_->Begin(
        userver::storages::postgres::ClusterHostType::kMaster,
        userver::storages::postgres::Transaction::RW
    );

    const auto jobs = GiveJobs(txn, client_id, demand);
    txn.Commit();
    return jobs;
}

domain::RegisteredClient Repository::RegisterClient(const domain::Client& client) {
    const auto& client_name = client.name.value();
    const auto result = pg_cluster_->Execute(
        userver::storages::postgres::ClusterHostType::kMaster,
        queries::kInsertClient,
        client_name
    );
    const auto optional_client_id = result.AsOptionalSingleRow<int>();
    if (!optional_client_id.has_value()) {
        throw domain::exceptions::ClientAlreadyExistsException();
    }
    const auto client_id = optional_client_id.value();
    LOG_INFO_WITH_CLIENT_NAME_AND_ID() << "Client successfully created";

    return {
        client_id,
        ProcessDemand(client_id, client.demands.value(), &Repository::RegisterDemand)
    };
}

std::vector<domain::Job> Repository::UpdateDemand(int client_id, const domain::DemandPerModel& demand) {
    const auto& model_name = demand.model;
    auto txn = pg_cluster_->Begin(
        userver::storages::postgres::ClusterHostType::kMaster,
        userver::storages::postgres::Transaction::RW
    );
    const auto result = txn.Execute(
        queries::kGetDemandForClient,
        model_name,
        client_id
    );
    const auto typed = result.AsSetOf<domain::db_models::JobForClient>(userver::storages::postgres::kRowTag);
    std::vector<domain::Job> jobs(typed.Size());
    std::transform(typed.begin(), typed.end(), jobs.begin(), [](const auto& job){ return domain::Job(job); });
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << jobs.size() << " Old jobs for client and model successfully received";

    if (jobs.size() == 0) {
        LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Only GiveJobs because jobs is empty";
        const auto new_jobs = GiveJobs(txn, client_id, demand);
        txn.Commit();
        return new_jobs;
    }

    const auto old_workload_base = jobs[0].workload_full / jobs[0].parallel_factor;
    int old_parallel_factor = 0;
    for (const auto& job : jobs) {
        old_parallel_factor += job.parallel_factor;
    }
    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "workload_base: old = " << old_workload_base << ", new = " << demand.workload_base
        << "; parallel_factor: old = " << old_parallel_factor << ", new = " << demand.parallel_factor;

    if (old_workload_base == demand.workload_base) {
        if (old_parallel_factor == demand.parallel_factor) {
            LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Demand not updated, returning";
            txn.Commit();
            return jobs;
        }

        auto new_demand = demand;
        new_demand.parallel_factor = abs(demand.parallel_factor - old_parallel_factor);

        if (old_parallel_factor < demand.parallel_factor) {
            LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Only give new jobs because workload_base is same and parallel_factor increased";
            const auto new_jobs = GiveJobs(txn, client_id, new_demand);
            for (const auto& new_job : new_jobs) {
                bool need_push = true;
                for (auto& job : jobs) {
                    if (job.id == new_job.id) {
                        job.parallel_factor += new_job.parallel_factor;
                        need_push = false;
                    }
                }

                if (need_push) {
                    jobs.push_back(new_job);
                }
            }
            txn.Commit();
            return jobs;
        }

        LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Only take away old jobs because workload_base is same and parallel_factor decreased";
        TakeAwayJobs(txn, client_id, jobs, new_demand);
        txn.Commit();
        return jobs;
    }

    LOG_INFO_WITH_CLIENT_ID_AND_MODEL() << "Take away old jobs and give new jobs";
    const domain::DemandPerModel old_demand{
        .model = model_name,
        .workload_base = old_workload_base,
        .parallel_factor = old_parallel_factor,
    };
    TakeAwayJobs(txn, client_id, jobs, old_demand);
    const auto new_jobs = GiveJobs(txn, client_id, demand);
    txn.Commit();
    return new_jobs;
}

std::unordered_map<std::string, std::vector<domain::Job>> Repository::UpdateClient(const domain::Client& client) {
    const auto& client_id = client.id.value();
    pg_cluster_->Execute(
        userver::storages::postgres::ClusterHostType::kMaster,
        queries::kPingClient,
        client_id
    );

    return ProcessDemand(client_id, client.demands.value(), &Repository::UpdateDemand);
}

std::unordered_map<std::string, std::vector<domain::Job>>
        Repository::ProcessDemand(int client_id, std::vector<domain::DemandPerModel> demands,
                                  std::vector<domain::Job> (Repository::*processor)(int, const domain::DemandPerModel&)) {
    std::vector<userver::engine::TaskWithResult<std::vector<domain::Job>>> tasks;
    tasks.reserve(demands.size());

    for (const auto& demand : demands) {
        tasks.push_back(
            userver::engine::AsyncNoSpan([this, processor, &client_id, &demand] {
                return (this->*processor)(client_id, demand);
            })
        );
    }

    userver::engine::WaitAllChecked(tasks);
    LOG_INFO_WITH_CLIENT_ID() << "Client demands successfully processed";

    std::unordered_map<std::string, std::vector<domain::Job>> jobs_for_models;
    for (size_t i = 0; i < tasks.size(); ++i) {
        jobs_for_models[demands[i].model] = tasks[i].Get();
    }

    return jobs_for_models;
}

void Repository::DropClient(int client_id) {
    const auto result = pg_cluster_->Execute(
        userver::storages::postgres::ClusterHostType::kMaster,
        queries::kDeleteAllClientJobs,
        client_id
    );
    const auto deleted = result.RowsAffected();
    LOG_INFO_WITH_CLIENT_ID() << deleted << " client jobs successfully deleted";
}

void Repository::RedistributeJobs() {
    auto txn = pg_cluster_->Begin(
        userver::storages::postgres::ClusterHostType::kMaster,
        userver::storages::postgres::Transaction::RW
    );

    auto result = txn.Execute(
        queries::kGetAllClientsJobs
    );
    const auto jobs = result.AsContainer<std::vector<domain::db_models::ClientJobForRedistribution>>(userver::storages::postgres::kRowTag);
    LOG_INFO() << jobs.size() << " Jobs for redistribution successfully received";

    const auto [new_jobs, freed_jobs] = jobs_scheduler_->RedistributeJobs(jobs);
    LOG_INFO() << "Jobs successfully redistributed. " << freed_jobs.size() << " jobs successfully freed";

    result = txn.Execute(
        queries::kDeleteJobs,
        freed_jobs
    );
    const auto deleted_job_hosts = result.AsContainer<std::vector<std::string>>();
    LOG_INFO() << deleted_job_hosts.size() << " Jobs successfully deleted from db";
    for (const auto& host : deleted_job_hosts) {
        jobs_helper_->Abort(host);
    }
    LOG_INFO() << deleted_job_hosts.size() << " Jobs successfully aborted";

    std::vector<domain::db_models::ClientJobDelete> clients_jobs_for_delete;
    std::vector<domain::db_models::ClientJob> clients_jobs_for_create;
    for (const auto& job : new_jobs) {
        if (job.parallel_factor == 0) {
            clients_jobs_for_delete.push_back({job.job_id, job.client_id});
            continue;
        }
        clients_jobs_for_create.push_back(job);
    }

    txn.ExecuteDecomposeBulk(
        queries::kDeleteClientJobs,
        clients_jobs_for_delete
    );
    LOG_INFO() << clients_jobs_for_delete.size() << " ClientsJobs successfully deleted";

    txn.ExecuteDecomposeBulk(
        queries::kInsertClientsJobsWithConflict,
        clients_jobs_for_create
    );
    LOG_INFO() << clients_jobs_for_create.size() << " ClientsJobs successfully inserted";
}

std::string Repository::GetJobHost(int job_id) {
    const auto result = pg_cluster_->Execute(
        userver::storages::postgres::ClusterHostType::kSlave,
        queries::kGetJobHost,
        job_id
    );
    const auto host = result.AsOptionalSingleRow<std::string>();

    if (!host.has_value()) {
        throw domain::exceptions::JobNotFoundException();
    }
    return host.value();
}
domain::JobConfig Repository::GetJobConfig(int job_id) {
    return jobs_helper_->GetConfig(GetJobHost(job_id));
}
domain::JobAllStats Repository::GetJobStats(const std::string& host) {
    return domain::JobAllStats{
        jobs_helper_->GetStats(host),
        jobs_helper_->GetMetaStats(host),
    };
}
domain::JobAllStats Repository::GetJobStats(int job_id) {
    return GetJobStats(GetJobHost(job_id));
}
std::unordered_map<int, domain::JobAllStats> Repository::GetJobsStats() {
    const auto result = pg_cluster_->Execute(
        userver::storages::postgres::ClusterHostType::kSlave,
        queries::kGetAllJobHosts
    );
    const auto jobs = result.AsContainer<std::vector<domain::db_models::JobWithHost>>();
    std::unordered_map<int, domain::JobAllStats> stats;
    for (const auto& job : jobs) {
        stats[job.id] = GetJobStats(job.host);
    }
    return stats;
}

}  // namespace schedulerHTTP::infrastructure::repositories
