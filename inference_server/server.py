#!/usr/bin/env python3
"""Inference server entry point."""

from __future__ import annotations

import asyncio
import logging
import signal
import sys

import grpc
from grpc import aio

import inference_pb2_grpc
from config import load_config
from engine import InferenceEngine
from grpc_service import InferenceServicer
from http_service import run_http
from scheduler import PriorityQueue, make_scheduler
from stats import StatsCollector

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s %(levelname)-8s %(name)s  %(message)s",
    datefmt="%Y-%m-%dT%H:%M:%S",
)
log = logging.getLogger(__name__)


async def _main() -> None:
    # ------------------------------------------------------------------ config
    config = load_config("static_config.yaml")
    log.info(
        "Config loaded: model=%s replicas=%d batch_size=%d scheduler=%s",
        config.model_path,
        config.replicas,
        config.batch_size,
        config.scheduler_mode,
    )

    # ---------------------------------------------------------- shared objects
    stats = StatsCollector()
    queue = PriorityQueue(config.queue_size)
    scheduler = make_scheduler(config.scheduler_mode)

    # ------------------------------------------------------- inference engine
    engine = InferenceEngine(config, queue, stats)
    try:
        engine.initialize()
    except Exception as exc:
        log.critical("Failed to initialize inference engine: %s", exc)
        sys.exit(1)

    await engine.start()

    # ------------------------------------------------------------ gRPC server
    grpc_server = aio.server(
        options=[
            ("grpc.max_send_message_length", 256 * 1024 * 1024),
            ("grpc.max_receive_message_length", 256 * 1024 * 1024),
        ]
    )
    servicer = InferenceServicer(config, queue, scheduler)
    inference_pb2_grpc.add_InferenceServiceServicer_to_server(servicer, grpc_server)
    grpc_server.add_insecure_port(f"[::]:{config.grpc_port}")
    await grpc_server.start()
    log.info("gRPC server listening on port %d", config.grpc_port)

    # ------------------------------------------------------------- HTTP server
    http_runner = await run_http(stats, config, queue, "0.0.0.0", config.http_port)

    # ---------------------------------------------------------- graceful stop
    stop_event = asyncio.Event()

    def _handle_signal(sig: signal.Signals) -> None:
        log.info("Received %s, shutting down…", sig.name)
        stop_event.set()

    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, _handle_signal, sig)

    log.info("Server is ready.")
    await stop_event.wait()

    await engine.stop()
    await grpc_server.stop(grace=5)
    await http_runner.cleanup()
    log.info("Shutdown complete.")


def main() -> None:
    asyncio.run(_main())


if __name__ == "__main__":
    main()
