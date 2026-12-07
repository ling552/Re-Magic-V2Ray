package com.seleneling.proxy;

import android.content.Context;
import android.util.Log;

/**
 * Root mode: the module in /data/adb/modules/magic_v2ray is installed by the root manager and
 * only by the root manager. This class therefore never writes into it.
 *
 * <p>It used to: the app carried its own copy of the payload and refreshed the module on every
 * launch. That made a flash pointless (the app overwrote what the zip had just put there), and
 * it hid the real problem: several invocations of `xhuskydg_helper service` raced each other and
 * each one wiped the runtime directory of the service that had just started, so the control pipe
 * the start command goes into belonged to nobody. The service now holds a lock, so a duplicate
 * start is a no-op, but the app still has no business rewriting the module.
 *
 * <p>What is left is a read-only check of the flashed module plus a bounded, single start of its
 * service. The payload layout it expects is the one customize.sh produces:
 * {service.sh, module.prop} bin/{xray, xhuskydg_helper, curl, geoip.dat, geosite.dat}.
 */
final class ModuleInstaller {

    private static final String TAG = "ModuleInstaller";

    static final String MODDIR = "/data/adb/modules/magic_v2ray";
    static final String DATADIR = "/data/adb/magic_v2ray";
    /** Runtime state of the root service (control pipe, log pipes); a plain directory, no extra mount. */
    static final String STUB_DIR = "/mnt/runtime/magicv2ray";
    /** Where builds before the move kept it. Only checked so an old service is still noticed. */
    static final String LEGACY_STUB_DIR = "/dev/sysctl_stubs";
    /** The control front-end: `<HELPER> proxy_control <verb>`. */
    static final String HELPER = MODDIR + "/bin/xhuskydg_helper";

    enum Status {OK, NO_ROOT, NO_MODULE, FAILED}

    static final class Outcome {
        final Status status;
        final String detail;      // why, in the user's words; empty when status == OK

        Outcome(Status s, String detail) {
            this.status = s;
            this.detail = detail;
        }
    }

    interface Progress {
        void step(int stringRes);
    }

    private ModuleInstaller() {
    }

    /**
     * Checks root, checks the flashed module, and makes sure its service is running.
     * Writes nothing into the module: a missing or incomplete module means "flash it", not
     * "install it from here".
     */
    static Outcome ensureReady(Context ctx, Progress progress) {
        RootShell.init(ctx);

        progress.step(R.string.setup_checking_root);
        if (!RootShell.hasRoot()) {
            return new Outcome(Status.NO_ROOT, "");
        }

        progress.step(R.string.setup_checking_module);
        RootShell.Result probe = RootShell.run(
                "M=" + RootShell.sq(MODDIR) + "\n"
                        + "if [ -s \"$M/module.prop\" ]; then\n"
                        + "  echo \"VER=$(sed -n 's/^version=//p' \"$M/module.prop\" | head -n 1 | tr -d '\\r')\"\n"
                        + "fi\n"
                        + "miss=''\n"
                        + "for f in bin/xray bin/xhuskydg_helper bin/curl bin/geoip.dat bin/geosite.dat service.sh module.prop; do\n"
                        + "  p=\"$M/$f\"\n"
                        + "  case \"$f\" in bin/xray|bin/xhuskydg_helper|bin/curl|service.sh) [ -x \"$p\" ] || miss=\"$miss $f\" ;;\n"
                        + "                *) [ -s \"$p\" ] || miss=\"$miss $f\" ;; esac\n"
                        + "done\n"
                        + "[ -n \"$miss\" ] && echo \"MISS=$miss\"\n"
                        + "{ [ -p " + STUB_DIR + "/run/control.pipe ] || [ -p " + LEGACY_STUB_DIR + "/run/control.pipe ]; } && echo SVC=1 || echo SVC=0\n",
                30_000);
        if (!probe.ok()) {
            return new Outcome(Status.FAILED, probe.err.trim());
        }

        String missing = "";
        String version = "";
        boolean serviceUp = false;
        for (String line : probe.out.split("\n")) {
            if (line.startsWith("MISS=")) missing = line.substring(5).trim();
            else if (line.startsWith("VER=")) version = line.substring(4).trim();
            else if (line.equals("SVC=1")) serviceUp = true;
        }

        if (!missing.isEmpty()) {
            Log.i(TAG, "module incomplete, missing:" + missing + " (version=" + version + ")");
            return new Outcome(Status.NO_MODULE, missing);
        }
        Log.i(TAG, "module " + version + " present, serviceUp=" + serviceUp);

        // busybox applets for the WebUI shell. Additive only (never xray / helper / curl), idempotent.
        NonRootEnv.installBusybox(ctx, new java.io.File(ctx.getApplicationInfo().nativeLibraryDir));

        if (!serviceUp) {
            progress.step(R.string.setup_starting);
            String why = startService(ctx);
            if (why != null) return new Outcome(Status.FAILED, why);
        }
        return new Outcome(Status.OK, "");
    }

    /** Boot receiver entry point: bring the service up when it is not running. */
    static void ensureServiceRunning(Context ctx) {
        RootShell.init(ctx);
        if (!RootShell.hasRoot()) return;
        if (!new java.io.File(MODDIR + "/bin/xhuskydg_helper").exists()) return;   // no module, nothing to start
        startService(ctx);
    }

    /**
     * Runs the module's own service.sh and waits for the control pipe. Returns null when the
     * service is up, else the tail of its logs (the daemon explains itself there).
     *
     * <p>The service holds a lock, so a second call - a quick double tap, the boot receiver, the
     * tile - returns "already running" and leaves the live instance alone. Waiting here is what
     * makes the first start after a reboot reliable: the old code returned after two seconds and
     * reported a failure that was really "not yet".
     */
    private static String startService(Context ctx) {
        RootShell.Result r = RootShell.run(
                "M=" + RootShell.sq(MODDIR) + "\n"
                        + "D=" + RootShell.sq(DATADIR) + "\n"
                        + "[ -p " + STUB_DIR + "/run/control.pipe ] && { echo UP; exit 0; }\n"
                        + "[ -x \"$M/service.sh\" ] || { echo NO_SCRIPT; exit 0; }\n"
                        + "( sh \"$M/service.sh\" </dev/null >/dev/null 2>&1 & )\n"
                        + "i=0\n"
                        + "while [ $i -lt 25 ]; do\n"
                        + "  [ -p " + STUB_DIR + "/run/control.pipe ] && { echo UP; exit 0; }\n"
                        + "  sleep 1; i=$((i+1))\n"
                        + "done\n"
                        + "echo DOWN\n"
                        + "echo '--- boot.log'; tail -n 6 \"$D/boot.log\" 2>/dev/null\n"
                        + "echo '--- service.log'; tail -n 6 \"$D/service.log\" 2>/dev/null\n"
                        + "exit 0\n",
                45_000);
        if (r.out.contains("UP")) return null;
        if (r.out.contains("NO_SCRIPT")) return ctx.getString(R.string.err_module_service_missing);
        String tail = r.out.replace("UP", "").replace("echo", "").trim();
        Log.w(TAG, "service did not come up: " + tail);
        return tail;
    }
}
