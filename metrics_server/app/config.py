from dataclasses import dataclass, field
import yaml


@dataclass
class SchedulerConfig:
    url: str


@dataclass
class DBConfig:
    url: str


@dataclass
class CollectionConfig:
    interval_seconds: int = 30


@dataclass
class ServerConfig:
    host: str = "0.0.0.0"
    port: int = 8000


@dataclass
class Config:
    scheduler: SchedulerConfig
    scheduler_db: DBConfig
    metrics_db: DBConfig
    collection: CollectionConfig
    server: ServerConfig
    debug: bool = False


def load_config(path: str) -> Config:
    with open(path) as f:
        raw = yaml.safe_load(f)
    return Config(
        scheduler=SchedulerConfig(**raw["scheduler"]),
        scheduler_db=DBConfig(**raw["scheduler_db"]),
        metrics_db=DBConfig(**raw["metrics_db"]),
        collection=CollectionConfig(**raw.get("collection", {})),
        server=ServerConfig(**raw.get("server", {})),
        debug=raw.get("debug", False),
    )
