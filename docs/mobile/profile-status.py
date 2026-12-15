#!/usr/bin/env python3
"""Report only local helper lifecycle metadata for the Slice 0B test profile."""
import json
import os
import socket
import stat
import sys
import time

base = os.path.expanduser("~/.local/share/harbor-mobile-slice0b")
state = os.path.join(base, "state")
path = os.path.join(state, "omaq.sock")
try:
    marker = json.load(open(os.path.join(state, "omaq.protocol"), encoding="utf-8"))
    pid = int(marker["pid"])
    if not 0 < pid <= 4194304:
        raise ValueError("invalid pid")
    os.kill(pid, 0)
    alive = True
except (OSError, ValueError, TypeError, KeyError, OverflowError):
    pid, alive = None, False
try:
    st = os.lstat(path)
    private_socket = stat.S_ISSOCK(st.st_mode) and st.st_uid == os.geteuid() and not (st.st_mode & 0o077)
except OSError:
    private_socket = False
connectable = False
if private_socket:
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.settimeout(1)
            client.connect(path)
            connectable = True
    except OSError:
        pass
print(json.dumps({"time_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                  "marker_pid": pid, "pid_exists": alive, "private_socket": private_socket,
                  "socket_connectable": connectable}))
