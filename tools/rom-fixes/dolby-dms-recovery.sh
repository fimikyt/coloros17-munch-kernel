#!/system/bin/sh
MODDIR=${0%/*}
service=dms-v36-hal-2-0
hz=$(getconf CLK_TCK) || exit 1
case "$hz" in ''|*[!0-9]*|0) exit 1 ;; esac
umask 077
exec 9>/dev/.munch-dms-recovery.lock || exit 1
flock -n 0 <&9 || exit 0

sample() {
    pid=$(getprop "init.svc_debug_pid.$service")
    case "$pid" in ''|*[!0-9]*|0) return 1 ;; esac
    IFS= read -r stat < "/proc/$pid/stat" || return 1
    set -- ${stat##*) }
    [ "$#" -ge 20 ] || return 1
    identity=$pid:${20}
    ticks=$((${12} + ${13}))
    IFS=' ' read -r uptime rest < /proc/uptime || return 1
    now=${uptime%%.*}
}

hits=0
last_restart=-600
previous=
while [ ! -f "$MODDIR/disable" ] && [ ! -f "$MODDIR/remove" ]; do
    if sample 2>/dev/null; then
        elapsed=$((now - ${previous_time:-0}))
        if [ "$identity" = "$previous" ] && [ "$elapsed" -ge 10 ] &&
            [ "$ticks" -ge "$((previous_ticks + hz * elapsed * 85 / 100))" ]; then
            hits=$((hits + 1))
        else
            hits=0
        fi
        previous=$identity previous_ticks=$ticks previous_time=$now
        if [ "$hits" -ge 2 ] && [ "$((now - last_restart))" -ge 600 ]; then
            audio=$(dumpsys -t 3 audio 2>/dev/null) || audio=
            if printf '%s\n' "$audio" | grep -q 'Actual mode = MODE_NORMAL' &&
                printf '%s\n' "$audio" | grep -q '^  players:' &&
                ! printf '%s\n' "$audio" | grep -qiE 'AudioPlaybackConfiguration.*state:[[:space:]]*started'; then
                if sample 2>/dev/null && [ "$identity" = "$previous" ]; then
                    last_restart=$now
                    if setprop ctl.restart "$service"; then
                        log -t MunchDolby 'Restarted DMS after sustained CPU use while audio was idle'
                    fi
                    hits=0
                    previous=
                fi
            fi
        fi
    else
        hits=0
        previous=
    fi
    sleep 15
done
