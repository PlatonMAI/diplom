from fastapi import APIRouter, Depends, Request
from fastapi.responses import HTMLResponse
from fastapi.templating import Jinja2Templates
from sqlalchemy.orm import Session
from sqlalchemy import text

from app.database import get_scheduler_db

router = APIRouter()
templates = Jinja2Templates(directory="app/templates")


@router.get("/clients/{client_id}", response_class=HTMLResponse)
def client_page(client_id: int, request: Request, sdb: Session = Depends(get_scheduler_db)):
    client = sdb.execute(
        text("SELECT id, name FROM clients WHERE id = :id"),
        {"id": client_id},
    ).fetchone()
    if client is None:
        return HTMLResponse("Клиент не найден", status_code=404)

    jobs = sdb.execute(
        text("""
            SELECT j.id, j.host, j.model, j.pool, j.launched_at, j.aborted_at,
                   cj.workload_full, cj.parallel_factor
            FROM clients_jobs cj
            JOIN jobs j ON j.id = cj.job_id
            WHERE cj.client_id = :client_id
            ORDER BY j.launched_at DESC
        """),
        {"client_id": client_id},
    ).fetchall()

    return templates.TemplateResponse("client.html", {
        "request": request,
        "client": client,
        "jobs": jobs,
    })
