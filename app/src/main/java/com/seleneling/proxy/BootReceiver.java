package com.seleneling.proxy;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.net.VpnService;
import android.os.Build;

/**
 * Brings the engine back after a reboot / app update.
 *
 * Root mode: Magisk's service.sh normally starts the daemon, but on some ROMs the
 * late_start service runs before /data/adb and the network are usable. This receiver
 * re-checks the control pipe a few seconds after BOOT_COMPLETED and starts the
 * module service if it is not there.
 *
 * Non-root mode: Android only starts a VpnService by itself when "Always-on VPN"
 * was enabled. When the user has already granted VPN consent and has a saved
 * config, start it here so a reboot does not leave the device unprotected.
 */
public class BootReceiver extends BroadcastReceiver {
    private static final String ACTION_QUICKBOOT = "android.intent.action.QUICKBOOT_POWERON";

    @Override
    public void onReceive(Context context, Intent intent) {
        final String action = intent == null ? null : intent.getAction();
        if (action == null) return;
        if (!Intent.ACTION_BOOT_COMPLETED.equals(action)
                && !Intent.ACTION_MY_PACKAGE_REPLACED.equals(action)
                && !ACTION_QUICKBOOT.equals(action)) {
            return;
        }
        final Context app = context.getApplicationContext();
        final String mode = RunMode.get(app);
        if (RunMode.NONROOT.equals(mode)) {
            startVpnIfPossible(app);
            return;
        }
        if (RunMode.ROOT.equals(mode)) {
            final PendingResult pending = goAsync();
            new Thread(() -> {
                try {
                    // Let PackageManager / /data/adb settle before touching the module.
                    Thread.sleep(4000);
                    RootShell.init(app);
                    if (RootShell.hasRoot()) ModuleInstaller.ensureServiceRunning(app);
                } catch (Throwable ignored) {
                } finally {
                    pending.finish();
                }
            }, "mv-boot-root").start();
        }
    }

    /** Non-root: only start when consent is already granted and a config exists. */
    private static void startVpnIfPossible(Context app) {
        try {
            if (!NonRootEnv.configReady(app)) return;
            if (VpnService.prepare(app) != null) return;   // consent missing: never prompt from boot
            Intent svc = new Intent(app, MagicVpnService.class);
            svc.setAction("android.net.VpnService");       // same path as system Always-on
            if (Build.VERSION.SDK_INT >= 26) app.startForegroundService(svc);
            else app.startService(svc);
        } catch (Throwable ignored) {
            // A boot-time failure must never crash the app process.
        }
    }
}
