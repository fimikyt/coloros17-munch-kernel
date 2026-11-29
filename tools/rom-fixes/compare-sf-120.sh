#!/usr/bin/env bash
set -euo pipefail
prefix=${1:?}
record=${2:-3}
adb shell dumpsys SurfaceFlinger --timestats -enable >/dev/null
trap 'adb shell dumpsys SurfaceFlinger --timestats -disable >/dev/null' EXIT
accepted=0
for attempt in $(seq 1 12); do
    adb shell 'input keyevent KEYCODE_HOME; input swipe 920 1200 210 1200 240' >/dev/null
    adb shell dumpsys SurfaceFlinger --timestats -clear >/dev/null
    bash work/e404-all-in-one/test-transitions.sh "$prefix-$attempt-gfx.log"
    file="$prefix-$attempt-sf.log"
    adb shell dumpsys SurfaceFlinger --timestats -dump > "$file"
    if rg -q '^refreshRateSwitches = 0$' "$file" &&
       rg -q '^120fps = ' "$file" &&
       ! rg -q '^60fps = ' "$file"; then
        printf 'accepted %s\n' "$attempt"
        accepted=$((accepted+1))
        if [ "$accepted" -eq "$record" ]; then exit 0; fi
    else
        printf 'excluded run %s due to refresh-mode mismatch\n' "$attempt"
    fi
done
printf '%s stable runs of requested %s\n' "$accepted" "$record"
