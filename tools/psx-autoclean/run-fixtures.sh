#!/bin/bash
set -euo pipefail
core=$1; runner=$2; dir=$3; shift 3
here=$(cd "$(dirname "$0")";pwd)
mkdir -p "$dir/fixtures" "$dir/dumps" "$dir/empty"
python3 "$here/fixture.py" "$dir/fixtures"
for f in "$dir"/fixtures/mode-*.exe; do
  name=${f##*/};name=${name%.exe}
  env -u AZEEZ_EXPANDED_VIEWPORT timeout 30 "$@" "$runner" "$core" "$f" "$dir/dumps/$name.native" "$dir/empty"
  AZEEZ_EXPANDED_VIEWPORT=1 timeout 30 "$@" "$runner" "$core" "$f" "$dir/dumps/$name.expanded" "$dir/empty"
done
for f in "$dir"/fixtures/texture-*.exe; do
  name=${f##*/};name=${name%.exe}
  AZEEZ_EXPANDED_VIEWPORT=1 timeout 30 "$@" "$runner" "$core" "$f" "$dir/dumps/$name" "$dir/empty"
done
python3 "$here/verify.py" "$dir/dumps"
