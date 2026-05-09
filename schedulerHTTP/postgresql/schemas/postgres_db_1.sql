CREATE TABLE IF NOT EXISTS public.clients (
    id SERIAL PRIMARY KEY,
    name TEXT NOT NULL,
    pinged_at TIMESTAMP,
    UNIQUE (name)
);

CREATE TABLE IF NOT EXISTS public.jobs (
    id SERIAL PRIMARY KEY,
    pool TEXT NOT NULL,
    host TEXT NOT NULL,
    model TEXT NOT NULL,
    workload_max INTEGER NOT NULL,
    meta JSONB,
    pinged_at TIMESTAMP,
    launched_at TIMESTAMP NOT NULL DEFAULT NOW(),
    aborted_at TIMESTAMP,
    UNIQUE (host)
);

CREATE TABLE IF NOT EXISTS public.clients_jobs (
    job_id INTEGER REFERENCES public.jobs(id),
    client_id INTEGER REFERENCES public.clients(id),
    workload_full INTEGER NOT NULL,
    parallel_factor INTEGER NOT NULL,
    UNIQUE (client_id, job_id)
);