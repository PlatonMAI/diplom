#!/usr/bin/env bash
# Generate Python gRPC stubs from proto/inference.proto.
# Output lands next to server.py so imports work without package prefixes.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

python3 -m grpc_tools.protoc \
    -I proto \
    --python_out=. \
    --grpc_python_out=. \
    proto/inference.proto

echo "Generated inference_pb2.py and inference_pb2_grpc.py"
