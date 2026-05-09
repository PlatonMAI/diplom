"""Priority queue and scheduling algorithms.

Two scheduler modes:
  fifo              -- requests served in arrival order; weights ignored.
  weighted_priority -- stride scheduling (weighted fair queuing):
                       a client with weight W receives W times more scheduling
                       slots than a client with weight 1.
"""

from __future__ import annotations

import asyncio
import heapq
import threading
from typing import Dict, Optional

import numpy as np


class QueueItem:
    """One pending inference request."""

    __slots__ = ("priority_key", "inputs", "client_name", "future", "enqueue_time")

    def __init__(
        self,
        priority_key: tuple,
        inputs: Dict[str, np.ndarray],
        client_name: str,
        future: asyncio.Future,
        enqueue_time: float,
    ) -> None:
        self.priority_key = priority_key
        self.inputs = inputs
        self.client_name = client_name
        self.future = future
        self.enqueue_time = enqueue_time

    # Heap ordering by priority_key.
    def __lt__(self, other: "QueueItem") -> bool:
        return self.priority_key < other.priority_key


# ---------------------------------------------------------------------------
# Scheduler implementations
# ---------------------------------------------------------------------------

class BaseScheduler:
    def get_priority_key(self, client_name: str, weight: float) -> tuple:
        raise NotImplementedError


class FIFOScheduler(BaseScheduler):
    """Pure FIFO: priority key is a monotone sequence number."""

    def __init__(self) -> None:
        self._seq = 0
        self._lock = threading.Lock()

    def get_priority_key(self, client_name: str, weight: float) -> tuple:
        with self._lock:
            key = self._seq
            self._seq += 1
        return (key,)


class WeightedPriorityScheduler(BaseScheduler):
    """Stride / virtual-finish-time scheduling.

    Each client accumulates virtual time at rate 1/weight.  Requests are
    ordered by their virtual finish time, so heavier clients advance slower
    and therefore appear earlier in the heap more often.
    """

    def __init__(self) -> None:
        self._client_vft: Dict[str, float] = {}
        self._global_vt: float = 0.0
        self._seq = 0
        self._lock = threading.Lock()

    def get_priority_key(self, client_name: str, weight: float) -> tuple:
        with self._lock:
            stride = 1.0 / weight
            base = self._client_vft.get(client_name, self._global_vt)
            vft = base + stride
            self._client_vft[client_name] = vft
            # Advance global virtual time to the minimum across all active clients.
            self._global_vt = min(self._client_vft.values())
            seq = self._seq
            self._seq += 1
        return (vft, seq)


def make_scheduler(mode: str) -> _BaseScheduler:
    if mode == "fifo":
        return FIFOScheduler()
    if mode == "weighted_priority":
        return WeightedPriorityScheduler()
    raise ValueError(f"Unknown scheduler_mode: {mode!r}")


# ---------------------------------------------------------------------------
# Async priority queue
# ---------------------------------------------------------------------------

class PriorityQueue:
    """Asyncio-native bounded priority queue backed by a heap."""

    def __init__(self, max_size: int) -> None:
        self._heap: list = []
        self._max_size = max_size
        self._cond: asyncio.Condition = asyncio.Condition()
        self._size = 0

    async def put(self, item: QueueItem) -> bool:
        """Enqueue item. Returns False immediately if the queue is full."""
        async with self._cond:
            if self._size >= self._max_size:
                return False
            heapq.heappush(self._heap, item)
            self._size += 1
            self._cond.notify()
            return True

    async def get(self) -> QueueItem:
        """Dequeue the highest-priority item, blocking until one is available."""
        async with self._cond:
            while self._size == 0:
                await self._cond.wait()
            item = heapq.heappop(self._heap)
            self._size -= 1
            return item

    async def get_with_timeout(self, timeout: float) -> Optional[QueueItem]:
        """Dequeue with a deadline. Returns None on timeout."""
        try:
            return await asyncio.wait_for(self.get(), timeout=timeout)
        except asyncio.TimeoutError:
            return None

    @property
    def size(self) -> int:
        return self._size
