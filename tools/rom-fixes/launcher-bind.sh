
launcher_bind() (
    src="$MODDIR/Lean/OplusLauncher.apk"
    dst=/system_ext/priv-app/OplusLauncher/OplusLauncher.apk
    [ -f "$src" ] && [ -f "$dst" ] || exit 0

    # Keep the standalone launcher module in control if it is enabled.
    standalone=/data/adb/modules/LauncherColorOSiOS
    if [ -f "$standalone/Lean/OplusLauncher.apk" ] &&
        [ ! -e "$standalone/disable" ] && [ ! -e "$standalone/remove" ]; then
        exit 0
    fi
    awk -v path="$dst" '$5 == path { found = 1 } END { exit !found }' \
        /proc/self/mountinfo && exit 0

    if chmod 0644 "$src" && chcon u:object_r:system_file:s0 "$src" &&
        mount --bind "$src" "$dst"; then
        log -t MunchLauncher 'Mounted the bundled Zuyqa/Lean launcher'
    else
        log -p w -t MunchLauncher 'Could not mount the bundled launcher'
    fi
)
launcher_bind
