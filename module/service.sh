#!/system/bin/sh
# Magisk/KernelSU/APatch run this file at boot. All engine logic lives in the native
# binary; this hands over to it and then gets out of the way.
#
# It used to wait here - up to 90s for the module dir, 240s for sys.boot_completed,
# 120s for a default route - before it forked the daemon. On a device that publishes
# the route late, or whose boot broadcast lands after the app is already open, the
# control pipe did not exist yet, so every "start" from the app could only fail, and
# each of those failures started another copy of this script. The daemon does its own
# waiting in its boot thread (boot_completed, netd's rt_tables, /dev/net/tun, the
# resume retries), where nobody has to block on it.
MODDIR=${0%/*}
DATADIR=/data/adb/magic_v2ray
RT=/mnt/runtime/magicv2ray
LOG=$DATADIR/boot.log

mkdir -p "$DATADIR" 2>/dev/null
log() { echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*" >>"$LOG" 2>/dev/null; }

# Keep the boot log small; keep one previous copy.
if [ -f "$LOG" ]; then
    SIZE=$(wc -c <"$LOG" 2>/dev/null)
    [ "${SIZE:-0}" -gt 131072 ] && mv -f "$LOG" "$LOG.1"
fi

# 1) /data/adb must be mounted and the helper executable present. Short: at boot this
#    is usually already true, and the app's own start path does not wait on this.
i=0
while [ $i -lt 30 ]; do
    [ -d /data/adb/modules ] && [ -x "$MODDIR/bin/xhuskydg_helper" ] && break
    sleep 1; i=$((i+1))
done
log "module dir ready after ${i}s"

# An external-app session (magicv2ray://connect) ends at reboot: its proxy is gone,
# so restore the previously selected node's config instead of booting into a dead one.
if [ -f "$DATADIR/config.base.json" ]; then
    cp -f "$DATADIR/config.base.json" "$DATADIR/config.v2.json" 2>/dev/null && chmod 600 "$DATADIR/config.v2.json"
    rm -f "$DATADIR/config.base.json" "$DATADIR/excludelist.session.txt"
fi

# 2) Start the daemon and wait, bounded, for the control pipe it creates first thing.
#    The helper refuses a second instance (a lock on $DATADIR/service.lock), so a
#    duplicate start here - or from the app at the same moment - is harmless: it
#    returns "already running" instead of wiping the live runtime directory.
up() { [ -p "$RT/run/control.pipe" ]; }

UP=0
n=0
while [ $n -lt 5 ]; do
    up && { UP=1; break; }
    "$MODDIR/bin/xhuskydg_helper" service -m "$MODDIR" >>"$LOG" 2>&1
    log "helper attempt $((n+1)) rc=$?"
    i=0
    while [ $i -lt 10 ]; do
        up && { UP=1; break; }
        sleep 1; i=$((i+1))
    done
    [ "$UP" = 1 ] && break
    # The daemon explains itself in service.log; without this the boot log only
    # says "no pipe" and leaves the cause unreadable.
    [ -f "$DATADIR/service.log" ] && tail -n 20 "$DATADIR/service.log" >>"$LOG" 2>/dev/null
    n=$((n+1))
done
log "start phase done (up=$UP attempts=$n)"
