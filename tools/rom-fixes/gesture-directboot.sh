#!/system/bin/sh
# Hold only the ColorOS service that reads CE preferences before first unlock.
set -u
umask 077
pkg=com.oplus.gesture
service=com.oplus.gesture.server.ScreenOffGestureService
component="$pkg/$service"
state=/data/adb/munch_e404_gesture_restore
[ "$(id -u)" = 0 ] || exit 1
[ "$(getprop ro.system.build.fingerprint)" = 'qti/qssi/qssi:17/CP2A.260605.016/1791552332877:user/release-keys' ] || exit 0
exec 9>"$state.lock" || exit 1
/system/bin/flock -n 0 <&9 || exit 0

record() {
    printf '%s\n' "$1" >> "$state.log"
    /system/bin/log -t MunchDirectBoot "$1"
}
restore() {
    [ -r "$state" ] || return 0
    read -r previous < "$state" || return 1
    case "$previous" in default-state|enable) ;; *) return 1 ;; esac
    cmd package "$previous" --user 0 "$component" >/dev/null 2>&1 || return 1
    rm -f "$state"
    record 'Restored the ScreenOffGestureService component state'
}

if [ "${1:-}" = restore ]; then
    restore
    exit $?
fi

: > "$state.log"
record 'Waiting for the owner gesture component'
previous=
for attempt in $(seq 1 40); do
    if [ "$(getprop sys.user.0.ce_available)" = true ]; then
        restore
        exit $?
    fi
    if [ -r "$state" ]; then break; fi
    if [ "$(cmd package path --user 0 "$pkg" 2>/dev/null)" = 'package:/system_ext/app/OplusGestureUI/OplusGestureUI.apk' ]; then
        dump=$(dumpsys -t 5 package "$pkg" 2>/dev/null)
        previous=$(printf '%s\n' "$dump" | awk -v service="$service" '
            /^[[:space:]]*User [0-9]+:/ { owner = ($2 == "0:"); group = ""; if (owner) found=1 }
            owner && /enabledComponents:/ { group="enable" }
            owner && /disabledComponents:/ { group="disabled" }
            owner && $1 == service && group != "" { state=group }
            END { if (!found) exit 1; print state ? state : "default-state" }
        ')
        [ -z "$previous" ] || break
    fi
    sleep 1
done

if [ ! -e "$state" ]; then
    [ -n "$previous" ] || { record 'Gesture component state was unavailable'; exit 0; }
    [ "$previous" != disabled ] || exit 0
    if [ "$(getprop sys.user.0.ce_available)" = true ]; then exit 0; fi
    printf '%s\n' "$previous" > "$state.tmp" && mv -f "$state.tmp" "$state" || exit 1
    if ! cmd package disable --user 0 "$component" >> "$state.log" 2>&1; then
        restore
        exit 1
    fi
    record 'Deferred ScreenOffGestureService until owner unlock'
fi

trap restore EXIT
trap 'exit 1' HUP INT TERM
for attempt in $(seq 1 180); do
    if [ "$(getprop sys.user.0.ce_available)" = true ]; then
        restore && exit 0
    fi
    sleep 2
done
# A failed or unattended unlock must not leave the stock service disabled.
restore
