#include "jobs_scheduler.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

#include <domain/db_models.hpp>
#include <domain/logging.hpp>

namespace schedulerHTTP::domain {

std::vector<Job> JobsScheduler::DistributeJobsForClient(const std::vector<db_models::JobForDistribution>& jobs,
                                                      DemandPerModel& demand) {
    std::vector<Job> allocated_jobs;
    for (size_t i = 0; i < jobs.size() && demand.parallel_factor > 0; ++i) {
        LOG_INFO() << jobs[i].workload_free << " " << demand.workload_base;
        const auto take = std::min(jobs[i].workload_free / demand.workload_base, demand.parallel_factor);
        demand.parallel_factor -= take;

        allocated_jobs.push_back(Job(jobs[i]));
        allocated_jobs[i].workload_full = demand.workload_base * take;
        allocated_jobs[i].parallel_factor = take;
    }

    return allocated_jobs;
}

std::pair<std::vector<db_models::ClientJob>, std::vector<int>> JobsScheduler::RedistributeJobs(const std::vector<db_models::ClientJobForRedistribution>& jobs) {
    struct ClientInfo {
        int workload_base = 0;
        int total_demand = 0;
        std::vector<int> current_job_ids;
    };

    struct JobInfo {
        int workload_max = 0;
        int remaining = 0;
    };

    std::unordered_map<int, ClientInfo> client_map;
    std::unordered_map<int, JobInfo> job_map;
    std::map<std::pair<int, int>, int> original;  // (job_id, client_id) -> parallel_factor

    for (const auto& e : jobs) {
        auto& ci = client_map[e.client_id];
        ci.workload_base = e.workload_full / e.parallel_factor;
        ci.total_demand += e.workload_full;
        ci.current_job_ids.push_back(e.job_id);

        if (!job_map.count(e.job_id)) {
            job_map[e.job_id] = {e.workload_max, e.workload_max};
        }

        original[{e.job_id, e.client_id}] = e.parallel_factor;
    }

    // FFD: clients sorted by total demand descending
    std::vector<int> client_ids;
    client_ids.reserve(client_map.size());
    for (const auto& [id, _] : client_map) client_ids.push_back(id);
    std::sort(client_ids.begin(), client_ids.end(), [&](int a, int b) {
        return client_map[a].total_demand > client_map[b].total_demand;
    });

    std::map<std::pair<int, int>, int> new_assignment;  // (job_id, client_id) -> parallel_factor

    for (int cid : client_ids) {
        auto& ci = client_map[cid];
        int remaining = ci.total_demand;
        const int wb = ci.workload_base;

        std::set<int> current_set(ci.current_job_ids.begin(), ci.current_job_ids.end());

        // Deduplicate and sort current jobs: least remaining first (most loaded — concentrate load)
        std::vector<int> current_sorted(current_set.begin(), current_set.end());
        std::sort(current_sorted.begin(), current_sorted.end(), [&](int a, int b) {
            return job_map[a].remaining < job_map[b].remaining;
        });

        // Other jobs: same sort order (most loaded first)
        std::vector<int> other_sorted;
        for (const auto& [jid, _] : job_map) {
            if (!current_set.count(jid)) other_sorted.push_back(jid);
        }
        std::sort(other_sorted.begin(), other_sorted.end(), [&](int a, int b) {
            return job_map[a].remaining < job_map[b].remaining;
        });

        auto try_assign = [&](int job_id) {
            if (remaining <= 0) return;
            auto& ji = job_map[job_id];
            const int slots = std::min(ji.remaining / wb, remaining / wb);
            if (slots <= 0) return;
            new_assignment[{job_id, cid}] = slots;
            ji.remaining -= slots * wb;
            remaining -= slots * wb;
        };

        for (int jid : current_sorted) try_assign(jid);
        for (int jid : other_sorted) try_assign(jid);
    }

    std::vector<db_models::ClientJob> new_jobs;

    // Changed or new assignments
    for (const auto& [key, new_pf] : new_assignment) {
        const auto [jid, cid] = key;
        const int wb = client_map[cid].workload_base;
        const auto it = original.find(key);
        if (it == original.end() || it->second != new_pf) {
            new_jobs.push_back({jid, cid, wb * new_pf, new_pf});
        }
    }

    // Assignments removed (client left a non-freed job): signal with parallel_factor=0
    for (const auto& [key, _] : original) {
        if (!new_assignment.count(key)) {
            new_jobs.push_back({key.first, key.second, 0, 0});
        }
    }

    // Freed jobs: jobs with no clients in new assignment
    std::set<int> used_job_ids;
    for (const auto& [key, _] : new_assignment) used_job_ids.insert(key.first);

    std::vector<int> freed_jobs;
    for (const auto& [jid, _] : job_map) {
        if (!used_job_ids.count(jid)) freed_jobs.push_back(jid);
    }

    return {new_jobs, freed_jobs};
}

}  // namespace schedulerHTTP::domain
