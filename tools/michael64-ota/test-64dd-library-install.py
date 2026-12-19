"""Exercise the package overlay and the installed library tile entry point."""
from configparser import ConfigParser
import os
from pathlib import Path
import runpy
import sys
import tarfile
import tempfile
from types import SimpleNamespace
from unittest.mock import Mock, patch
from xml.etree import ElementTree

tools = Path(__file__).resolve().parent
installer = runpy.run_path(str(tools / "install-64dd-library.py"))["install"]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    systems = root / "etc/banana/systems.conf"
    systems.parent.mkdir(parents=True)
    with tarfile.open(tools.parent.parent / "BananaLinux-0.5.0.tar.gz") as src:
        with src.extractfile("BananaLinux-0.5.0/system/rootfs/etc/banana/systems.conf") as conf:
            stock = conf.read().decode()
    systems.write_text(stock)
    installer(root)
    installed = systems.read_text()
    assert installed.startswith(stock.rstrip())
    installer(root)
    assert systems.read_text() == installed
    config = ConfigParser(interpolation=None)
    config.read_string(installed)
    tile = config["michael64dd"]
    folder = root / tile["folder"].lstrip("/")
    path = ElementTree.parse(folder / "gamelist.xml").findtext("./game/path")
    assert (folder / path).is_file() and Path(path).suffix[1:] == tile["ext"]
    program, placeholder = tile["run"].split()
    assert placeholder == "%ROM%"
    wrapper = root / program.lstrip("/")
    assert wrapper.stat().st_mode & 0o111
    launch = Mock(return_value=0)
    with patch.dict(sys.modules, {"michael64_experimental": SimpleNamespace(launch_disk_library=launch)}):
        with patch.dict(os.environ, {"BANANA_DATA": "/custom/data", "BANANA_ROMS": "/custom/roms"}, clear=True):
            try:
                runpy.run_path(str(wrapper), run_name="__main__")
            except SystemExit as e:
                assert e.code == 0
            else:
                raise AssertionError("Expected launcher to propagate emulator status")
        launch.assert_called_once_with(Path("/custom/data"), roms=Path("/custom/roms"))
        with patch.dict(os.environ, {"BANANA_DRM_LEASE_FD": "8"}, clear=True):
            try:
                runpy.run_path(str(wrapper), run_name="__main__")
            except SystemExit as e:
                assert "release both panels" in str(e)
            else:
                raise AssertionError("A panel lease must not launch the two-screen browser")
        assert launch.call_count == 1
print("PASS: idempotent rootfs package, real system config, tile dispatch and no single-panel lease")
