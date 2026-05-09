"""Statistics collector: per-client and global queue-wait / inference latency."""

from __future__ import annotations

import time
from collections import defaultdict, deque
from typing import Dict, List

import numpy as np

PERCENTILES = [50, 75, 90, 95, 99]
MAX_SAMPLES = 10_000


class _Record:
    __slots__ = ("client_name", "queue_wait_ms", "inference_ms")

    def __init__(self, client_name: str, queue_wait_ms: float, inference_ms: float) -> None:
        self.client_name = client_name
        self.queue_wait_ms = queue_wait_ms
        self.inference_ms = inference_ms


class StatsCollector:
    """Thread/coroutine-safe (single-event-loop) statistics store."""

    def __init__(self, max_samples: int = MAX_SAMPLES) -> None:
        self._records: deque[_Record] = deque(maxlen=max_samples)
        self._started_at: float = time.time()

    # Called from the asyncio event loop after inference completes.
    def record(self, client_name: str, queue_wait_ms: float, inference_ms: float) -> None:
        self._records.append(_Record(client_name, queue_wait_ms, inference_ms))

    def get_stats(self) -> dict:
        records = list(self._records)
        total = len(records)

        uptime_s = time.time() - self._started_at

        if total == 0:
            return {
                "uptime_seconds": uptime_s,
                "total_requests": 0,
                "global": {},
                "clients": {},
            }

        all_wait = [r.queue_wait_ms for r in records]
        all_inf = [r.inference_ms for r in records]

        client_wait: Dict[str, List[float]] = defaultdict(list)
        client_inf: Dict[str, List[float]] = defaultdict(list)
        for r in records:
            client_wait[r.client_name].append(r.queue_wait_ms)
            client_inf[r.client_name].append(r.inference_ms)

        return {
            "uptime_seconds": uptime_s,
            "total_requests": total,
            "global": {
                "queue_wait_ms": _percentiles(all_wait),
                "inference_ms": _percentiles(all_inf),
            },
            "clients": {
                name: {
                    "requests": len(client_wait[name]),
                    "queue_wait_ms": _percentiles(client_wait[name]),
                    "inference_ms": _percentiles(client_inf[name]),
                }
                for name in client_wait
            },
        }


def _percentiles(values: List[float]) -> Dict[str, float | None]:
    if not values:
        return {f"p{p}": None for p in PERCENTILES}
    arr = np.asarray(values, dtype=np.float64)
    return {f"p{p}": float(np.percentile(arr, p)) for p in PERCENTILES}
