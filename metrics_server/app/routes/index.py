from datetime import datetime, timedelta
from fastapi import APIRouter, Depends, Request
from fastapi.responses import HTMLResponse
from fastapi.templating import Jinja2Templates
from sqlalchemy.orm import Session
from sqlalchemy import text

from app.database import get_scheduler_db, get_metrics_db
from app.models import QuantileMetric, ScalarMetric
from app.routes.pools import _avg_quantiles, _avg

router = APIRouter()
templates = Jinja2Templates(directory="app/templates")


@router.get("/", response_class=HTMLResponse)
def index_page(
    request: Request,
    sdb: Session = Depends(get_scheduler_db),
    mdb: Session = Depends(get_metrics_db),
):
    to_ts = datetime.utcnow()
    from_ts = to_ts - timedelta(hours=24)

    pools = [r.pool for r in sdb.execute(text("SELECT DISTINCT pool FROM jobs ORDER BY pool")).fetchall()]
    clients = sdb.execute(text("SELECT id, name FROM clients ORDER BY name")).fetchall()

    # Per-pool metrics
    pool_data = []
    for pool in pools:
        jobs = sdb.execute(
            text("""
                SELECT id FROM jobs
                WHERE pool = :pool
                  AND launched_at <= :to_ts
                  AND (aborted_at IS NULL OR aborted_at >= :from_ts)
            """),
            {"pool": pool, "from_ts": from_ts, "to_ts": to_ts},
        ).fetchall()

        job_ids = [j.id for j in jobs]
        qs = mdb.query(QuantileMetric).filter(QuantileMetric.job_id.in_(job_ids)).all() if job_ids else []
        ss = mdb.query(ScalarMetric).filter(ScalarMetric.job_id.in_(job_ids)).all() if job_ids else []

        pool_data.append({
            "pool": pool,
            "job_count": len(job_ids),
            "quantile": _avg_quantiles(qs),
            "total_requests": sum(s.total_requests for s in ss if s.total_requests is not None),
        })

    # Global averages
    all_qs_vals = [p["quantile"] for p in pool_data]
    global_quantile = {
        k: _avg([p[k] for p in all_qs_vals])
        for k in (all_qs_vals[0] if all_qs_vals else {})
    }
    global_total = sum(p["total_requests"] for p in pool_data)

    return templates.TemplateResponse("index.html", {
        "request": request,
        "pools": pool_data,
        "clients": clients,
        "global_quantile": global_quantile,
        "global_total": global_total,
        "default_from": from_ts.strftime("%Y-%m-%dT%H:%M"),
        "default_to": to_ts.strftime("%Y-%m-%dT%H:%M"),
    })
