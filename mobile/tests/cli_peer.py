"""Host the real CLI in a PTY for the disposable mobile lifecycle test."""
import importlib.util
import os
from pathlib import Path
import sys

source = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("harbor_pty", source / "tests/cli-pty.py")
harness = importlib.util.module_from_spec(spec)
spec.loader.exec_module(harness)

print("starting", flush=True)
term = harness.Term(dict(os.environ, TERM="xterm"))
try:
    attached = term.wait_for("no friends yet", 12)
    print("ready" if attached else "unavailable", flush=True)
    if attached:
        sys.stdin.readline()
finally:
    term.send(":quit\r")
    status = term.finish(seconds=10)
    os.close(term.fd)
if not attached or status != 0:
    sys.exit(1)
