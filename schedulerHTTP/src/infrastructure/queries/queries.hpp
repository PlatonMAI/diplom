#pragma once

#include <userver/storages/postgres/query.hpp>

namespace schedulerHTTP::infrastructure::queries {

// clients

const userver::storages::postgres::Query kInsertClient{
    R"(
        INSERT INTO public.clients(name)
        VALUES($1)
        ON CONFLICT (name) DO NOTHING
        RETURNING id
    )",
    userver::storages::postgres::Query::Name{"insert_client"}
};

const userver::storages::postgres::Query kPingClient{
    R"(
        UPDATE public.clients
        SET pinged_at = NOW()
        WHERE
            id = $1
    )",
    userver::storages::postgres::Query::Name{"ping_client"}
};

// jobs

// read

const userver::storages::postgres::Query kGetFreeJobsForModel{
    R"(
        SELECT
            id,
            host,
            workload_free
        FROM (
            SELECT
                id,
                host,
                (workload_max - COALESCE(SUM(workload_full), 0)) AS workload_free
            FROM (
                SELECT
                    id,
                    host,
                    workload_max
                FROM public.jobs
                WHERE
                    model = $1
                    AND aborted_at IS NULL
                FOR UPDATE
            ) j
            LEFT JOIN public.clients_jobs cj
            ON j.id = cj.job_id
            GROUP BY id, host, workload_max
        ) j
        WHERE
            workload_free >= $2
        ORDER BY
            workload_free DESC
        LIMIT $3
    )",
    userver::storages::postgres::Query::Name{"get_free_jobs_for_model"}
};

const userver::storages::postgres::Query kGetDemandForClient{
    R"(
        SELECT
            job_id,
            host,
            workload_full,
            parallel_factor
        FROM (
            SELECT
                id,
                host
            FROM public.jobs
            WHERE
                model = $1
                AND aborted_at IS NULL
            FOR UPDATE
        ) j
        LEFT JOIN public.clients_jobs cj
        ON j.id = cj.job_id
        WHERE
            client_id = $2
        ORDER BY workload_full ASC
    )",
    userver::storages::postgres::Query::Name{"get_demand_for_client"}
};

const userver::storages::postgres::Query kGetAllClientsJobs{
    R"(
        SELECT
            job_id,
            client_id,
            workload_max,
            workload_full,
            parallel_factor
        FROM (
            SELECT
                job_id,
                client_id,
                workload_full,
                parallel_factor
            FROM public.clients_jobs
            FOR UPDATE
        ) cj
        RIGHT JOIN public.jobs j
        ON cj.job_id = j.id
    )",
    userver::storages::postgres::Query::Name{"get_all_clients_jobs"}
};

const userver::storages::postgres::Query kGetAllJobHosts{
    R"(
        SELECT
            id, host
        FROM public.jobs
        WHERE
            aborted_at IS NULL
    )",
    userver::storages::postgres::Query::Name{"get_all_job_hosts"}
};

const userver::storages::postgres::Query kGetJobHost{
    R"(
        SELECT
            host
        FROM public.jobs
        WHERE
            id = $1
            AND aborted_at IS NULL
    )",
    userver::storages::postgres::Query::Name{"get_job_host"}
};

// create

const userver::storages::postgres::Query kInsertJobs{
    R"(
        INSERT INTO public.jobs(pool, host, model, workload_max)
        SELECT *
        FROM unnest($1::text[], $2::text[], $3::text[], $4::int[])
        RETURNING id
    )",
    userver::storages::postgres::Query::Name{"insert_jobs"}
};

const userver::storages::postgres::Query kInsertClientsJobs{
    R"(
        INSERT INTO public.clients_jobs(job_id, client_id, workload_full, parallel_factor)
        SELECT *
        FROM unnest($1::int[], $2::int[], $3::int[], $4::int[])
        ON CONFLICT (job_id, client_id) DO UPDATE
        SET
            workload_full = clients_jobs.workload_full + EXCLUDED.workload_full,
            parallel_factor = clients_jobs.parallel_factor + EXCLUDED.parallel_factor
    )",
    userver::storages::postgres::Query::Name{"insert_clients_jobs"}
};

const userver::storages::postgres::Query kInsertClientsJobsWithConflict{
    R"(
        INSERT INTO public.clients_jobs(job_id, client_id, workload_full, parallel_factor)
        SELECT *
        FROM unnest($1::int[], $2::int[], $3::int[], $4::int[])
        ON CONFLICT (job_id, client_id) DO UPDATE
        SET
            workload_full = EXCLUDED.workload_full,
            parallel_factor = EXCLUDED.parallel_factor
    )",
    userver::storages::postgres::Query::Name{"insert_clients_jobs_with_conflict"}
};

// update

const userver::storages::postgres::Query kUpdateClientJobs{
    R"(
        UPDATE public.clients_jobs
        SET
            workload_full = updates.wf,
            parallel_factor = updates.pf
        FROM unnest($1::int[], $2::int[], $3::int[], $4::int[]) AS updates(job_id, client_id, wf, pf)
        WHERE
            clients_jobs.job_id = updates.job_id
            AND clients_jobs.client_id = updates.client_id
    )",
    userver::storages::postgres::Query::Name{"update_client_jobs"}
};

// delete

const userver::storages::postgres::Query kDeleteJobs{
    R"(
        UPDATE public.jobs
        SET
            aborted_at = NOW()
        WHERE id IN (
            SELECT unnest($1::int[])
        )
        RETURNING host
    )",
    userver::storages::postgres::Query::Name{"delete_jobs"}
};

const userver::storages::postgres::Query kDeleteClientJobs{
    R"(
        DELETE FROM public.clients_jobs
        WHERE (job_id, client_id) IN (
            SELECT unnest($1::int[]), unnest($2::int[])
        )
    )",
    userver::storages::postgres::Query::Name{"delete_client_jobs"}
};

const userver::storages::postgres::Query kDeleteAllClientJobs{
    R"(
        DELETE FROM public.clients_jobs
        WHERE client_id = $1
    )",
    userver::storages::postgres::Query::Name{"delete_all_client_jobs"}
};

}  // namespace schedulerHTTP::infrastructure::queries
