#!/system/bin/sh
# Both callers already waited for the first unlock. A late PIN entry
# still needs a quiet window before package maintenance starts.
read -r uptime _ < /proc/uptime || exit 1
earliest=$((${uptime%%.*} + 40))
[ "$earliest" -ge 90 ] || earliest=90
for attempt in $(seq 1 60); do
    read -r uptime _ < /proc/uptime || exit 1
    if [ "${uptime%%.*}" -ge "$earliest" ] &&
        [ "$(getprop sys.user.0.ce_available)" = true ] &&
        awk '/^some / { split($2, a, "="); ready = (a[2] <= 15) } END { exit !ready }' /proc/pressure/cpu; then
        exit 0
    fi
    sleep 2
done
/system/bin/log -t MunchBoot 'Package maintenance deferred on this boot'
exit 1
