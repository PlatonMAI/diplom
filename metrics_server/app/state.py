"""Global application state — set once at startup."""
from typing import Optional
from app.config import Config

config: Optional[Config] = None
