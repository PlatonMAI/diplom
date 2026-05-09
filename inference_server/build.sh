#!/usr/bin/env bash
# Build a single-file executable.
#
# Usage:
#   bash build.sh cpu   — bundle onnxruntime (CPU-only)
#   bash build.sh gpu   — bundle onnxruntime-gpu (CUDA)
#
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# ------------------------------------------------------------------ args
MODE="${1:-}"
if [[ "$MODE" != "cpu" && "$MODE" != "gpu" ]]; then
    echo "Usage: bash build.sh <cpu|gpu>" >&2
    exit 1
fi

BINARY_NAME="inference_server_${MODE}"

# ------------------------------------------------------------------ checks
echo "==> Checking dependencies..."

# Packages that must be importable before PyInstaller runs.
# Format: "import_name|pip_package_name"
REQUIRED_PACKAGES=(
    "grpc|grpcio"
    "grpc.aio|grpcio"
    "aiohttp|aiohttp"
    "yaml|PyYAML"
    "pydantic|pydantic"
    "numpy|numpy"
    "appdirs|appdirs"
    "pkg_resources|setuptools"
)

# pyinstaller is a CLI tool, not an importable module — check separately.
if ! command -v pyinstaller &>/dev/null; then
    echo "" >&2
    echo "ERROR: pyinstaller command not found." >&2
    echo "       Install: pip install pyinstaller" >&2
    exit 1
fi

MISSING=()
for entry in "${REQUIRED_PACKAGES[@]}"; do
    import_name="${entry%%|*}"
    pip_name="${entry##*|}"
    if ! python3 -c "import ${import_name}" 2>/dev/null; then
        MISSING+=("$pip_name")
    fi
done

if [[ "${#MISSING[@]}" -gt 0 ]]; then
    echo "" >&2
    echo "ERROR: The following packages are not installed on the build machine:" >&2
    for pkg in "${MISSING[@]}"; do
        echo "         - ${pkg}" >&2
    done
    echo "" >&2
    echo "       Install all at once: pip install ${MISSING[*]}" >&2
    exit 1
fi

echo "    common dependencies — OK"

# onnxruntime is checked separately because the required variant depends on MODE.
if ! python3 -c "import onnxruntime" 2>/dev/null; then
    echo "" >&2
    echo "ERROR: onnxruntime is not installed on the build machine." >&2
    if [[ "$MODE" == "gpu" ]]; then
        echo "       Install: pip install onnxruntime-gpu" >&2
    else
        echo "       Install: pip install onnxruntime" >&2
    fi
    exit 1
fi

# For GPU build, verify that CUDAExecutionProvider is compiled in
# (i.e. onnxruntime-gpu, not the CPU-only onnxruntime, is installed).
# get_all_providers() lists providers compiled into the package regardless
# of whether GPU hardware is present on the build machine.
if [[ "$MODE" == "gpu" ]]; then
    if ! python3 -c "
import onnxruntime as ort, sys
if 'CUDAExecutionProvider' not in ort.get_all_providers():
    sys.exit(1)
" 2>/dev/null; then
        echo "" >&2
        echo "ERROR: GPU build requested but the installed onnxruntime does not" >&2
        echo "       include CUDAExecutionProvider." >&2
        echo "       The CPU-only 'onnxruntime' package appears to be installed instead." >&2
        echo "       Fix: pip uninstall onnxruntime && pip install onnxruntime-gpu" >&2
        exit 1
    fi
fi

ORT_VERSION=$(python3 -c "import onnxruntime; print(onnxruntime.__version__)")
echo "    onnxruntime ${ORT_VERSION} [mode=${MODE}] — OK"

# ------------------------------------------------------------------ proto
echo "==> Generating proto stubs..."
bash generate_proto.sh

# ------------------------------------------------------------------ build
echo "==> Running PyInstaller (output: dist/${BINARY_NAME})..."
pyinstaller \
    --onefile \
    --name "$BINARY_NAME" \
    --hidden-import=grpc \
    --hidden-import=grpc._cython.cygrpc \
    --hidden-import=grpc.aio \
    --hidden-import=grpc._channel \
    --hidden-import=grpc._server \
    --hidden-import=grpc._interceptor \
    --hidden-import=aiohttp \
    --hidden-import=aiohttp.web \
    --hidden-import=aiohttp.web_runner \
    --hidden-import=aiohttp.web_exceptions \
    --hidden-import=yaml \
    --hidden-import=pydantic \
    --hidden-import=pydantic_core \
    --hidden-import=numpy \
    --hidden-import=onnxruntime \
    --hidden-import=onnxruntime.capi \
    --hidden-import=onnxruntime.capi._pybind_state \
    --hidden-import=appdirs \
    --hidden-import=pkg_resources \
    --collect-all=onnxruntime \
    --collect-all=grpc \
    --collect-all=aiohttp \
    --collect-all=pkg_resources \
    server.py

# ------------------------------------------------------------------ verify
BINARY_PATH="dist/${BINARY_NAME}"
if [[ ! -f "$BINARY_PATH" ]]; then
    echo "" >&2
    echo "ERROR: PyInstaller finished but ${BINARY_PATH} was not created." >&2
    exit 1
fi

if [[ ! -x "$BINARY_PATH" ]]; then
    echo "" >&2
    echo "ERROR: ${BINARY_PATH} exists but is not executable." >&2
    exit 1
fi

echo ""
echo "Build complete -> ${BINARY_PATH}"
echo "Run: ./${BINARY_PATH}  (static_config.yaml must be in the working directory)"
