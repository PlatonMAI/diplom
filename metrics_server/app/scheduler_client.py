"""HTTP client for schedulerHTTP. In debug mode, /jobs/config is mocked."""

from typing import Optional
import httpx

from app.config import Config

_MOCK_JOB_CONFIG = {
    "model_path": "/models/debug-model",
    "replicas": 1,
    "batch_size": 8,
    "batch_time_window_ms": 50.0,
    "queue_size": 64,
    "scheduler_mode": "fcfs",
    "grpc_port": 50051,
    "http_port": 8081,
    "clients": {
        "alice": {"weight": 0.6},
        "bob": {"weight": 0.4},
    },
}


def get_all_stats(config: Config) -> Optional[dict]:
    """GET /jobs/stats — returns {job_id: JobAllStats} or None on error."""
    try:
        resp = httpx.get(f"{config.scheduler.url}/jobs/stats", timeout=10.0)
        resp.raise_for_status()
        return resp.json()
    except Exception as exc:
        print(f"[collector] failed to fetch /jobs/stats: {exc}")
        return None


def get_job_config(config: Config, job_id: int) -> Optional[dict]:
    """GET /jobs/config/{job_id} — mocked in debug mode."""
    if config.debug:
        return _MOCK_JOB_CONFIG

    try:
        resp = httpx.get(f"{config.scheduler.url}/jobs/config/{job_id}", timeout=10.0)
        resp.raise_for_status()
        return resp.json()
    except Exception as exc:
        print(f"[scheduler_client] failed to fetch /jobs/config/{job_id}: {exc}")
        return None
