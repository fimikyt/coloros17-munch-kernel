#!/system/bin/sh
MODDIR=${0%/*}
/system/bin/sh "$MODDIR/maintenance-ready.sh" || exit 0
install_payload() {
    version=$(dumpsys package "$1" | awk '/^[[:space:]]*versionCode=/ {
        split($1, version, "="); print version[2]; exit
    }')
    case "$version" in
        ''|*[!0-9]*) ;;
        *)
            [ "$version" -le "$3" ] || return 0
            if [ "$version" -eq "$3" ]; then
                [ "$1" = org.munch.dolby36 ] || return 0
                installed=$(pm path --user 0 "$1" | sed -n '1s/^package://p')
                if [ -f "$installed" ] && cmp -s "$installed" "$MODDIR/payload/$2"; then
                    return 0
                fi
            fi ;;
    esac
    if ! pm install -r --user 0 "$MODDIR/payload/$2"; then
        log -p w -t MunchAllInOne "Could not install $1"
    fi
}
[ -d /data/adb/modules/zygisk_lsposed ] &&
    [ ! -e /data/adb/modules/zygisk_lsposed/disable ] || exit 0
install_payload org.munch.phonespecs Munch-ColorOS17-Phone-Specs.apk 2
install_payload org.munch.qstorch Munch-QS-Torch-Native-1.2.1.apk 7

install_payload org.munch.sleepfix Munch-Fingerprint-Sleep-Fix-1.2-TEST.apk 3
