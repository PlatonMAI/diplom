"""
Populate scheduler_db and metrics_db with mock data for testing.
Usage: python mock_data.py --config config.yaml
"""

import argparse
import math
import random
from datetime import datetime, timedelta

from sqlalchemy import create_engine, text

from app.config import load_config
from app.database import init_databases, make_metrics_session
from app.models import InstantMetric, QuantileMetric, QuantileMetricClient, ScalarMetric, MetricsBase

random.seed(42)


# ─── Mock scenario ─────────────────────────────────────────────────────────────
#
# Pools:
#   gpu-cluster-a:  job1 (gpu1.local, llama-7b,   alive,   7 days ago)
#                   job2 (gpu2.local, llama-7b,    alive,   3 days ago)
#   gpu-cluster-b:  job3 (gpu3.local, mistral-7b, stopped, 5d ago → 1d ago)
#
# Clients:
#   alice → job1 (wf=60, pf=1), job2 (wf=30, pf=1), job3 (wf=50, pf=1)
#   bob   → job1 (wf=40, pf=2), job2 (wf=70, pf=2)


def _noisy(base: float, amplitude: float, t: float, period: float = 1.0) -> float:
    return base + amplitude * math.sin(2 * math.pi * t / period) + random.gauss(0, amplitude * 0.3)


def _clamp(v: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, v))


def seed_scheduler_db(engine) -> dict:
    """Insert mock clients/jobs/clients_jobs. Returns {name: id} for jobs and clients."""
    now = datetime.utcnow()
    with engine.connect() as conn:
        conn.execute(text("DELETE FROM public.clients_jobs"))
        conn.execute(text("DELETE FROM public.jobs"))
        conn.execute(text("DELETE FROM public.clients"))

        # clients
        alice_id = conn.execute(
            text("INSERT INTO public.clients (name) VALUES ('alice') RETURNING id")
        ).scalar()
        bob_id = conn.execute(
            text("INSERT INTO public.clients (name) VALUES ('bob') RETURNING id")
        ).scalar()

        # jobs
        job1_id = conn.execute(text("""
            INSERT INTO public.jobs (pool, host, model, workload_max, launched_at)
            VALUES ('gpu-cluster-a', 'gpu1.local', 'llama-7b', 100, :t)
            RETURNING id
        """), {"t": now - timedelta(days=7)}).scalar()

        job2_id = conn.execute(text("""
            INSERT INTO public.jobs (pool, host, model, workload_max, launched_at)
            VALUES ('gpu-cluster-a', 'gpu2.local', 'llama-7b', 100, :t)
            RETURNING id
        """), {"t": now - timedelta(days=3)}).scalar()

        job3_id = conn.execute(text("""
            INSERT INTO public.jobs (pool, host, model, workload_max, launched_at, aborted_at)
            VALUES ('gpu-cluster-b', 'gpu3.local', 'mistral-7b', 50, :t_start, :t_end)
            RETURNING id
        """), {"t_start": now - timedelta(days=5), "t_end": now - timedelta(days=1)}).scalar()

        # clients_jobs
        rows = [
            (job1_id, alice_id, 60, 1),
            (job2_id, alice_id, 30, 1),
            (job3_id, alice_id, 50, 1),
            (job1_id, bob_id, 40, 2),
            (job2_id, bob_id, 70, 2),
        ]
        for job_id, client_id, wf, pf in rows:
            conn.execute(text("""
                INSERT INTO public.clients_jobs (job_id, client_id, workload_full, parallel_factor)
                VALUES (:j, :c, :wf, :pf)
            """), {"j": job_id, "c": client_id, "wf": wf, "pf": pf})

        conn.commit()

    print(f"[mock] scheduler_db seeded: clients alice={alice_id} bob={bob_id},"
          f" jobs {job1_id}/{job2_id}/{job3_id}")

    return {
        "alice_id": alice_id,
        "bob_id": bob_id,
        "job1_id": job1_id,
        "job2_id": job2_id,
        "job3_id": job3_id,
    }


def _gen_instant_metrics(session, job_id: int, start: datetime, end: datetime,
                          gpu_base: float, gpu_amp: float,
                          mem_base: float, interval_minutes: int = 1):
    """Generate instant metrics time series for a job."""
    ts = start
    step = timedelta(minutes=interval_minutes)
    total_minutes = int((end - start).total_seconds() / 60)
    period = 60  # sinusoidal period in steps

    batch = []
    t = 0
    while ts <= end:
        gpu_util = _clamp(_noisy(gpu_base, gpu_amp, t, period), 10, 99)
        sm_util  = _clamp(_noisy(gpu_base * 0.92, gpu_amp * 0.9, t + 5, period), 8, 98)
        mem_use  = _clamp(_noisy(mem_base, 5, t * 0.7, period * 1.5), 20, 95)
        q_size   = max(0, int(_noisy(3, 5, t * 1.3, period * 0.5)))

        batch.append(InstantMetric(
            job_id=job_id,
            collected_at=ts,
            gpu_utilization=round(gpu_util, 2),
            sm_gpu_utilization=round(sm_util, 2),
            gpu_memory_usage=round(mem_use, 2),
            queue_size_current=q_size,
        ))
        if len(batch) >= 500:
            session.add_all(batch)
            session.flush()
            batch = []
        ts += step
        t += 1

    if batch:
        session.add_all(batch)
    print(f"[mock] instant metrics for job {job_id}: ~{total_minutes // interval_minutes} rows")


