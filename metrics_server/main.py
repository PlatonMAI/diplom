import argparse
from contextlib import asynccontextmanager

import uvicorn
from fastapi import FastAPI
from fastapi.templating import Jinja2Templates
from apscheduler.schedulers.background import BackgroundScheduler

from app.config import load_config
from app.database import init_databases
import app.state as state


def create_app(config_path: str = "config.yaml") -> FastAPI:
    config = load_config(config_path)
    state.config = config

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        init_databases(config)

        scheduler = None
        if not config.debug:
            from app.collector import collect_metrics
            scheduler = BackgroundScheduler(daemon=True)
            scheduler.add_job(
                lambda: collect_metrics(config),
                "interval",
                seconds=config.collection.interval_seconds,
                id="metrics_collector",
            )
            scheduler.start()
            print(f"[main] metrics collection every {config.collection.interval_seconds}s")
        else:
            print("[main] DEBUG mode — metrics collection disabled")

        yield

        if scheduler is not None:
            scheduler.shutdown(wait=False)

    app = FastAPI(title="Metrics Server", lifespan=lifespan)

    from app.routes.index import router as index_router
    from app.routes.clients import router as clients_router
    from app.routes.jobs import router as jobs_router
    from app.routes.pools import router as pools_router
    from app.routes.api import router as api_router

    app.include_router(index_router)
    app.include_router(clients_router)
    app.include_router(jobs_router)
    app.include_router(pools_router)
    app.include_router(api_router, prefix="/api")

    return app


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Metrics Server")
    parser.add_argument("--config", default="config.yaml", help="Path to config YAML")
    args = parser.parse_args()

    app = create_app(args.config)
    uvicorn.run(app, host=state.config.server.host, port=state.config.server.port)
