#!/usr/bin/env python3
"""Run the Manager bundled with the ESP32-C6 firmware from any working directory."""
from pathlib import Path
import runpy

if __name__ == "__main__":
    manager = Path(__file__).resolve().parents[1] / "ESP32 C6" / "tools" / "eos_lite_manager.py"
    runpy.run_path(str(manager), run_name="__main__")
