#!/usr/bin/env python3
import socket
import sys
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit("usage: send.py <ps5_ip> <file>")
host, payload = sys.argv[1], Path(sys.argv[2])
with socket.create_connection((host, 9021)) as sock:
    sock.sendall(payload.read_bytes())
print(f"sent {payload.name}")
