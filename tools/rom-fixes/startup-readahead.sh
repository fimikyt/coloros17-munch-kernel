#!/system/bin/sh
# The E404 hook reduces speculative ondemand reads only for cached tasks under pressure.
set -u
moddir=${0%/*}
node=/sys/module/readahead/parameters/munch_dynamic_readahead
profile=/data/adb/munch_e404_profiles/profile
[ -w "$node" ] && [ "$(cat "$node")" = N ] || exit 0
current_profile() { cat "$profile" 2>/dev/null || printf 'balanced\n'; }

for attempt in $(seq 1 150); do
    [ "$(getprop sys.user.0.ce_available)" = true ] && break
    sleep 1
done
[ "$(getprop sys.user.0.ce_available)" = true ] || exit 0
[ "$(current_profile)" = balanced ] || exit 0
[ "$(cat "$node")" = N ] || exit 0

log_state() {
    printf '%s\n' "$1" >> "$moddir/startup-readahead.last.log"
    /system/bin/log -t MunchBootIO "$1"
}
restore() {
    [ "$(current_profile)" = balanced ] && [ "$(cat "$node")" = Y ] || return 0
    if printf 'N\n' > "$node"; then log_state 'Restored normal readahead'; fi
}
: > "$moddir/startup-readahead.last.log"
trap restore EXIT
trap 'exit 1' HUP INT TERM
printf 'Y\n' > "$node" && [ "$(cat "$node")" = Y ] || exit 1
log_state 'Enabled pressure-aware cached-app readahead after unlock'
sleep 35
