#!/system/bin/sh
set -eu
umask 077

MODDIR=${0%/*}
state=${MUNCH_BATTERY_DIAG_STATE:-/data/adb/munch_battery_sleep_diag}
mkdir -p "$state"
exec 9>"$state/lock"
flock -n 0 <&9 || { echo 'Another measurement is in progress.'; exit 1; }
scratch=$(mktemp -d "$state/snapshot.XXXXXX")
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

read_value() {
    if [ -r "$1" ]; then cat "$1" 2>/dev/null || echo unavailable
    else echo unavailable
    fi
}

snapshot() {
    dest=$1
    date +%s > "$dest/epoch"
    if [ -x "$MODDIR/bin/munch-sleep-clocks" ]; then
        "$MODDIR/bin/munch-sleep-clocks" > "$dest/clocks" || :
    fi
    {
        for path in /proc/meminfo /proc/pressure/memory /proc/pressure/io; do
            echo "$path"
            read_value "$path"
        done
    } > "$dest/memory"
    {
        for path in /sys/bus/platform/devices/*/munch_sleep_stats; do
            [ -r "$path" ] || continue
            echo "$path"
            cat "$path"
        done
    } > "$dest/smp2p"
    cat /proc/sys/kernel/random/boot_id > "$dest/boot"
    {
        for key in capacity charge_counter charge_full current_now voltage_now temp status; do
            printf '%s %s\n' "$key" "$(read_value "/sys/class/power_supply/battery/$key")"
        done
        printf 'usb_online %s\n' "$(read_value /sys/class/power_supply/usb/online)"
        for key in success fail last_failed_dev last_failed_step; do
            printf 'suspend_%s %s\n' "$key" "$(read_value "/sys/power/suspend_stats/$key")"
        done
    } > "$dest/values"
    {
        for source in /sys/class/wakeup/wakeup*; do
            [ -r "$source/name" ] || continue
            id=$(realpath "$source" 2>/dev/null) || continue
            printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$(read_value "$source/name")" \
                "$(read_value "$source/wakeup_count")" \
                "$(read_value "$source/prevent_suspend_time_ms")" \
                "$(read_value "$source/total_time_ms")" \
                "$(read_value "$source/event_count")"
        done
    } > "$dest/wakeup"
    read_value /sys/power/rpmh_stats/subsystem_sleep > "$dest/subsystems"
    read_value /sys/kernel/wakeup_reasons/last_resume_reason > "$dest/resume"
    dumpsys -t 15 batterystats 2>/dev/null | awk '
        /^[[:space:]]*Time on battery/ ||
        /Screen (off|on) discharge:|Kernel Wake lock|Total partial wakelock time/ { print }
        /Wake lock .*partial/ && count++ < 100 { print }
    ' > "$dest/android"
}

snapshot "$scratch"
if [ ! -d "$state/start" ]; then
    mv "$scratch" "$state/start"
    echo 'Baseline saved. Use your phone normally or leave it unplugged overnight.'
    echo 'Run Action again to save the report.'
    exit 0
fi

old="$state/start"
report="$state/report-$(cat "$scratch/epoch").txt"
{
    printf 'Battery and sleep measurement\nElapsed seconds: %s\n' \
        "$(($(cat "$scratch/epoch") - $(cat "$old/epoch")))"
    echo 'Before:'
    cat "$old/values"
    echo 'After:'
    cat "$scratch/values"
    if cmp -s "$old/boot" "$scratch/boot"; then
        if [ -s "$old/clocks" ] && [ -s "$scratch/clocks" ]; then
            awk -f "$MODDIR/report-clocks.awk" "$old/clocks" "$scratch/clocks"
        else
            echo 'Suspend fraction unavailable: this baseline has no clock snapshot.'
        fi
        echo 'Wake source deltas (prevent-suspend ms, wakeups, total-active ms, events, source):' 
        awk -F '\t' '
            function numeric(s) { return s ~ /^[0-9]+$/ }
            FILENAME == ARGV[1] {
                if (numeric($3) && numeric($4) && numeric($5)) {
                    wakes[$1] = $3; prevent[$1] = $4; active[$1] = $5
                    if (numeric($6)) events[$1] = $6
                }
                next
            }
            ($1 in wakes) && numeric($3) && numeric($4) && numeric($5) &&
            $3 >= wakes[$1] && $4 >= prevent[$1] && $5 >= active[$1] {
                w = $3 - wakes[$1]; p = $4 - prevent[$1]; a = $5 - active[$1]
                e = "unavailable"
                if (($1 in events) && numeric($6) && $6 >= events[$1]) e = sprintf("%.0f", $6 - events[$1])
                if (w || p || a || (e != "unavailable" && e > 0))
                    printf "%.0f\t%.0f\t%.0f\t%s\t%s\n", p, w, a, e, $2
            }
        ' "$old/wakeup" "$scratch/wakeup" | sort -k1,1nr -k2,2nr -k3,3nr
        if [ -s "$old/subsystems" ] && grep -q '^subsystem ' "$old/subsystems" &&
            grep -q '^subsystem ' "$scratch/subsystems"; then
            echo 'Qualcomm subsystem sleep deltas (entries, asleep ms):'
            awk '
                FNR == 1 { next }
                FILENAME == ARGV[1] { count[$1] = $2; duration[$1] = $3; next }
                ($1 in count) && $2 >= count[$1] && $3 >= duration[$1] {
                    printf "%s %.0f %.0f\n", $1, $2 - count[$1], $3 - duration[$1]
                }
            ' "$old/subsystems" "$scratch/subsystems"
        fi
    else
        echo 'Phone rebooted during this window. Wake source deltas are unavailable.'
    fi
    echo 'Memory/pressure before:'
    [ ! -f "$old/memory" ] || cat "$old/memory"
    echo 'Memory/pressure after:'
    cat "$scratch/memory"
    echo 'SMP2P counters before:'
    [ ! -f "$old/smp2p" ] || cat "$old/smp2p"
    echo 'SMP2P counters after:'
    cat "$scratch/smp2p"
    echo 'Last resume reason:' 
    cat "$scratch/resume"
    echo 'Android cumulative counters before:'
    cat "$old/android"
    echo 'Android cumulative counters after:'
    cat "$scratch/android"
} > "$scratch/report"
mv "$scratch/report" "$report"
rm -rf "$old"
echo "Report saved: $report"
sed -n '1,32p' "$report"
