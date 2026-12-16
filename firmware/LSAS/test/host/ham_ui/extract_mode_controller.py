"""Compile the actual main.c mode callback in the host UI harness, not a copy."""
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text()
start = source.index('static void radio_mode_changed(lv_event_t *event)\n{')
body = source.index('{', start)
depth = 1
end = body + 1
while depth:
    depth += (source[end] == '{') - (source[end] == '}')
    end += 1
Path(sys.argv[2]).write_text(source[start:end] + '\n')
