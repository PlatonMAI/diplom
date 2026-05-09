"""HTTP service: /ping, /abort, /stats, /config."""

from __future__ import annotations

import asyncio
import json
import logging
import os
from typing import TYPE_CHECKING

from aiohttp import web

if TYPE_CHECKING:
    from config import ServerConfig
    from scheduler import PriorityQueue
    from stats import StatsCollector

log = logging.getLogger(__name__)


def create_app(stats: "StatsCollector", config: "ServerConfig", queue: "PriorityQueue") -> web.Application:
    app = web.Application()

    async def ping(request: web.Request) -> web.Response:
        return web.Response(status=200, text="pong")

    async def abort(request: web.Request) -> web.Response:
        log.warning("Abort requested via HTTP — shutting down immediately")
        # Schedule hard exit after the response is delivered.
        asyncio.get_event_loop().call_later(0.05, lambda: os._exit(0))
        return web.Response(status=200, text="Aborting")

    async def stats_handler(request: web.Request) -> web.Response:
        data = stats.get_stats()
        data["queue_size_current"] = queue.size
        return web.Response(
            status=200,
            content_type="application/json",
            text=json.dumps(data, indent=2),
        )

    async def config_handler(request: web.Request) -> web.Response:
        return web.Response(
            status=200,
            content_type="application/json",
            text=config.model_dump_json(indent=2),
        )

    app.router.add_get("/ping", ping)
    app.router.add_post("/abort", abort)
    app.router.add_get("/stats", stats_handler)
    app.router.add_get("/config", config_handler)
    return app


async def run_http(stats: "StatsCollector", config: "ServerConfig", queue: "PriorityQueue", host: str, port: int) -> web.AppRunner:
    app = create_app(stats, config, queue)
    runner = web.AppRunner(app)
    await runner.setup()
    site = web.TCPSite(runner, host, port)
    await site.start()
    log.info("HTTP server listening on http://%s:%d", host, port)
    return runner
