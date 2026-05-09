"""Remote inference client."""

from typing import Any, Dict

import grpc
import numpy as np
import numpy.typing as npt

from proto import inference_pb2, inference_pb2_grpc

NDArray = npt.NDArray[Any]

_DTYPE_TO_PROTO = {
    np.float32: inference_pb2.FLOAT32,
    np.float64: inference_pb2.FLOAT64,
    np.int32:   inference_pb2.INT32,
    np.int64:   inference_pb2.INT64,
    np.int16:   inference_pb2.INT16,
    np.int8:    inference_pb2.INT8,
    np.uint8:   inference_pb2.UINT8,
    np.bool_:   inference_pb2.BOOL,
    np.float16: inference_pb2.FLOAT16,
}

_PROTO_TO_DTYPE = {v: k for k, v in _DTYPE_TO_PROTO.items()}


def _array_to_tensor(name: str, array: NDArray) -> Any:
    dtype_proto = _DTYPE_TO_PROTO.get(array.dtype.type)
    if dtype_proto is None:
        raise ValueError(f"Unsupported numpy dtype: {array.dtype}")
    contiguous = np.ascontiguousarray(array)
    return inference_pb2.Tensor(
        name=name,
        dtype=dtype_proto,
        shape=list(contiguous.shape),
        data=contiguous.tobytes(),
    )


def _tensor_to_array(tensor: Any) -> NDArray:
    dtype = _PROTO_TO_DTYPE.get(tensor.dtype)
    if dtype is None:
        raise ValueError(f"Unsupported proto dtype: {tensor.dtype}")
    return np.frombuffer(tensor.data, dtype=dtype).reshape(tensor.shape)


class RemoteInferenceClient:
    """Client for the remote gRPC inference service.

    Future extensions (HTTP scheduling endpoint, etc.) will be added
    as additional channels/stubs alongside the existing gRPC one.
    """

    GRPC_ENDPOINT: str = "localhost:57167"

    def __init__(self, client_name: str) -> None:
        self.client_name = client_name
        self._channel = grpc.insecure_channel(self.GRPC_ENDPOINT)
        self._stub = inference_pb2_grpc.InferenceServiceStub(self._channel)

    def infer(self, inputs: Dict[str, NDArray]) -> Dict[str, NDArray]:
        """Run inference.

        Args:
            inputs: mapping of tensor name to numpy array.

        Returns:
            Mapping of output tensor name to numpy array.
        """
        tensors = [_array_to_tensor(name, arr) for name, arr in inputs.items()]
        request = inference_pb2.InferenceRequest(
            client_name=self.client_name,
            inputs=tensors,
        )
        response = self._stub.Inference(request)
        return {t.name: _tensor_to_array(t) for t in response.outputs}

    def close(self) -> None:
        """Close the gRPC channel."""
        self._channel.close()

    def __enter__(self) -> "RemoteInferenceClient":
        return self

    def __exit__(self, *_) -> None:
        self.close()
