#!/bin/bash
set -euo pipefail
update="$1/tools/t2mgba-update"
for patch in input.patch input-hardware.patch cheats.patch; do
    git apply --check "$update/$patch"
    git apply "$update/$patch"
done
python3 "$update/layers.py" frontend "$PWD"
sh -n tools/run-t2mgba
python3 "$update/test-input.py" tools/t2mgba.c
python3 "$update/test-prefs.py" tools/t2mgba.c
