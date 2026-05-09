"""Periodic metrics collection from schedulerHTTP /jobs/stats."""

from datetime import datetime

from app.config import Config
from app.database import make_metrics_session
from app.models import InstantMetric, QuantileMetric, QuantileMetricClient, ScalarMetric
from app.scheduler_client import get_all_stats


def _upsert_quantile(session, model_class, pk_kwargs: dict, update_kwargs: dict) -> None:
    obj = session.get(model_class, list(pk_kwargs.values())[0] if len(pk_kwargs) == 1
                      else tuple(pk_kwargs.values()))
    if obj is None:
        obj = model_class(**pk_kwargs, **update_kwargs)
        session.add(obj)
    else:
        for k, v in update_kwargs.items():
            setattr(obj, k, v)


def _percentiles_to_dict(p) -> dict:
    if p is None:
        return {k: None for k in ("p50", "p75", "p90", "p95", "p99")}
    return {
        "p50": p.get("p50"),
        "p75": p.get("p75"),
        "p90": p.get("p90"),
        "p95": p.get("p95"),
        "p99": p.get("p99"),
    }


def collect_metrics(config: Config) -> None:
    data = get_all_stats(config)
    if not data:
        return

    now = datetime.utcnow()
    session = make_metrics_session()
    try:
        for job_id_str, all_stats in data.items():
            job_id = int(job_id_str)
            stats = all_stats.get("stats", {})
            meta = all_stats.get("meta_stats", {})

            # --- Instant metrics (append to time series) ---
            session.add(InstantMetric(
                job_id=job_id,
                collected_at=now,
                gpu_utilization=meta.get("gpu_utilization"),
                sm_gpu_utilization=meta.get("sm_gpu_utilization"),
                gpu_memory_usage=meta.get("gpu_memory_usage"),
                queue_size_current=stats.get("queue_size_current"),
            ))

            # --- Scalar metrics (overwrite) ---
            sm = session.get(ScalarMetric, job_id)
            if sm is None:
                sm = ScalarMetric(job_id=job_id)
                session.add(sm)
            sm.collected_at = now
            sm.total_requests = stats.get("total_requests")

            # --- Quantile metrics global (overwrite) ---
            qw = _percentiles_to_dict(stats.get("global", {}).get("queue_wait_ms"))
            qi = _percentiles_to_dict(stats.get("global", {}).get("inference_ms"))
            qm = session.get(QuantileMetric, job_id)
            if qm is None:
                qm = QuantileMetric(job_id=job_id)
                session.add(qm)
            qm.collected_at = now
            qm.queue_wait_p50 = qw["p50"]
            qm.queue_wait_p75 = qw["p75"]
            qm.queue_wait_p90 = qw["p90"]
            qm.queue_wait_p95 = qw["p95"]
            qm.queue_wait_p99 = qw["p99"]
            qm.inference_p50 = qi["p50"]
            qm.inference_p75 = qi["p75"]
            qm.inference_p90 = qi["p90"]
            qm.inference_p95 = qi["p95"]
            qm.inference_p99 = qi["p99"]

            # --- Quantile metrics per client (overwrite) ---
            for client_name, client_stats in stats.get("clients", {}).items():
                cqw = _percentiles_to_dict(client_stats.get("queue_wait_ms"))
                cqi = _percentiles_to_dict(client_stats.get("inference_ms"))
                cqm = session.get(QuantileMetricClient, (job_id, client_name))
                if cqm is None:
                    cqm = QuantileMetricClient(job_id=job_id, client_name=client_name)
                    session.add(cqm)
                cqm.collected_at = now
                cqm.requests = client_stats.get("requests")
                cqm.queue_wait_p50 = cqw["p50"]
                cqm.queue_wait_p75 = cqw["p75"]
                cqm.queue_wait_p90 = cqw["p90"]
                cqm.queue_wait_p95 = cqw["p95"]
                cqm.queue_wait_p99 = cqw["p99"]
                cqm.inference_p50 = cqi["p50"]
                cqm.inference_p75 = cqi["p75"]
                cqm.inference_p90 = cqi["p90"]
                cqm.inference_p95 = cqi["p95"]
                cqm.inference_p99 = cqi["p99"]

        session.commit()
    except Exception as exc:
        session.rollback()
        print(f"[collector] DB error: {exc}")
    finally:
        session.close()
