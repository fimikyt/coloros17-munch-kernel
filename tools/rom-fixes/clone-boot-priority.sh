#!/system/bin/sh
# Let the owner UI get CPU time while clone Play Services batches are starting.
set -u
umask 077
moddir=${0%/*}
record="$moddir/clone-boot-priority.last.log"
[ "$(id -u)" = 0 ] || exit 1

for attempt in $(seq 1 180); do
    [ "$(getprop sys.user.0.ce_available)" = true ] && break
    sleep 1
done
[ "$(getprop sys.user.0.ce_available)" = true ] || exit 0

seen=$(mktemp "$moddir/.clone-boot.XXXXXX") || exit 1
: > "$record"
identity() { awk '{sub(/^.*\) /, ""); print $20}' "/proc/$1/stat" 2>/dev/null; }
nice_value() { ps -p "$1" -o NI= | tr -d ' '; }
restore() {
    while read -r pid start; do
        [ "$(identity "$pid")" = "$start" ] && [ "$(nice_value "$pid")" = 4 ] || continue
        /system/bin/renice -n -4 -p "$pid" >/dev/null 2>&1 || continue
        printf 'Restored clone priority for PID %s\n' "$pid" >> "$record"
    done < "$seen"
    rm -f "$seen"
}
trap restore EXIT
trap 'exit 1' HUP INT TERM

for attempt in $(seq 1 12); do
    ps -A -o UID,PID,NI,ARGS | awk '
        $1 ~ /^[0-9]+$/ && $3 == 0 && int($1 / 100000) >= 997 &&
        int($1 / 100000) <= 999 &&
        ($4 == "com.google.android.gms" || $4 == "com.google.android.gms.persistent" ||
         $4 == "com.google.android.gms.unstable") { print $2 }
    ' | while read -r pid; do
        start=$(identity "$pid")
        [ -n "$start" ] && [ "$(nice_value "$pid")" = 0 ] || continue
        printf '%s %s\n' "$pid" "$start" >> "$seen" || continue
        if /system/bin/renice -n 4 -p "$pid" >/dev/null 2>&1; then
            printf 'Reduced startup priority for clone Play Services PID %s\n' "$pid" >> "$record"
        fi
    done
    sleep 2
done
