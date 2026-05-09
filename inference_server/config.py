"""Server configuration: schema and loader."""

from __future__ import annotations

import os
import sys
from typing import Dict, Literal

import yaml
from pydantic import BaseModel, ConfigDict, Field, field_validator


class ClientConfig(BaseModel):
    model_config = ConfigDict(extra="forbid")

    weight: int = Field(default=1, gt=0, description="Scheduling weight (higher = more priority)")


class ServerConfig(BaseModel):
    """
    Expected static_config.yaml layout:

        model_path: /path/to/model.onnx
        replicas: 2
        batch_size: 8
        batch_time_window_ms: 50
        queue_size: 100
        scheduler_mode: weighted_priority   # fifo | weighted_priority
        grpc_port: 50051
        http_port: 8080
        clients:                            # optional
          alice:
            weight: 3.0
          bob:
            weight: 1.5
    """

    model_config = ConfigDict(extra="forbid")

    model_path: str
    replicas: int = Field(ge=1)
    batch_size: int = Field(ge=1)
    batch_time_window_ms: int = Field(ge=0)
    queue_size: int = Field(ge=1)
    scheduler_mode: Literal["fifo", "weighted_priority"]
    grpc_port: int = Field(ge=1, le=65535)
    http_port: int = Field(ge=1, le=65535)
    clients: Dict[str, ClientConfig] = Field(default_factory=dict)

    @field_validator("model_path")
    @classmethod
    def _model_exists(cls, v: str) -> str:
        if not os.path.isfile(v):
            raise ValueError(f"model_path does not exist: {v!r}")
        return v

    def get_client_weight(self, client_name: str) -> float:
        c = self.clients.get(client_name)
        return c.weight if c is not None else 1.0


def load_config(path: str = "static_config.yaml") -> ServerConfig:
    """Load and validate config. Exits with a human-readable error on failure."""
    try:
        with open(path, "r") as fh:
            raw = yaml.safe_load(fh)
    except FileNotFoundError:
        print(f"Config file not found: {path!r}", file=sys.stderr)
        sys.exit(1)
    except yaml.YAMLError as exc:
        print(f"YAML parse error in {path!r}: {exc}", file=sys.stderr)
        sys.exit(1)

    if not isinstance(raw, dict):
        print(f"Config must be a YAML mapping, got {type(raw).__name__}", file=sys.stderr)
        sys.exit(1)

    try:
        return ServerConfig(**raw)
    except Exception as exc:
        print(f"Config validation error:\n{exc}", file=sys.stderr)
        sys.exit(1)
