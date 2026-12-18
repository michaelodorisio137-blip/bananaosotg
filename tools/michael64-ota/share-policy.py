"""Retain authentication, explicit write permission, and report mount failure."""
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def replace(a,b):
    global s
    assert s.count(a)==1, (a,s.count(a))
    s=s.replace(a,b,1)
replace("\tread only = no\n\tguest ok = GUESTOK",
        "\tread only = no\n\twrite list = WRITEUSER\n\tcreate mask = 0664\n\tdirectory mask = 0775\n\tguest ok = GUESTOK")
replace("s/MAPGUEST/bad user/; s/GUESTOK/yes/; /VALIDUSERS/d",
        "s/MAPGUEST/bad user/; s/GUESTOK/yes/; s/WRITEUSER/nobody/; /VALIDUSERS/d")
replace('s/MAPGUEST/never/; s/GUESTOK/no/; s/VALIDUSERS/valid users = $u/',
        's/MAPGUEST/never/; s/GUESTOK/no/; s/WRITEUSER/$u/; s/VALIDUSERS/valid users = $u/')
replace('    ksmbd.mountd -C $CONF -P $DB',
'''    # An SMB write list cannot override an underlying read-only filesystem.
    # Probe only a temporary file; never remount, format, or chmod user data.
    status=/run/banana/share-write-status
    : > "$status"
    for folder in /data /run/sd2; do
        [ "$folder" = /data ] || grep -q ' /run/sd2 ' /proc/mounts || continue
        if probe=$(mktemp "$folder/.banana-share-write.XXXXXX" 2>/dev/null); then
            if printf 'write test\\n' > "$probe" && rm -f "$probe"; then
                printf '%s: writable; SMB write list enabled\\n' "$folder" >> "$status"
                continue
            fi
            rm -f "$probe"
        fi
        printf '%s: local storage write failed; inspect filesystem/mount\\n' "$folder" >> "$status"
        logger -t banana-share "$folder cannot be written locally; SMB cannot repair a read-only mount"
    done
    ksmbd.mountd -C $CONF -P $DB''')
p.write_text(s)
