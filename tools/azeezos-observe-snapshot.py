#!/usr/bin/env python3
"""Local capture stage; transport and device input integration are separate."""
import json, os, pathlib, time, tempfile
ROOT = pathlib.Path("/data/banana/observe")
def read(path, limit=65536):
    try:
        with open(path, "rb") as f:
            return f.read(limit).decode("utf-8", "replace")
    except OSError:
        return None
def snapshot():
    ROOT.mkdir(mode=0o700, parents=True, exist_ok=True)
    os.chmod(ROOT, 0o700)
    report = {"schema": 1, "timestamp": time.time(), "firmware": read("/etc/banana/version"),
              "cpu": read("/proc/stat"), "memory": read("/proc/meminfo"),
              "thermal": {str(p): read(p, 128) for p in pathlib.Path("/sys/class/thermal").glob("thermal_zone*/temp")},
              "unavailable": ["fps", "effective_config", "dual_screen", "upload"]}
    fd, path = tempfile.mkstemp(dir=ROOT, prefix=".snapshot-")
    try:
        with os.fdopen(fd, "w") as f:
            json.dump(report, f)
        os.replace(path, ROOT / "latest.json")
    finally:
        if os.path.exists(path):
            os.unlink(path)
if __name__ == "__main__":
    snapshot()
