"""gRPC servicer: decodes tensors, enqueues requests, returns results."""

from __future__ import annotations

import asyncio
import logging
import time
from typing import Dict, TYPE_CHECKING

import grpc
import numpy as np

import inference_pb2
import inference_pb2_grpc
from scheduler import PriorityQueue, QueueItem, BaseScheduler

if TYPE_CHECKING:
    from config import ServerConfig

log = logging.getLogger(__name__)

# Proto DType enum value → numpy dtype
_DTYPE_FROM_PROTO: Dict[int, type] = {
    0: np.float32,   # FLOAT32
    1: np.float64,   # FLOAT64
    2: np.int32,     # INT32
    3: np.int64,     # INT64
    4: np.int16,     # INT16
    5: np.int8,      # INT8
    6: np.uint8,     # UINT8
    7: np.bool_,     # BOOL
    8: np.float16,   # FLOAT16
}

# numpy dtype → Proto DType enum value
_DTYPE_TO_PROTO: Dict[type, int] = {v: k for k, v in _DTYPE_FROM_PROTO.items()}
# Some numpy dtype types exposed as numpy.dtype instances need .type
_NUMPY_TYPE_TO_PROTO: Dict[type, int] = {
    np.float32:  0,
    np.float64:  1,
    np.int32:    2,
    np.int64:    3,
    np.int16:    4,
    np.int8:     5,
    np.uint8:    6,
    np.bool_:    7,
    np.float16:  8,
}


class InferenceServicer(inference_pb2_grpc.InferenceServiceServicer):
    def __init__(
        self,
        config: "ServerConfig",
        queue: PriorityQueue,
        scheduler: "BaseScheduler",
    ) -> None:
        self._config = config
        self._queue = queue
        self._scheduler = scheduler

    async def Inference(
        self,
        request: inference_pb2.InferenceRequest,
        context: grpc.aio.ServicerContext,
    ) -> inference_pb2.InferenceResponse:
        client_name = request.client_name or "unknown"
        weight = self._config.get_client_weight(client_name)

        # Decode input tensors.
        try:
            inputs = _decode_tensors(request.inputs)
        except Exception as exc:
            await context.abort(grpc.StatusCode.INVALID_ARGUMENT, str(exc))
            return inference_pb2.InferenceResponse()

        loop = asyncio.get_running_loop()
        future: asyncio.Future = loop.create_future()

        # Cancel the future automatically if the client disconnects.
        def _on_rpc_done(_ctx=None) -> None:
            if not future.done():
                future.cancel()

        context.add_done_callback(_on_rpc_done)

        priority_key = self._scheduler.get_priority_key(client_name, weight)
        item = QueueItem(
            priority_key=priority_key,
            inputs=inputs,
            client_name=client_name,
            future=future,
            enqueue_time=time.monotonic(),
        )

        if not await self._queue.put(item):
            await context.abort(
                grpc.StatusCode.RESOURCE_EXHAUSTED,
                "Inference queue is full. Try again later.",
            )
            return inference_pb2.InferenceResponse()

        try:
            outputs: Dict[str, np.ndarray] = await future
        except asyncio.CancelledError:
            # Client disconnected while waiting; gRPC framework handles the rest.
            return inference_pb2.InferenceResponse()
        except Exception as exc:
            log.error("Inference error for client %r: %s", client_name, exc)
            await context.abort(grpc.StatusCode.INTERNAL, str(exc))
            return inference_pb2.InferenceResponse()

        response = inference_pb2.InferenceResponse()
        for name, array in outputs.items():
            response.outputs.append(_encode_tensor(name, array))

        log.info(
            "client=%r outputs=%s",
            client_name,
            {name: list(arr.shape) for name, arr in outputs.items()},
        )
        return response


# ---------------------------------------------------------------------------
# Tensor helpers
# ---------------------------------------------------------------------------

def _decode_tensors(
    proto_tensors,
) -> Dict[str, np.ndarray]:
    result: Dict[str, np.ndarray] = {}
    for t in proto_tensors:
        dtype = _DTYPE_FROM_PROTO.get(t.dtype)
        if dtype is None:
            raise ValueError(f"Unsupported dtype enum value: {t.dtype}")
        shape = tuple(t.shape)
        try:
            array = np.frombuffer(t.data, dtype=dtype).reshape(shape).copy()
        except Exception as exc:
            raise ValueError(
                f"Tensor {t.name!r}: cannot reshape {len(t.data)} bytes "
                f"to dtype={dtype.__name__} shape={shape}: {exc}"
            ) from exc
        result[t.name] = array
    return result


def _encode_tensor(name: str, array: np.ndarray) -> inference_pb2.Tensor:
    tensor = inference_pb2.Tensor()
    tensor.name = name
    tensor.dtype = _NUMPY_TYPE_TO_PROTO.get(array.dtype.type, 0)  # fallback FLOAT32
    tensor.shape.extend(array.shape)
    tensor.data = array.tobytes()
    return tensor
