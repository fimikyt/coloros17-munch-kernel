#!/system/bin/sh
# KernelSU exposes a single Action. Cycle through the four profiles.
set -u
umask 077
MODDIR=${0%/*}
state=/data/adb/munch_e404_profiles
readahead=/sys/module/readahead/parameters/munch_dynamic_readahead
[ "$(id -u)" = 0 ] && [ -e /proc/oplus_freqreq_monitor/munch_policy ] || exit 1
[ -w "$readahead" ] || { echo 'E404 readahead control is unavailable.' >&2; exit 1; }
mkdir -p "$state" || exit 1
exec 9>"$state/lock" || exit 1
/system/bin/flock -n 0 <&9 || exit 1

capture() {
    settings --user 0 get secure oplus_customize_screen_refresh_rate
    settings --user 0 get system peak_refresh_rate
    settings --user 0 get system min_refresh_rate
    settings get global low_power
    settings --user 0 get secure Setting_AodEnable
    cat "$readahead"
}

setting() {
    if [ "$3" = null ]; then
        settings --user 0 delete "$1" "$2" >/dev/null
    else
        settings --user 0 put "$1" "$2" "$3"
    fi
}

apply() {
    {
        read -r screen && read -r peak && read -r minimum &&
            read -r saver && read -r aod && read -r prefetch
    } < "$1" || return 1
    case "$saver" in 0|1) ;; *) return 1 ;; esac
    setting system min_refresh_rate 0 &&
        setting secure oplus_customize_screen_refresh_rate "$screen" &&
        setting system peak_refresh_rate "$peak" &&
        setting system min_refresh_rate "$minimum" &&
        setting secure Setting_AodEnable "$aod" &&
        cmd power set-mode "$saver" >/dev/null &&
        [ "$(settings get global low_power)" = "$saver" ] &&
        kernel_prefetch "$prefetch"
}

kernel_prefetch() {
    case "$1" in Y|N) ;; *) return 1 ;; esac
    printf '%s\n' "$1" > "$readahead" && [ "$(cat "$readahead")" = "$1" ]
}

current=balanced
[ ! -r "$state/profile" ] || read -r current < "$state/profile"
if [ "${1:-}" = boot ]; then
    case "$current" in
        turbo) kernel_prefetch N ;;
        battery|deepsleep) kernel_prefetch Y ;;
    esac
    exit $?
fi
[ "$(cmd activity get-current-user)" = 0 ] || exit 1
[ "$(getprop sys.user.0.ce_available)" = true ] || exit 1
exec 8>"$MODDIR/e404-resync.lock" || exit 1
/system/bin/flock -n 0 <&8 || { echo 'Display setup is still running.' >&2; exit 1; }
if [ "$#" = 0 ]; then
    case "$current" in
        turbo) next=balanced ;;
        balanced) [ -e "$state/cycled" ] && next=battery || next=turbo ;;
        battery) next=deepsleep ;;
        *) next=turbo ;;
    esac
else
    next=$1
fi
case "$next" in turbo|balanced|battery|deepsleep|restore) ;; *) exit 2 ;; esac

capture > "$state/previous.tmp" || exit 1
trap 'rm -f "$state/previous.tmp" "$state/target.tmp"' EXIT
case "$current" in
    balanced)
        if [ "$next" != restore ] && [ "$next" != balanced ]; then
            cp "$state/previous.tmp" "$state/baseline" || exit 1
        fi ;;
esac
[ -s "$state/baseline" ] || {
    [ "$next" = balanced ] || [ "$next" = restore ] || exit 1
    printf '%s\n' 'Balanced'
    exit 0
}

aod=$(sed -n '5p' "$state/baseline")
case "$next" in
    turbo) printf '%s\n' 3 120.00001 120.00001 0 "$aod" N ;;
    battery) printf '%s\n' 2 60.000004 0.0 1 "$aod" Y ;;
    deepsleep) printf '%s\n' 2 60.000004 0.0 1 0 Y ;;
    balanced|restore) cat "$state/baseline" ;;
esac > "$state/target.tmp" || exit 1
if ! apply "$state/target.tmp"; then
    apply "$state/previous.tmp" || printf '%s\n' 'Could not restore previous settings.' >&2
    printf '%s\n' "Could not apply $next." >&2
    exit 1
fi
case "$next" in
    restore|balanced)
        rm -f "$state/baseline"
        [ "$next" != restore ] || rm -f "$state/profile" "$state/cycled"
        [ "$next" != balanced ] || printf '%s\n' balanced > "$state/profile" ;;
    *) printf '%s\n' "$next" > "$state/profile" && : > "$state/cycled" ;;
esac
printf '%s\n' "E404 profile: $next"
if [ "$next" = deepsleep ]; then
    printf '%s\n' 'AOD off. Android enters idle naturally with the screen off.'
fi
