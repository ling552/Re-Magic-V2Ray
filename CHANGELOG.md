# Re Magic V2Ray v6.2.0 Release Notes

## Look

- **The "Image overlay" slider now changes the picture.** The wallpaper scrim and the film-grain layer both painted on `body::after`, and the grain rule dimmed that pseudo-element to `opacity: .035`. The scrim inherited the dimming, so 35% reached the screen as 1.2% and 80% as 2.8%: moving the slider did nothing you could see, and a wallpaper stayed glaring while the text on it lost contrast. The scrim owns the layer outright now.
- **The app bar no longer sits off-centre on a wallpaper.** `html.has-bg header` pulled itself 16 px left with negative margins, but `header { max-width: 100% }` kept it card-wide, so the bar was dragged out of the middle — 2 px on the left, 34 px on the right — on every page as long as a wallpaper was set. That is the "drifted" layout that survived killing the app and rebooting the phone, because the wallpaper is a saved setting. Margins and width now agree, so the bleed is symmetric.

## Updates

- **Flashing the module updates the app too.** `customize.sh` ran `pm install -r` and never looked at the answer, so a refused install was indistinguishable from a successful flash, and a running app kept its old classes in memory even when the install worked. The script now stops the app first, installs with `-r -d --user 0` (data kept), falls back to `cmd package install` when `pm` refuses, reads the version code back, and says which of those happened. If the zip carries the build that is already installed, it says so instead of pretending.
- **The in-app update can download again.** The app is a proxy, and its own sockets went out directly: on a network where GitHub is blocked the browser could fetch an update the app never could, and a 67 MB APK that stalled was thrown away and started from zero. Downloads now go through the engine's loopback SOCKS inbound while it is running (direct as the second route), resume from the part file with `Range`, survive a 60 s read timeout, and keep the partial file so the next mirror continues where the last one stopped.

# Re Magic V2Ray v6.1.0 Release Notes

## Header

- **The buttons dock after a short swipe on a long page.** Their travel used to be tied to the whole document: on a page with an hour of content you had to scroll to the very bottom before the pair came home, which no thumb does. The dock distance now comes from the travel the bar actually makes (1.6× the height it gives up, at least 120 dp), so a short page keeps the old rule — the pair arrives exactly when the page reaches its bottom — and a long one comes home on one swipe.
- **Away from the home page the pair is already docked.** Those tabs open on their own content, and a full-width button row ate the top of it. Their position no longer depends on whether anything was scrolled, and switching back to the home page re-reads that page's own scroll position.

## Root mode

- **The module is installed by flashing it, not by the app.** In root mode the app no longer writes the module into `/data/adb/modules` itself; flashing the APK (renamed `.zip`) in Magisk, KernelSU or APatch is the one path that installs it. Everything else that needs root is unchanged: the engine, iptables, the control pipe, the boot start.
- **One service per device.** `xhuskydg_helper service` wiped its runtime directory at the top of every invocation, so a second caller unlinked the control pipe of the daemon that had just come up: the live process kept its fd, but every later `proxy_control start` opened a FIFO nobody read, and the engine stayed down however often it was asked. The daemon now takes an exclusive `flock` and a duplicate exits without touching the live runtime directory.
- **The boot start no longer waits six minutes** for `sys.boot_completed` before doing anything, and a failed start leaves a watchdog behind instead of a silent log line.

## Builds

- **Releases are built and signed by GitHub Actions.** Pushing a `v*` tag runs `.github/workflows/release.yml`: JDK 17, Gradle 8.9, Go 1.27, NDK 23.1.7779620, SDK 35, the keystore from the repository's Actions secrets. The job verifies that every APK carries the release certificate (not the debug key) and publishes the checksums with the build, so a locally built, differently signed APK cannot be mistaken for a release.

# Re Magic V2Ray v6.0 Release Notes

## Security

- **Xray binary verification.** The SHA-256 of each architecture's `xray` binary is now embedded in the helper. The service, `openxtun` and `vpnrun` refuse to start a binary that does not match, and the APK contents are verified at build time. A tampered or replaced core now fails closed instead of running.

## New

- **Per-user app exclusions.** The Exclude apps tab now finds apps in every Android user: work profiles, Samsung Secure Folder, Xiaomi / Redmi Dual apps and other cloned users. Each app instance is its own row (for example `com.termux` and `com.termux - Island (10)`), so you can search, filter and exclude it independently of its copies. A filter bar lets you show the owner or a single user. Exclusion rules are applied and monitored per instance, each with its own UID, and follow installs and removals as they happen.
- **Per-user process routing rules.** The `process` field of a routing rule accepts `package@user` (for example `com.termux@10`), and the process picker lists each app instance by Android user. An instance resolves to its own UID (`user × 100000 + appId`). UIDs of clone-only apps found by the exclusion picker are remembered for later.
- **Configurable DNS for outbound domains.** A new DNS setting controls how the domain of an outbound server (a node, a chain hop) is resolved, defaulting to the device's local resolver. It is used when generating configs and for system-DNS lookups, and the DNS modal is translated. The upstream queries are routed directly, by inbound tag, so they never loop through the tunnel.
- **Automatic DNS refresh on network change.** Pinned DNS and gateway addresses are re-resolved when connectivity changes, in both root and VPN modes. They are also refreshed before Xray starts (boot, tile and control-app starts). Existing pins are kept when no system resolver is available.
- **Xray restarts after network handovers**, for example Wi-Fi to mobile data, even when the DNS pins and addresses did not change. Periodic signature checks catch changes that were missed.
- **External API level 4.**
  - **Custom outbounds.** `overrides.routing.outbounds` lets an external session define its own outbounds (node URIs, `freedom://localhost` or a `chain://` of nodes) for its routing rules. They live in their own namespace, are never saved and disappear when the session ends. Server addresses and credentials stay out of the session log, and the confirmation dialog repeats the plaintext warning for each one.
  - **DNS override.** `overrides.traffic.dnsOutboundDomain` sets the DNS servers for outbound domains for the session only.
  - `getInfo` advertises the new `custom_outbounds` and `dns_outbound_domain` features.

## Improvements

- **Compatible with netd.** The proxy now uses a dedicated mark bit with masked updates and rules, so the mark bits Android's netd already sets are left intact.
- The default DNS-over-HTTPS endpoints use Cloudflare and Google hostnames instead of IP-based URLs, and both are included in the default outbound DNS domain setting.
- `dnsParallelQuery` is now disabled by default.
- DNS refresh and Xray restart events (network change, config refresh, standby, restart, failures) are written to the app log, so they can be followed from the Log tab.

---

[Click here for older release notes](https://github.com/ling552/Re-Magic-V2Ray/releases)
