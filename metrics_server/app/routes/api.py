"""JSON API for time-series chart data."""

from datetime import datetime, timedelta
from typing import Optional
from fastapi import APIRouter, Depends, HTTPException, Query
from sqlalchemy.orm import Session
from sqlalchemy import text

from app.database import get_metrics_db, get_scheduler_db

router = APIRouter()

VALID_METRICS = {"gpu_utilization", "sm_gpu_utilization", "gpu_memory_usage", "queue_size_current"}
VALID_INTERVALS = {"second", "minute", "hour", "day"}
VALID_FUNCS = {"avg", "min", "max", "median"}

# PostgreSQL aggregate expression per function
_AGG_EXPR = {
    "avg": "AVG({col})",
    "min": "MIN({col})",
    "max": "MAX({col})",
    "median": "PERCENTILE_CONT(0.5) WITHIN GROUP (ORDER BY {col})",
}


def _validate_params(metric: str, interval: str, func: str) -> None:
    if metric not in VALID_METRICS:
        raise HTTPException(400, f"Invalid metric '{metric}'")
    if interval not in VALID_INTERVALS:
        raise HTTPException(400, f"Invalid interval '{interval}'")
    if func not in VALID_FUNCS:
        raise HTTPException(400, f"Invalid func '{func}'")


def _default_range():
    to_ts = datetime.utcnow()
    from_ts = to_ts - timedelta(hours=24)
    return from_ts, to_ts


def _parse_ts(value: Optional[str], default: datetime) -> datetime:
    if not value:
        return default
    try:
        return datetime.fromisoformat(value)
    except ValueError:
        return default


def _query_series(
    db: Session,
    job_ids: list[int],
    metric: str,
    interval: str,
    func: str,
    from_ts: datetime,
    to_ts: datetime,
) -> list[dict]:
    """Return [{x: epoch_ms, y: value}] for the given job_ids (aggregated together)."""
    if not job_ids:
        return []
    agg = _AGG_EXPR[func].format(col=metric)
    ids_str = ",".join(str(i) for i in job_ids)
    sql = text(f"""
        SELECT
            EXTRACT(EPOCH FROM date_trunc(:interval, collected_at)) * 1000 AS x,
            {agg} AS y
        FROM instant_metrics
        WHERE job_id IN ({ids_str})
          AND collected_at >= :from_ts
          AND collected_at <= :to_ts
        GROUP BY date_trunc(:interval, collected_at)
        ORDER BY date_trunc(:interval, collected_at)
    """)
    rows = db.execute(sql, {"interval": interval, "from_ts": from_ts, "to_ts": to_ts}).fetchall()
    return [{"x": int(r.x), "y": round(r.y, 4) if r.y is not None else None} for r in rows]


def _query_per_job_series(
    db: Session,
    job_ids: list[int],
    metric: str,
    interval: str,
    func: str,
    from_ts: datetime,
    to_ts: datetime,
) -> dict[int, list[dict]]:
    """Return {job_id: [{x, y}]} for each job separately."""
    if not job_ids:
        return {}
    agg = _AGG_EXPR[func].format(col=metric)
    ids_str = ",".join(str(i) for i in job_ids)
    sql = text(f"""
        SELECT
            job_id,
            EXTRACT(EPOCH FROM date_trunc(:interval, collected_at)) * 1000 AS x,
            {agg} AS y
        FROM instant_metrics
        WHERE job_id IN ({ids_str})
          AND collected_at >= :from_ts
          AND collected_at <= :to_ts
        GROUP BY job_id, date_trunc(:interval, collected_at)
        ORDER BY job_id, date_trunc(:interval, collected_at)
    """)
    rows = db.execute(sql, {"interval": interval, "from_ts": from_ts, "to_ts": to_ts}).fetchall()
    result: dict[int, list] = {jid: [] for jid in job_ids}
    for r in rows:
        result[r.job_id].append({"x": int(r.x), "y": round(r.y, 4) if r.y is not None else None})
    return result


def _pool_average_series(per_job: dict[int, list[dict]]) -> list[dict]:
    """Compute average across all jobs at each time bucket."""
    from collections import defaultdict
    buckets: dict[int, list[float]] = defaultdict(list)
    for series in per_job.values():
        for pt in series:
            if pt["y"] is not None:
                buckets[pt["x"]].append(pt["y"])
    return [
        {"x": x, "y": round(sum(vals) / len(vals), 4)}
        for x, vals in sorted(buckets.items())
    ]


