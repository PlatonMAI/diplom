from datetime import datetime
from sqlalchemy import Column, Integer, Float, String, DateTime, UniqueConstraint
from sqlalchemy.orm import DeclarativeBase


class MetricsBase(DeclarativeBase):
    pass


class InstantMetric(MetricsBase):
    """Time-series snapshot: one row per collection cycle per job."""
    __tablename__ = "instant_metrics"

    id = Column(Integer, primary_key=True, autoincrement=True)
    job_id = Column(Integer, nullable=False, index=True)
    collected_at = Column(DateTime, nullable=False, default=datetime.utcnow, index=True)
    gpu_utilization = Column(Float)
    sm_gpu_utilization = Column(Float)
    gpu_memory_usage = Column(Float)
    queue_size_current = Column(Integer)


class QuantileMetric(MetricsBase):
    """Latest quantile (percentile) metrics for a job — global across all clients."""
    __tablename__ = "quantile_metrics"

    job_id = Column(Integer, primary_key=True)
    collected_at = Column(DateTime, nullable=False)
    queue_wait_p50 = Column(Float)
    queue_wait_p75 = Column(Float)
    queue_wait_p90 = Column(Float)
    queue_wait_p95 = Column(Float)
    queue_wait_p99 = Column(Float)
    inference_p50 = Column(Float)
    inference_p75 = Column(Float)
    inference_p90 = Column(Float)
    inference_p95 = Column(Float)
    inference_p99 = Column(Float)


class QuantileMetricClient(MetricsBase):
    """Latest quantile metrics for a (job, client) pair."""
    __tablename__ = "quantile_metrics_client"

    job_id = Column(Integer, primary_key=True)
    client_name = Column(String, primary_key=True)
    collected_at = Column(DateTime, nullable=False)
    requests = Column(Integer)
    queue_wait_p50 = Column(Float)
    queue_wait_p75 = Column(Float)
    queue_wait_p90 = Column(Float)
    queue_wait_p95 = Column(Float)
    queue_wait_p99 = Column(Float)
    inference_p50 = Column(Float)
    inference_p75 = Column(Float)
    inference_p90 = Column(Float)
    inference_p95 = Column(Float)
    inference_p99 = Column(Float)


class ScalarMetric(MetricsBase):
    """Latest scalar metrics for a job."""
    __tablename__ = "scalar_metrics"

    job_id = Column(Integer, primary_key=True)
    collected_at = Column(DateTime, nullable=False)
    total_requests = Column(Integer)
