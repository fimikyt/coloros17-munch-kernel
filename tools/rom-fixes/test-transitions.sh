#!/usr/bin/env bash
set -euo pipefail
adb get-state >/dev/null
[[ $(adb shell getprop sys.user.0.ce_available | tr -d '\r') == true ]]
report=${1:?Specify an output log file}
{
    adb shell 'uptime; cmd display get-active-mode 0; cat /proc/pressure/cpu'
    adb shell '
        dumpsys gfxinfo com.android.systemui reset >/dev/null
        dumpsys gfxinfo com.android.launcher reset >/dev/null
        dumpsys gfxinfo com.android.settings reset >/dev/null
        input keyevent KEYCODE_HOME
        for run in 1 2 3 4 5; do
            am start -a android.settings.SETTINGS
            sleep 0.15
            input keyevent KEYCODE_HOME
            sleep 0.15
            input keyevent KEYCODE_APP_SWITCH
            sleep 0.2
            input keyevent KEYCODE_HOME
        done
    '
    for app in com.android.systemui com.android.launcher com.android.settings; do
        adb shell dumpsys gfxinfo "$app" framestats
    done
    adb shell 'dumpsys -t 3 SurfaceFlinger' |
        awk '/renderRate=|activeMode=|missed frame count/ {print}'
} > "$report" 2>&1