def _get_jobs_in_pool(sdb: Session, pool: str, from_ts: datetime, to_ts: datetime) -> list:
    sql = text("""
        SELECT id, host FROM jobs
        WHERE pool = :pool
          AND launched_at <= :to_ts
          AND (aborted_at IS NULL OR aborted_at >= :from_ts)
        ORDER BY launched_at
    """)
    return sdb.execute(sql, {"pool": pool, "from_ts": from_ts, "to_ts": to_ts}).fetchall()


# ─── Single job ────────────────────────────────────────────────────────────────

@router.get("/jobs/{job_id}/instant")
def job_instant(
    job_id: int,
    metric: str = Query(...),
    from_ts: Optional[str] = Query(None),
    to_ts: Optional[str] = Query(None),
    interval: str = Query("minute"),
    func: str = Query("avg"),
    mdb: Session = Depends(get_metrics_db),
):
    _validate_params(metric, interval, func)
    default_to, default_from = datetime.utcnow(), datetime.utcnow() - timedelta(hours=24)
    f = _parse_ts(from_ts, default_from)
    t = _parse_ts(to_ts, default_to)
    data = _query_series(mdb, [job_id], metric, interval, func, f, t)
    return {"series": [{"label": f"job {job_id}", "data": data}]}


# ─── Pool ──────────────────────────────────────────────────────────────────────

@router.get("/pools/{pool}/instant")
def pool_instant(
    pool: str,
    metric: str = Query(...),
    from_ts: Optional[str] = Query(None),
    to_ts: Optional[str] = Query(None),
    interval: str = Query("minute"),
    func: str = Query("avg"),
    mdb: Session = Depends(get_metrics_db),
    sdb: Session = Depends(get_scheduler_db),
):
    _validate_params(metric, interval, func)
    default_to = datetime.utcnow()
    default_from = default_to - timedelta(hours=24)
    f = _parse_ts(from_ts, default_from)
    t = _parse_ts(to_ts, default_to)

    jobs = _get_jobs_in_pool(sdb, pool, f, t)
    if not jobs:
        return {"series": []}

    job_ids = [j.id for j in jobs]
    job_hosts = {j.id: j.host for j in jobs}

    per_job = _query_per_job_series(mdb, job_ids, metric, interval, func, f, t)
    avg_series = _pool_average_series(per_job)

    series = [{"label": f"Пул (среднее)", "data": avg_series, "avg": True}]
    for jid in job_ids:
        series.append({"label": job_hosts[jid], "job_id": jid, "data": per_job[jid]})

    return {"series": series}


# ─── Global (main page) ────────────────────────────────────────────────────────

@router.get("/global/instant")
def global_instant(
    metric: str = Query(...),
    from_ts: Optional[str] = Query(None),
    to_ts: Optional[str] = Query(None),
    interval: str = Query("minute"),
    func: str = Query("avg"),
    mdb: Session = Depends(get_metrics_db),
    sdb: Session = Depends(get_scheduler_db),
):
    _validate_params(metric, interval, func)
    default_to = datetime.utcnow()
    default_from = default_to - timedelta(hours=24)
    f = _parse_ts(from_ts, default_from)
    t = _parse_ts(to_ts, default_to)

    pools_rows = sdb.execute(text("SELECT DISTINCT pool FROM jobs ORDER BY pool")).fetchall()
    if not pools_rows:
        return {"series": []}

    pool_job_ids: dict[str, list[int]] = {}
    for row in pools_rows:
        p = row.pool
        jobs = _get_jobs_in_pool(sdb, p, f, t)
        if jobs:
            pool_job_ids[p] = [j.id for j in jobs]

    # Per-pool series: aggregate all jobs in each pool to one series
    per_pool: dict[str, list[dict]] = {}
    for p, job_ids in pool_job_ids.items():
        per_pool[p] = _query_series(mdb, job_ids, metric, interval, func, f, t)

    global_avg = _pool_average_series({p: s for p, s in per_pool.items()})

    series = [{"label": "Глобальное (среднее)", "data": global_avg, "avg": True}]
    for p, s in per_pool.items():
        series.append({"label": p, "pool": p, "data": s})

    return {"series": series}
