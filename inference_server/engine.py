"""ONNX inference engine: replica pool, batching, async worker loop."""

from __future__ import annotations

import asyncio
import logging
import time
from concurrent.futures import ThreadPoolExecutor
from typing import Dict, List, Optional, TYPE_CHECKING

import numpy as np
import onnxruntime as ort

if TYPE_CHECKING:
    from config import ServerConfig
    from scheduler import PriorityQueue, QueueItem  # noqa: F401
    from stats import StatsCollector

log = logging.getLogger(__name__)

# ort dtype string  →  numpy dtype
_ORT_TO_NUMPY: Dict[str, type] = {
    "tensor(float)":   np.float32,
    "tensor(double)":  np.float64,
    "tensor(int32)":   np.int32,
    "tensor(int64)":   np.int64,
    "tensor(int16)":   np.int16,
    "tensor(int8)":    np.int8,
    "tensor(uint8)":   np.uint8,
    "tensor(bool)":    np.bool_,
    "tensor(float16)": np.float16,
}


class InferenceEngine:
    def __init__(
        self,
        config: "ServerConfig",
        queue: "PriorityQueue",
        stats: "StatsCollector",
    ) -> None:
        self._config = config
        self._queue = queue
        self._stats = stats
        self._sessions: List[ort.InferenceSession] = []
        self._supports_batching = False
        self._executor = ThreadPoolExecutor(
            max_workers=config.replicas,
            thread_name_prefix="ort",
        )
        self._workers: List[asyncio.Task] = []
        self._loop: Optional[asyncio.AbstractEventLoop] = None

    # ------------------------------------------------------------------
    # Initialization (synchronous, call before start())
    # ------------------------------------------------------------------

    def initialize(self) -> None:
        """Load ONNX sessions. Raises on failure (model not found, bad file, …)."""
        providers = [
            ("CUDAExecutionProvider", {"device_id": 0}),
            "CPUExecutionProvider",
        ]
        opts = ort.SessionOptions()
        opts.execution_mode = ort.ExecutionMode.ORT_SEQUENTIAL
        # Limit CPU threads per session to avoid contention with multiple replicas.
        opts.inter_op_num_threads = 1
        opts.intra_op_num_threads = 1

        for i in range(self._config.replicas):
            session = ort.InferenceSession(
                self._config.model_path,
                sess_options=opts,
                providers=providers,
            )
            active = session.get_providers()[0]
            log.info("Session %d loaded on %s", i, active)
            self._sessions.append(session)

        self._supports_batching = _check_batching(self._sessions[0])
        log.info(
            "Model batching: %s | effective batch_size=%d",
            self._supports_batching,
            self._config.batch_size if self._supports_batching else 1,
        )

    def get_input_names(self) -> List[str]:
        return [inp.name for inp in self._sessions[0].get_inputs()]

    def get_output_names(self) -> List[str]:
        return [out.name for out in self._sessions[0].get_outputs()]

    # ------------------------------------------------------------------
    # Async lifecycle
    # ------------------------------------------------------------------

    async def start(self) -> None:
        self._loop = asyncio.get_running_loop()
        for i in range(self._config.replicas):
            task = asyncio.create_task(
                self._worker(i), name=f"inference-worker-{i}"
            )
            self._workers.append(task)
        log.info("Started %d inference worker(s)", self._config.replicas)

    async def stop(self) -> None:
        for task in self._workers:
            task.cancel()
        if self._workers:
            await asyncio.gather(*self._workers, return_exceptions=True)
        self._executor.shutdown(wait=False)

    # ------------------------------------------------------------------
    # Worker loop
    # ------------------------------------------------------------------

    async def _worker(self, idx: int) -> None:
        session = self._sessions[idx]
        effective_batch = self._config.batch_size if self._supports_batching else 1
        window_s = self._config.batch_time_window_ms / 1000.0

        while True:
            try:
                # Block until at least one item is available.
                first = await self._queue.get()
                batch: List["QueueItem"] = [first]

                # Greedily fill the batch within the time window.
                if effective_batch > 1:
                    deadline = self._loop.time() + window_s
                    while len(batch) < effective_batch:
                        remaining = deadline - self._loop.time()
                        if remaining <= 0:
                            break
                        item = await self._queue.get_with_timeout(remaining)
                        if item is None:
                            break
                        batch.append(item)

                # Skip items whose futures were already cancelled (client gone).
                batch = [it for it in batch if not it.future.done()]
                if not batch:
                    continue

                await self._run_batch(session, batch)

            except asyncio.CancelledError:
                break
            except Exception:
                log.exception("Worker %d encountered an unexpected error", idx)

    # ------------------------------------------------------------------
    # Batch execution
    # ------------------------------------------------------------------

    async def _run_batch(
        self, session: ort.InferenceSession, batch: List["QueueItem"]
    ) -> None:
        pickup_time = time.monotonic()

        if self._supports_batching and len(batch) > 1:
            await self._run_batched(session, batch, pickup_time)
        else:
            for item in batch:
                await self._run_single(session, item, pickup_time)

    async def _run_batched(
        self,
        session: ort.InferenceSession,
        batch: List["QueueItem"],
        pickup_time: float,
    ) -> None:
        merged = {
            k: np.concatenate([it.inputs[k] for it in batch], axis=0)
            for k in batch[0].inputs
        }
        inf_start = time.monotonic()
        try:
            outputs = await self._loop.run_in_executor(
                self._executor, _run_session, session, merged
            )
        except Exception as exc:
            inf_ms = (time.monotonic() - inf_start) * 1000
            for item in batch:
                wait_ms = (pickup_time - item.enqueue_time) * 1000
                self._stats.record(item.client_name, wait_ms, inf_ms)
                if not item.future.done():
                    item.future.set_exception(exc)
            return

        inf_ms = (time.monotonic() - inf_start) * 1000
        # Slice output back into per-request tensors.
        for i, item in enumerate(batch):
            wait_ms = (pickup_time - item.enqueue_time) * 1000
            self._stats.record(item.client_name, wait_ms, inf_ms / len(batch))
            if not item.future.done():
                item.future.set_result(
                    {name: arr[i : i + 1] for name, arr in outputs.items()}
                )

    async def _run_single(
        self,
        session: ort.InferenceSession,
        item: "QueueItem",
        pickup_time: float,
    ) -> None:
        inf_start = time.monotonic()
        try:
            outputs = await self._loop.run_in_executor(
                self._executor, _run_session, session, item.inputs
            )
        except Exception as exc:
            inf_ms = (time.monotonic() - inf_start) * 1000
            wait_ms = (pickup_time - item.enqueue_time) * 1000
            self._stats.record(item.client_name, wait_ms, inf_ms)
            if not item.future.done():
                item.future.set_exception(exc)
            return

        inf_ms = (time.monotonic() - inf_start) * 1000
        wait_ms = (pickup_time - item.enqueue_time) * 1000
        self._stats.record(item.client_name, wait_ms, inf_ms)
        if not item.future.done():
            item.future.set_result(outputs)


# ------------------------------------------------------------------
# Module-level helpers (picklable, safe to call from thread pool)
# ------------------------------------------------------------------

def _run_session(
    session: ort.InferenceSession, inputs: Dict[str, np.ndarray]
) -> Dict[str, np.ndarray]:
    output_names = [o.name for o in session.get_outputs()]
    results = session.run(output_names, inputs)
    return dict(zip(output_names, results))


def _check_batching(session: ort.InferenceSession) -> bool:
    """Return True if the first input has a dynamic batch dimension."""
    model_inputs = session.get_inputs()
    if not model_inputs:
        return False
    shape = model_inputs[0].shape
    if not shape:
        return False
    first_dim = shape[0]
    # Dynamic dimension is represented as None, -1, or a symbolic string.
    if first_dim is None or first_dim == -1:
        return True
    if isinstance(first_dim, str) and not first_dim.lstrip("-").isdigit():
        return True
    return False
