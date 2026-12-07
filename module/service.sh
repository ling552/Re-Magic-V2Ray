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

# 4) Start the daemon. `service` forks and returns; its exit code alone says
#    nothing about whether the daemon is really there, so every attempt is
#    followed by a check for the control pipe it creates first thing.
RT=/mnt/runtime/magicv2ray
up() { [ -p "$RT/run/control.pipe" ]; }

UP=0
n=0
while [ $n -lt 6 ]; do
    "$MODDIR/bin/xhuskydg_helper" service -m "$MODDIR" >>"$LOG" 2>&1
    RC=$?
    log "helper exited rc=$RC attempt=$((n+1))"
    i=0
    while [ $i -lt 20 ]; do
        up && { UP=1; break; }
        sleep 1; i=$((i+1))
    done
    [ "$UP" = 1 ] && break
    # The daemon explains itself in service.log; without this the boot log only
    # says "no pipe" and leaves the cause unreadable.
    [ -f "$DATADIR/service.log" ] && tail -n 20 "$DATADIR/service.log" >>"$LOG" 2>/dev/null
    sleep 5
    n=$((n+1))
done

# 4b) The engine is not up: keep trying for ten minutes in the background, so a
#     boot that is still settling (tun, netd tables, carrier data) does not end
#     with a dead engine until the user opens the app. Detached: service.sh must
#     not hold the root manager's boot loop for that long.
if [ "$UP" != 1 ]; then
    log "no control pipe after start attempts; watchdog started"
    (
        k=0
        while [ $k -lt 30 ]; do
            if up; then log "watchdog: service is up"; break; fi
            if [ -x "$MODDIR/bin/xhuskydg_helper" ]; then
                "$MODDIR/bin/xhuskydg_helper" service -m "$MODDIR" >>"$LOG" 2>&1
                log "watchdog restart rc=$? attempt=$((k+1))"
            fi
            sleep 20
            k=$((k+1))
        done
        up || log "watchdog gave up: engine still down"
    ) </dev/null >/dev/null 2>&1 &
fi
log "start phase done (up=$UP)"
