# SPDX-License-Identifier: GPL-2.0-only
FILENAME == ARGV[1] { old[$1] = $2; next }
{ now[$1] = $2 }
END {
    if (!("boottime_ms" in old) || !("monotonic_ms" in old) ||
        !("boottime_ms" in now) || !("monotonic_ms" in now)) {
        print "Suspend fraction unavailable: incomplete clock snapshot."
        exit
    }
    elapsed = now["boottime_ms"] - old["boottime_ms"]
    awake = now["monotonic_ms"] - old["monotonic_ms"]
    asleep = elapsed - awake
    if (elapsed <= 0 || awake < 0 || asleep < -2 || asleep > elapsed) {
        print "Suspend fraction unavailable: inconsistent clock samples."
        exit
    }
    if (asleep < 0) asleep = 0
    printf "Clock interval: %.3f s; suspended: %.3f s (%.2f%%); awake: %.3f s\n", elapsed / 1000, asleep / 1000, 100 * asleep / elapsed, awake / 1000
    print "This measures kernel suspend, not the deepest Qualcomm subsystem power state."
}
