#!/usr/bin/env bash
set -euo pipefail
prefix=${1:?}
adb shell dumpsys SurfaceFlinger --timestats -enable >/dev/null
trap 'adb shell dumpsys SurfaceFlinger --timestats -disable >/dev/null' EXIT
for run in 1 2 3; do
  adb shell dumpsys SurfaceFlinger --timestats -clear >/dev/null
  bash work/e404-all-in-one/test-transitions.sh "$prefix-$run-gfx.log"
  adb shell dumpsys SurfaceFlinger --timestats -dump > "$prefix-$run-sf.log"
done
