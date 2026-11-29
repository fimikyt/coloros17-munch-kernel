#!/system/bin/sh
MODDIR=${0%/*}
[ -d /data/adb/modules/zygisk_lsposed ] &&
    [ ! -e /data/adb/modules/zygisk_lsposed/disable ] || exit 0
/system/bin/sh "$MODDIR/maintenance-ready.sh" || exit 0
pm path --user 0 org.munch.phonespecs >/dev/null 2>&1 && exit 0
if ! pm install -r --user 0 "$MODDIR/payload/Munch-ColorOS17-Phone-Specs.apk"; then
    log -p w -t MunchPhoneSpecs 'Could not install the Settings patch APK'
fi
