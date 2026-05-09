#pragma once

#include <memory>
#include <string>

#include <userver/components/component_base.hpp>
#include <userver/storages/postgres/cluster.hpp>

#include <domain/client.hpp>
#include <domain/jobs_helper/jobs_helper.hpp>
#include <domain/jobs_scheduler.hpp>

namespace schedulerHTTP::infrastructure::repositories {

class Repository final : public userver::components::ComponentBase {
public:
    static constexpr std::string_view kName = "scheduler-repository";

    Repository(const userver::components::ComponentConfig&,
               const userver::components::ComponentContext&);

    domain::RegisteredClient RegisterClient(const domain::Client& client);
    std::unordered_map<std::string, std::vector<domain::Job>> UpdateClient(const domain::Client& client);
    void DropClient(int client_id);

    domain::JobConfig GetJobConfig(int job_id);
    domain::JobAllStats GetJobStats(int job_id);
    std::unordered_map<int, domain::JobAllStats> GetJobsStats();

    void CheckDeadsClients();
    void CheckDeadsJobs();
    void RedistributeJobs();

private:
    userver::storages::postgres::ClusterPtr pg_cluster_;
    std::shared_ptr<domain::IJobsHelper> jobs_helper_;
    std::unique_ptr<domain::JobsScheduler> jobs_scheduler_;

    std::vector<int> CreateJobs(userver::storages::postgres::Transaction& txn,
                                const std::string& model, const std::vector<domain::Job>& jobs);
    void CreateClientJobs(userver::storages::postgres::Transaction& txn,
                          int client_id, const std::vector<domain::Job>& jobs);

    std::vector<domain::Job> GiveJobs(userver::storages::postgres::Transaction& txn,
                                      int client_id, domain::DemandPerModel demand);
    void TakeAwayJobs(userver::storages::postgres::Transaction& txn, int client_id,
                      std::vector<domain::Job>& jobs, const domain::DemandPerModel& demand);
    std::vector<domain::Job> RegisterDemand(int client_id, const domain::DemandPerModel& demand);
    std::vector<domain::Job> UpdateDemand(int client_id, const domain::DemandPerModel& demand);
    std::unordered_map<std::string, std::vector<domain::Job>>
        ProcessDemand(int client_id, std::vector<domain::DemandPerModel> demands,
                      std::vector<domain::Job> (Repository::*processor)(int, const domain::DemandPerModel&));

    std::string GetJobHost(int job_id);
    domain::JobAllStats GetJobStats(const std::string& host);
};

}  // namespace schedulerHTTP::infrastructure::repositories
