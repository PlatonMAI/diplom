import json
from datetime import datetime, timedelta
from fastapi import APIRouter, Depends, Request
from fastapi.responses import HTMLResponse
from fastapi.templating import Jinja2Templates
from sqlalchemy.orm import Session
from sqlalchemy import text

from app.database import get_scheduler_db, get_metrics_db
from app.models import QuantileMetric, QuantileMetricClient, ScalarMetric

router = APIRouter()
templates = Jinja2Templates(directory="app/templates")


@router.get("/jobs/{job_id}", response_class=HTMLResponse)
def job_page(
    job_id: int,
    request: Request,
    sdb: Session = Depends(get_scheduler_db),
    mdb: Session = Depends(get_metrics_db),
):
    job = sdb.execute(
        text("""
            SELECT id, pool, host, model, workload_max, launched_at, aborted_at
            FROM jobs WHERE id = :id
        """),
        {"id": job_id},
    ).fetchone()
    if job is None:
        return HTMLResponse("Джоб не найден", status_code=404)

    # Fetch job config via scheduler client (uses mock in debug)
    from app.scheduler_client import get_job_config
    import app.state as state
    job_config = get_job_config(state.config, job_id)
    job_config_json = json.dumps(job_config, indent=2, ensure_ascii=False) if job_config else None

    scalar = mdb.get(ScalarMetric, job_id)
    quantile = mdb.get(QuantileMetric, job_id)
    client_quantiles = mdb.query(QuantileMetricClient).filter(
        QuantileMetricClient.job_id == job_id
    ).all()

    to_ts = datetime.utcnow()
    from_ts = to_ts - timedelta(hours=24)

    return templates.TemplateResponse("job.html", {
        "request": request,
        "job": job,
        "job_config_json": job_config_json,
        "scalar": scalar,
        "quantile": quantile,
        "client_quantiles": client_quantiles,
        "default_from": from_ts.strftime("%Y-%m-%dT%H:%M"),
        "default_to": to_ts.strftime("%Y-%m-%dT%H:%M"),
    })
