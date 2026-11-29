#!/system/bin/sh
MODDIR=${0%/*}
timing=/proc/oplus_frame_boost/munch_timing
pending="$MODDIR/e404-peak.pending"
applied="$MODDIR/e404-resync.boot"
temporary=60.000004
umask 077

peak() { settings --user 0 get system peak_refresh_rate; }
min_rate() { settings --user 0 get system min_refresh_rate; }
high_selected() { [ "$(settings --user 0 get secure oplus_customize_screen_refresh_rate)" = 3 ]; }
active_rate() { cmd display get-active-mode 0 | sed -n 's/^.*Refresh Rate: \([0-9.]*\) Hz$/\1/p'; }
log_refresh() {
    printf '%s\n' "$1" >> "$MODDIR/e404-resync.last.log"
    /system/bin/log -t MunchRefresh "$1"
}

restore_peak() {
    [ -r "$pending" ] || return 0
    read -r saved_peak saved_min < "$pending" || return 1
    case "$saved_peak" in 120|120.0|120.00001) ;; *) return 1 ;; esac
    if high_selected; then
        if [ "$(peak)" = "$temporary" ]; then
            settings --user 0 put system peak_refresh_rate "$saved_peak" &&
                [ "$(peak)" = "$saved_peak" ] || return 1
        fi
        case "$saved_min" in
            120|120.0|120.00001)
                case "$(min_rate)" in
                    0|0.0)
                        settings --user 0 put system min_refresh_rate "$saved_min" &&
                            [ "$(min_rate)" = "$saved_min" ] || return 1 ;;
                esac ;;
        esac
    fi
    rm -f "$pending"
}

[ -e "$timing" ] || exit 0
boot_id=$(cat /proc/sys/kernel/random/boot_id) || exit 1
exec 9>"$MODDIR/e404-resync.lock" || exit 1
/system/bin/flock -n 0 <&9 || exit 0
[ "$(cat "$applied" 2>/dev/null)" != "$boot_id" ] || [ -e "$pending" ] || exit 0
: > "$MODDIR/e404-resync.last.log"
log_refresh 'E404: waiting for boot animation to stop and High display mode'
ready=false
for attempt in $(seq 1 180); do
    if [ "$(getprop init.svc.bootanim)" = stopped ] &&
        [ "$(cmd activity get-current-user)" = 0 ]; then
        restore_peak || exit 1
        mode=$(settings --user 0 get secure oplus_customize_screen_refresh_rate)
        low_power=$(settings get global low_power)
        case "$mode:$low_power" in
            3:0) ;;
            [012]:0|[0-3]:1)
                if [ "$(getprop sys.user.0.ce_available)" = true ]; then
                    log_refresh 'E404: High mode inactive or battery saver enabled'
                    exit 0
                fi
                sleep 2; continue ;;
            *) sleep 2; continue ;;
        esac
        original=$(peak)
        case "$original" in
            120|120.0|120.00001)
                if dumpsys -t 2 display | grep -E '^[[:space:]]*mScreenState=ON$' >/dev/null; then
                    case "$(active_rate)" in
                        60.00|120.00)
                            ready=true
                            break ;;
                    esac
                fi
                ;;
        esac
    fi
    sleep 2
done
[ "$ready" = true ] || { log_refresh 'E404: timed out waiting for screen-on High mode'; exit 0; }

resync_once() {
    original_min=$(min_rate)
    printf '%s %s\n' "$original" "$original_min" > "$pending.tmp" &&
        mv -f "$pending.tmp" "$pending" || return 1
    trap restore_peak EXIT
    trap 'exit 1' HUP INT TERM
    case "$original_min" in
        120|120.0|120.00001)
            settings --user 0 put system min_refresh_rate 0.0 || return 1 ;;
    esac
    settings --user 0 put system peak_refresh_rate "$temporary" || return 1
    reached_low=false
    for attempt in $(seq 1 15); do
        if [ "$(active_rate)" = 60.00 ]; then reached_low=true; break; fi
        sleep 0.2
    done
    restore_peak || return 1
    trap - EXIT

    for attempt in $(seq 1 15); do
        if [ "$(active_rate)" = 120.00 ]; then
            [ "$reached_low" = true ] ||
                { log_refresh 'E404: restored High cap, but 60 Hz was not observed'; return 1; }
            printf '%s\n' "$boot_id" > "$applied" || return 1
            if [ "$(getprop sys.user.0.ce_available)" = true ]; then
                log_refresh 'E404: confirmed 60 → 120 Hz after unlock'
            else
                log_refresh 'E404: confirmed 60 → 120 Hz before first unlock'
            fi
            return 0
        fi
        sleep 0.2
    done
    /system/bin/log -p w -t MunchRefresh 'E404: restored the High cap but could not confirm 120 Hz'
    return 1
}

for retry in 1 2 3; do
    high_selected && [ "$(settings get global low_power)" = 0 ] || exit 0
    [ "$(peak)" = "$original" ] || exit 1
    if resync_once; then
        exit 0
    fi
    restore_peak || exit 1
    trap - EXIT
    log_refresh "E404: resync attempt $retry did not complete"
    sleep 2
done
exit 1
