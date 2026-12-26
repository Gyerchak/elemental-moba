#!/usr/bin/env python3
"""Compatibility launcher for debug/automated."""
from pathlib import Path
import runpy

here = Path(__file__).resolve()
runpy.run_path(str(here.parents[1] / "debug/automated" / here.name), run_name="__main__")
