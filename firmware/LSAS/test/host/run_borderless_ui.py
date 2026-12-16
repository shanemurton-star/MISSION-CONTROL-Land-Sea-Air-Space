"""Compatibility entry point for the current coordinated native regression suite."""
from pathlib import Path
import runpy
runpy.run_path(str(Path(__file__).with_name('run_next_polish_ui.py')),run_name='__main__')
