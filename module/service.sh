#!/system/bin/sh
# Magisk/KernelSU only run a file named service.sh. All engine logic lives in the
# native binary; this hands over to it after waiting for the boot to become usable.
MODDIR=${0%/*}
DATADIR=/data/adb/magic_v2ray
LOG=$DATADIR/boot.log

mkdir -p "$DATADIR" 2>/dev/null
log() { echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*" >>"$LOG" 2>/dev/null; }

# Keep the boot log small; keep one previous copy.
if [ -f "$LOG" ]; then
    SIZE=$(wc -c <"$LOG" 2>/dev/null)
    [ "${SIZE:-0}" -gt 131072 ] && mv -f "$LOG" "$LOG.1"
fi

# 1) /data/adb must be mounted and the helper executable present.
i=0
while [ $i -lt 90 ]; do
    [ -d /data/adb/modules ] && [ -x "$MODDIR/bin/xhuskydg_helper" ] && break
    sleep 1; i=$((i+1))
done
log "module dir ready after ${i}s"

# 2) Wait for boot completion (or a usable package manager). Some ROMs set
#    sys.boot_completed late; 240s is enough for normal devices and far less
#    than the old silent 600s wait.
i=0
while [ $i -lt 240 ]; do
    [ "$(getprop sys.boot_completed 2>/dev/null)" = "1" ] && break
    command -v pm >/dev/null 2>&1 && pm path android >/dev/null 2>&1 && break
    sleep 1; i=$((i+1))
done
log "boot ready after ${i}s (boot_completed=$(getprop sys.boot_completed 2>/dev/null))"

# 3) Wait for a default route: xray cannot build outbounds without one.
i=0
while [ $i -lt 120 ]; do
    ip route 2>/dev/null | grep -q '^default' && break
    sleep 1; i=$((i+1))
done
log "default route after ${i}s"

# An external-app session (magicv2ray://connect) ends at reboot: its proxy is gone,
# so restore the previously selected node's config instead of booting into a dead one.
if [ -f "$DATADIR/config.base.json" ]; then
    cp -f "$DATADIR/config.base.json" "$DATADIR/config.v2.json" 2>/dev/null && chmod 600 "$DATADIR/config.v2.json"
    rm -f "$DATADIR/config.base.json" "$DATADIR/excludelist.session.txt"
fi

# 4) Start the daemon. `service` forks and returns 0 once running; a non-zero
#    exit is retried instead of leaving the device with no engine until reboot.
n=0
while [ $n -lt 6 ]; do
    "$MODDIR/bin/xhuskydg_helper" service -m "$MODDIR" >>"$LOG" 2>&1
    RC=$?
    log "helper exited rc=$RC attempt=$((n+1))"
    [ $RC -eq 0 ] && break
    sleep 5
    n=$((n+1))
done
