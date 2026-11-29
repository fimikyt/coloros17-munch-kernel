#!/usr/bin/env bash
set -euo pipefail

dir=$(cd -- "$(dirname -- "$0")" && pwd)
prefix=${1:?Specify an output prefix}
remote="/data/misc/perfetto-traces/munch-first-shade-$$.pftrace"
cleanup() {
    if [[ -s "$prefix.pftrace" ]]; then
        adb shell rm -f "$remote" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

if ! adb shell "su -c 'zcat /proc/config.gz | grep -qx CONFIG_EVENT_TRACING=y'"; then
    echo "This kernel cannot record Binder and scheduler trace events" >&2
    exit 1
fi
old_boot=$(adb shell cat /proc/sys/kernel/random/boot_id | tr -d '\r')
adb reboot
ready=false
for ((i=0; i<80; i++)); do
    if state=$(adb shell 'cat /proc/sys/kernel/random/boot_id; cmd activity get-started-user-state 0' 2>/dev/null) &&
       [[ "$state" != "$old_boot"* ]] && grep -q RUNNING_LOCKED <<<"$state"; then
        ready=true
        break
    fi
    sleep 1
done
if [[ "$ready" != true ]]; then
    echo "ADB did not report the first locked session after reboot" >&2
    exit 1
fi

sed 's/duration_ms: 22000/duration_ms: 50000/' "$dir/scheduling-binder.pbtxt" |
    adb shell "perfetto --background --txt -c - -o $remote"
adb shell '
  set -e
  printf "capture "; cat /proc/uptime
  for i in $(seq 1 65); do
      if [ "$(cmd activity get-started-user-state 0)" = RUNNING_UNLOCKED ] &&
         dumpsys -t 2 window policy | grep -q "showing=false"; then
          printf "shade "; cat /proc/uptime
          cmd display get-active-mode 0
          input swipe 540 5 540 1700 300
          sleep .5
          cmd statusbar collapse
          exit 0
      fi
      sleep .5
  done
  echo "No first unlock in trace window"
' > "$prefix-state.log"
for ((i=0; i<55; i++)); do
    adb shell pidof perfetto >/dev/null || break
    sleep 1
done
adb pull "$remote" "$prefix.pftrace.partial"
test -s "$prefix.pftrace.partial"
mv -f -- "$prefix.pftrace.partial" "$prefix.pftrace"
adb logcat -d -b events -s boot_progress_enable_screen wm_boot_animation_done wm_set_keyguard_shown > "$prefix-events.log"
adb logcat -d -s Looper MunchRefresh | awk '/MediaSeedlingBgThread|MunchRefresh/' > "$prefix-seedling.log"
