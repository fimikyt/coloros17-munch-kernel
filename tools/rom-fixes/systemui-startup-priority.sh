#!/system/bin/sh
# Give the main SystemUI thread a short head start after first unlock.
set -u
umask 077
moddir=${0%/*}
[ "$(id -u)" = 0 ] && [ -e /proc/oplus_frame_boost/munch_timing ] || exit 0

record() {
    printf '%s\n' "$1" >> "$moddir/systemui-priority.last.log"
    /system/bin/log -t MunchBootUI "$1"
}
nice_value() { ps -p "$pid" -o NI= | tr -d ' '; }
identity() { awk '{sub(/^.*\) /, ""); print $20}' "/proc/$pid/stat" 2>/dev/null; }

for attempt in $(seq 1 180); do
    [ "$(getprop sys.user.0.ce_available)" = true ] && break
    sleep 1
done
[ "$(getprop sys.user.0.ce_available)" = true ] || exit 0
[ "$(settings get global low_power 2>/dev/null)" = 0 ] || exit 0
for attempt in $(seq 1 8); do
    pid=$(pidof com.android.systemui)
    case "$pid" in ''|*[!0-9]*) ;; *) [ "$(nice_value)" != 0 ] || break ;; esac
    sleep 1
done
case "$pid" in ''|*[!0-9]*) exit 0 ;; esac
start=$(identity)
[ -n "$start" ] && [ "$(nice_value)" = 0 ] || exit 0

restore() {
    [ "$(identity)" = "$start" ] && [ "$(nice_value)" = -4 ] || return 0
    if /system/bin/renice -n 4 -p "$pid" >/dev/null 2>&1 && [ "$(nice_value)" = 0 ]; then
        record 'Restored the normal SystemUI priority'
    else
        record 'Could not restore the SystemUI priority'
        return 1
    fi
}

: > "$moddir/systemui-priority.last.log"
trap restore EXIT
trap 'exit 1' HUP INT TERM
/system/bin/renice -n -4 -p "$pid" >/dev/null 2>&1 && [ "$(nice_value)" = -4 ] || exit 0
record 'SystemUI main thread prioritized after first unlock'
sleep 20
