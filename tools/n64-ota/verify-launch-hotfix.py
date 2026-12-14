import importlib.util
from pathlib import Path
import sys
p = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("manifest", p / "gb-top-screen/overlay.py")
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
old, new = (m.manifest(Path(arg)) for arg in sys.argv[1:])
diff = {k for k in old.keys() | new.keys() if old.get(k) != new.get(k)}
launcher = "usr/libexec/banana/run-n64-standalone"
assert diff == {launcher, "etc/banana/version"}, diff
assert (Path(sys.argv[2]) / launcher).read_bytes() == (p / "n64-ota/run-n64-standalone").read_bytes()
print("PASS: Only the standalone N64 launcher and firmware version changed")