def _gen_quantile_metric(session, job_id: int,
                          qw50, qw75, qw90, qw95, qw99,
                          inf50, inf75, inf90, inf95, inf99):
    q = QuantileMetric(
        job_id=job_id,
        collected_at=datetime.utcnow(),
        queue_wait_p50=qw50, queue_wait_p75=qw75,
        queue_wait_p90=qw90, queue_wait_p95=qw95, queue_wait_p99=qw99,
        inference_p50=inf50, inference_p75=inf75,
        inference_p90=inf90, inference_p95=inf95, inference_p99=inf99,
    )
    session.merge(q)


def _gen_quantile_client(session, job_id: int, client_name: str, requests: int,
                          qw50, qw75, qw90, qw95, qw99,
                          inf50, inf75, inf90, inf95, inf99):
    cq = QuantileMetricClient(
        job_id=job_id, client_name=client_name,
        collected_at=datetime.utcnow(),
        requests=requests,
        queue_wait_p50=qw50, queue_wait_p75=qw75,
        queue_wait_p90=qw90, queue_wait_p95=qw95, queue_wait_p99=qw99,
        inference_p50=inf50, inference_p75=inf75,
        inference_p90=inf90, inference_p95=inf95, inference_p99=inf99,
    )
    session.merge(cq)


def seed_metrics_db(ids: dict):
    now = datetime.utcnow()
    session = make_metrics_session()
    try:
        # Clear existing mock data
        session.query(InstantMetric).delete()
        session.query(QuantileMetric).delete()
        session.query(QuantileMetricClient).delete()
        session.query(ScalarMetric).delete()
        session.flush()

        j1, j2, j3 = ids["job1_id"], ids["job2_id"], ids["job3_id"]

        # ── Instant metrics ────────────────────────────────────────────────
        _gen_instant_metrics(session, j1,
                              start=now - timedelta(days=7), end=now,
                              gpu_base=78, gpu_amp=12, mem_base=72)
        _gen_instant_metrics(session, j2,
                              start=now - timedelta(days=3), end=now,
                              gpu_base=65, gpu_amp=18, mem_base=68)
        _gen_instant_metrics(session, j3,
                              start=now - timedelta(days=5),
                              end=now - timedelta(days=1),
                              gpu_base=55, gpu_amp=20, mem_base=60)

        # ── Quantile metrics global ────────────────────────────────────────
        _gen_quantile_metric(session, j1,  12, 18, 28, 42, 85,   38, 52, 71, 90, 140)
        _gen_quantile_metric(session, j2,  15, 22, 35, 55, 110,  42, 60, 85, 105, 175)
        _gen_quantile_metric(session, j3,  20, 30, 48, 70, 130,  55, 75, 100, 130, 200)

        # ── Quantile metrics per client ────────────────────────────────────
        # job1: alice, bob
        _gen_quantile_client(session, j1, "alice", 12400,  10, 15, 24, 38, 72,  35, 48, 65, 82, 125)
        _gen_quantile_client(session, j1, "bob",    8800,  14, 21, 32, 47, 98,  41, 56, 77, 96, 155)
        # job2: alice, bob
        _gen_quantile_client(session, j2, "alice",  7200,  13, 19, 30, 50, 100, 39, 55, 79, 98, 162)
        _gen_quantile_client(session, j2, "bob",   11600,  16, 25, 40, 60, 120, 44, 63, 90, 112, 188)
        # job3: alice only
        _gen_quantile_client(session, j3, "alice",  5100,  18, 27, 44, 65, 120, 51, 70, 95, 122, 185)

        # ── Scalar metrics ────────────────────────────────────────────────
        session.merge(ScalarMetric(job_id=j1, collected_at=now, total_requests=21200))
        session.merge(ScalarMetric(job_id=j2, collected_at=now, total_requests=18800))
        session.merge(ScalarMetric(job_id=j3, collected_at=now, total_requests=5100))

        session.commit()
        print("[mock] metrics_db seeded successfully")
    except Exception as e:
        session.rollback()
        raise e
    finally:
        session.close()


def main():
    parser = argparse.ArgumentParser(description="Seed mock data")
    parser.add_argument("--config", default="config.yaml")
    args = parser.parse_args()

    config = load_config(args.config)
    init_databases(config)

    scheduler_engine = create_engine(config.scheduler_db.url)
    ids = seed_scheduler_db(scheduler_engine)
    seed_metrics_db(ids)
    print("[mock] done")


if __name__ == "__main__":
    main()
