#!/bin/sh
# The UI invokes this supervisor rather than Python directly so even import/exec errors are visible.
D=/run/banana/miracast
L=/data/banana/logs/miracast.log
mkdir -p "$D" "$(dirname "$L")" || exit 1
state(){ printf '%s\n' "$*" > "$D/status.$$" && mv "$D/status.$$" "$D/status"; }
case "$1" in
status) cat "$D/status" 2>/dev/null || echo Stopped; exit 0 ;;
stop)
    touch "$D/stop"
    state "Disconnect requested"
    exit 0 ;;
scan|connect) ;;
*) exit 2 ;;
esac
exec 9>"$D/supervisor.lock"
flock -n 9 || exit 0
state "Starting Wi-Fi Direct..."
if ! command -v python3 >/dev/null 2>&1; then state "Python runtime missing"; exit 1; fi
if [ ! -x /usr/libexec/banana/miracast-python ]; then state "Miracast worker missing"; exit 1; fi
export PYTHONUNBUFFERED=1
python3 /usr/libexec/banana/miracast-python "$1" >> "$L" 2>&1
rc=$?
if [ "$rc" != 0 ]; then
    case "$(cat "$D/status" 2>/dev/null)" in
    Miracast:*) ;;
    *) state "Miracast worker failed (exit $rc); see miracast.log" ;;
    esac
fi
exit "$rc"
