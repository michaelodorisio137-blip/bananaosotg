#!/usr/bin/env python3
"""Install the UI action and internal slot detection into the unified OTA."""
from pathlib import Path
import sys, subprocess
mode, root = sys.argv[1], Path(sys.argv[2])
def edit(s, a, b):
    if s.count(a) != 1: raise SystemExit("eMMC patch anchor mismatch: " + a[:100])
    return s.replace(a,b,1)
if mode == "--ui":
    p=root/"ui/src/settings.cpp"
    s=p.read_text()
    a='\t\tadd(S, "gear", "Updates", "New versions of Banana: checking, installing, and going back.", "", "sys_updates", {}, {}, Item::PAGE);'
    s=edit(s,a,a+'\n\t\tif (readLine("/etc/banana/board") == "rgds") add(S, "gear", "Install to internal eMMC", "ERASES internal Android. Keeps the running SD and USB storage. Connect power, charge above 50%, then press A twice to install.", "", "azeez_emmc_install", { "" }, { "" }, Item::ACTION);')
    s=s.replace(a,a+'\n\t\tif (readLine("/etc/banana/board") == "rgds") add(S, "gear", "Repair internal eMMC bootloader", "Repairs only the internal loader. Preserves all existing partitions and files. Connect power, charge above 50%, then press A twice.", "", "azeez_emmc_repair", { "" }, { "" }, Item::ACTION);',1)
    a='\t\t\tif (it.key == "switch")\n'
    s=edit(s,a,r'''			if (it.key == "azeez_emmc_install" || it.key == "azeez_emmc_repair")
			{
				openUpdates();
				unlink((runDir + "/update-status").c_str());
				ustatus = "starting";
				applying = true; updated = false; installView = true;
				installVersion = "Internal eMMC";
				nextStatus2 = now + 500;
				spawn("/usr/libexec/banana/azeez-emmc-install", it.key == "azeez_emmc_repair" ? "repair" : "install");
				return MOVED;
			}
'''+a)
    s=edit(s,'if (updated && (k == Key::A || k == Key::START)) return REBOOT;', 'if (updated && installVersion != "Internal eMMC" && (k == Key::A || k == Key::START)) return REBOOT;')
    a='const bool failed = !applying && !updated && ustatus.compare(0, 6, "failed") == 0;'
    s=edit(s,a,a+'\n\t\tconst bool emmc = installVersion == "Internal eMMC";')
    s=edit(s,'if (updated) { pct = 100; step = "Written to the other slot"; }','if (updated) { pct = 100; step = emmc ? "Internal image verified" : "Written to the other slot"; }')
    s=edit(s,'const std::string title = updated ? "Update ready" : failed ? "Update failed" : "Installing update";','const std::string title = emmc ? (updated ? "Internal eMMC ready" : failed ? "Installation failed" : "Installing internal eMMC") : (updated ? "Update ready" : failed ? "Update failed" : "Installing update");')
    s=edit(s,'const std::string ver = "Banana " + (installVersion.empty() ? std::string("update") : installVersion);','const std::string ver = emmc ? "AzeezOS 3 internal eMMC" : "Banana " + (installVersion.empty() ? std::string("update") : installVersion);')
    a='\t\twrapped(note, 20, 60, failed ? 200 : 300, 520, 4, failed ? p.ink : p.muted);'
    s=edit(s,a,'\t\tif (emmc) note = applying ? "Keep power connected. Installing to internal eMMC; SD and USB are not being written." : updated ? "Power off using the menu, remove the 256 GB boot SD, then power on. Keep the 1 TB USB drive connected. First boot is unverified." : ustatus + ". The running SD and USB were not modified.";\n'+a)
    a='float aw = faceWidth("A", "Restart");\n\t\t\t\tface("A", "Restart", 622 - aw, aw);'
    s=edit(s,a,'const char* act = emmc ? "Back" : "Restart";\n\t\t\t\tfloat aw = faceWidth("A", act);\n\t\t\t\tface("A", act, 622 - aw, aw);')
    p.write_text(s)
elif mode == "--rootfs":
    p=root/"etc/init.d/rcS"
    s=p.read_text()
    a='SLOT=a; grep -q \'root=PARTLABEL=banana-root-b\' /proc/cmdline && SLOT=b'
    s=edit(s,a,"SLOT=a; grep -Eq 'root=PARTLABEL=(banana-root-b|azeez-emmc-root-b)( |$)' /proc/cmdline && SLOT=b")
    a='DISK=$(root_disk /proc/self/mountinfo /sys)\n'
    s=edit(s,a,a+r'''# An internal boot must never fall back to the removable card by name.
if grep -q 'root=PARTLABEL=azeez-emmc-root-' /proc/cmdline; then
    if [ -z "$DISK" ] || [ "$(cat "/sys/class/block/$(basename "$DISK")/device/type" 2>/dev/null)" != MMC ]; then
        echo 'AzeezOS: internal root identity invalid; refusing data initialization' >/dev/kmsg
        exit 1
    fi
fi
''')
    p.write_text(s)
    subprocess.run(["sh","-n",str(p)],check=True)
else:
    raise SystemExit("invalid mode")
