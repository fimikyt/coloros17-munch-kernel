#!/usr/bin/env bash
# Collect the same counters before and after flashing E404.
set -euo pipefail

if [ "$#" != 1 ]; then
    printf 'Usage: %s REPORT_PATH\n' "$0" >&2
    exit 2
fi

report=$1
temporary=$(mktemp -- "$report.XXXXXX")
trap 'rm -f -- "$temporary"' EXIT

adb shell "su -c 'sh -s'" > "$temporary" <<'DEVICE'
set -e
[ "$(id -u)" -eq 0 ]

show() {
    printf '\n[%s]\n' "$1"
    if [ -r "$1" ]; then
        cat "$1"
    else
        printf 'unavailable\n'
    fi
}

printf 'boot_completed %s\n' "$(getprop sys.boot_completed)"
for path in /proc/version /proc/uptime /proc/swaps /proc/sys/vm/swappiness \
    /proc/pressure/memory /proc/pressure/io \
    /sys/module/cpufreq_schedutil/parameters/munch_limit_iowait_boost \
    /sys/block/zram0/mm_stat /sys/block/zram0/bd_stat \
    /sys/block/zram0/backing_dev /proc/oplus_frame_boost/munch_timing \
    /proc/oplus_binder/munch_stats /proc/munch_cgroup2_freeze_stats; do
    show "$path"
done

for path in /sys/bus/platform/devices/*/munch_sleep_stats; do
    [ -r "$path" ] && show "$path"
done

printf '\n[EROFS mount statistics]\n'
grep 'with fstype erofs' /proc/self/mountstats || :
DEVICE

mv -- "$temporary" "$report"
