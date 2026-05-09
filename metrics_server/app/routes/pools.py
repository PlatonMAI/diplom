from datetime import datetime, timedelta
from fastapi import APIRouter, Depends, Request
from fastapi.responses import HTMLResponse
from fastapi.templating import Jinja2Templates
from sqlalchemy.orm import Session
from sqlalchemy import text

from app.database import get_scheduler_db, get_metrics_db
from app.models import QuantileMetric, ScalarMetric

router = APIRouter()
templates = Jinja2Templates(directory="app/templates")


def _get_jobs_in_pool(sdb, pool: str, from_ts: datetime, to_ts: datetime):
    return sdb.execute(
        text("""
            SELECT id, host, model, workload_max, launched_at, aborted_at
            FROM jobs
            WHERE pool = :pool
              AND launched_at <= :to_ts
              AND (aborted_at IS NULL OR aborted_at >= :from_ts)
            ORDER BY launched_at DESC
        """),
        {"pool": pool, "from_ts": from_ts, "to_ts": to_ts},
    ).fetchall()


@router.get("/pools/{pool}", response_class=HTMLResponse)
def pool_page(
    request: Request,
    pool: str,
    sdb: Session = Depends(get_scheduler_db),
    mdb: Session = Depends(get_metrics_db),
):
    # Default range: last 24 hours (will be overridden by JS controls)
    to_ts = datetime.utcnow()
    from_ts = to_ts - timedelta(hours=24)

    jobs = _get_jobs_in_pool(sdb, pool, from_ts, to_ts)

    # Quantile and scalar metrics for each job (latest stored values)
    job_ids = [j.id for j in jobs]
    quantiles = {q.job_id: q for q in mdb.query(QuantileMetric).filter(
        QuantileMetric.job_id.in_(job_ids)
    ).all()} if job_ids else {}
    scalars = {s.job_id: s for s in mdb.query(ScalarMetric).filter(
        ScalarMetric.job_id.in_(job_ids)
    ).all()} if job_ids else {}

    # Pool-level averages for quantile metrics
    pool_quantile = _avg_quantiles(list(quantiles.values()))
    pool_scalar_total = sum(
        s.total_requests for s in scalars.values() if s.total_requests is not None
    )

    return templates.TemplateResponse("pool.html", {
        "request": request,
        "pool": pool,
        "jobs": jobs,
        "quantiles": quantiles,
        "scalars": scalars,
        "pool_quantile": pool_quantile,
        "pool_scalar_total": pool_scalar_total,
        "default_from": from_ts.strftime("%Y-%m-%dT%H:%M"),
        "default_to": to_ts.strftime("%Y-%m-%dT%H:%M"),
    })


def _avg(values):
    vals = [v for v in values if v is not None]
    return round(sum(vals) / len(vals), 2) if vals else None


def _avg_quantiles(qs: list) -> dict:
    fields = [
        "queue_wait_p50", "queue_wait_p75", "queue_wait_p90", "queue_wait_p95", "queue_wait_p99",
        "inference_p50", "inference_p75", "inference_p90", "inference_p95", "inference_p99",
    ]
    return {f: _avg([getattr(q, f) for q in qs]) for f in fields}
