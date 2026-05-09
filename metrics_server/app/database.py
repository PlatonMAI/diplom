from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker, Session
from typing import Generator

from app.config import Config

_scheduler_session_factory = None
_metrics_session_factory = None


def init_databases(config: Config) -> None:
    global _scheduler_session_factory, _metrics_session_factory

    scheduler_engine = create_engine(config.scheduler_db.url, pool_pre_ping=True)
    metrics_engine = create_engine(config.metrics_db.url, pool_pre_ping=True)

    _scheduler_session_factory = sessionmaker(bind=scheduler_engine, autocommit=False, autoflush=False)
    _metrics_session_factory = sessionmaker(bind=metrics_engine, autocommit=False, autoflush=False)

    from app.models import MetricsBase
    MetricsBase.metadata.create_all(metrics_engine)


def get_scheduler_db() -> Generator[Session, None, None]:
    session = _scheduler_session_factory()
    try:
        yield session
    finally:
        session.close()


def get_metrics_db() -> Generator[Session, None, None]:
    session = _metrics_session_factory()
    try:
        yield session
    finally:
        session.close()


def make_scheduler_session() -> Session:
    return _scheduler_session_factory()


def make_metrics_session() -> Session:
    return _metrics_session_factory()
