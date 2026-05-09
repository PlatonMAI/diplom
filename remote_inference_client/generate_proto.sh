#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

PATH=".venv/bin:$PATH" python -m grpc_tools.protoc \
    -I proto \
    --python_out=proto \
    --grpc_python_out=proto \
    --mypy_out=proto \
    proto/inference.proto

# grpc_tools generates an absolute import; fix it for use as a package
sed -i 's/^import inference_pb2 as inference__pb2$/from proto import inference_pb2 as inference__pb2/' \
    proto/inference_pb2_grpc.py

echo "Proto stubs regenerated successfully."
