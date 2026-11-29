# Tiny Container Root Edition — 4.2.3-root-alpha1

This independent GPL-3.0-or-later fork adds a **native chroot runtime** alongside the original PRoot runtime. Upstream copyright and COPYING are retained. Upstream source baseline: `5f15dd1986b2a0569791f42e3838a823049206d1` from Cateners/tiny_container. This alpha is not endorsed by upstream.

## Runtime comparison

| Capability | Original PRoot | Native chroot alpha |
| --- | --- | --- |
| Android root | Not required | Required for setup |
| Guest UID model | PRoot emulation | Real Android app UID, no guest root |
| Container source | Existing Tiny imports | Trusted imported ARM64 rootfs, same filesystem |
| Terminal | Original global terminal | Private interactive PTY |
| Desktop | Existing AVNC / X11 and YAML | Manual password-protected local VNC using built-in AVNC |
| Audio, GPU, storage hooks | Existing upstream features | Not wired in alpha |
| apt as guest root, Docker, systemd | PRoot limitations | Not supported |
| Isolation | PRoot behavior | Private mount, PID, IPC and UTS namespaces; shared network; not a sandbox |

## Requirements and launch

- ARM64 Android 9+ (API 28), owner Android user, a working `su` provider that permits the packaged executable and required kernel operations. Magisk, KernelSU and APatch are candidates, **not tested compatibility claims**.
- SELinux must remain **enforcing**. Never disable SELinux or flash an untrusted kernel to bypass a failure.
- Back up a trusted imported rootfs. It must contain real directories `dev`, `proc`, `sys`, `tmp`, `run`, `etc`, `usr`; `/bin/sh` and its loader must be ARM64 and executable. Rootfs images imported under PRoot can have incompatibilities with native Linux; do not assume every image works.
- Use the fork APK with app ID `io.github.ariopratomo.tinycontainerroot`. It does not share the upstream app's data. Import the container using the normal UI.
- Stop the original PRoot container and all related workloads. Never use both runtimes on the same rootfs simultaneously.
- In container management, select the container and tap **Native chroot (experimental)**. Review the warning and choose **Check**. Grant root only for this APK if you trust its build. A successful check confirms setup operations and UID drop; shell execution is a separate test.
- **Start shell** launches an independent PTY. Use `id` and `cat /proc/self/status` to inspect privileges; an ordinary Android app UID and zero effective/permitted capabilities are expected. Exit with `exit` or press **Stop** and wait for the terminal to end.
- VNC is optional. Prepare a VNC-capable rootfs in PRoot before switching (package installation under native chroot does not have root). If TigerVNC is installed, configure a VNC password and a desktop startup script, then run, for example, `vncserver :6 -localhost yes` (options vary by package/version). Confirm it is bound only to loopback, then tap **Open VNC**. The viewer connects to `127.0.0.1:5906`. Never start an unauthenticated/public VNC server. A desktop is not automatically started in this alpha.

## Security model and boundaries

1. The new Activity is non-exported and uses a private TerminalSession. The original shortcut and YAML boot mechanisms are not used in native mode. Exported MainActivity intents are ignored while the root console is active.
2. The external `su -c` invocation is an explicit, UI-confirmed launch with a fixed packaged executable and fixed operations (`check`, `shell`); strict container ID and UID validation on both sides. No arbitrary root command, archive extraction, or YAML interpretation in the privileged launcher.
3. The launcher checks owner UID of its fixed app data directory and rootfs, opens directory mountpoints with `O_NOFOLLOW`, and locks the rootfs for a single native session. It unshares mount, PID, IPC and UTS namespaces and sets recursive private propagation **before** mounting.
4. It creates guest-only proc, minimal dev/devpts, temporary filesystems and an empty read-only sys; there is no host /data, /dev, /sys or sdcard bind. It chroots, closes external descriptors, drops supplementary groups and real/effective/saved UID/GID to the app UID, clears capabilities, and enables no-new-privileges before executing guest code. No SELinux policy edits.
5. The supervising launcher waits for namespace PID 1; parent death signals, a startup watchdog and namespace teardown are used for cleanup. No installed root service, boot hook or persistent privileged daemon. Cleanup after Android force-stop/root-manager failure must be verified on the actual device.

Chroot is **not a hardened sandbox**. The guest is trusted code, shares the Android app UID and network, and the SELinux context inherited from the root manager may be more permissive than a normal app. Chroot and the selected namespaces do not isolate all kernel or Android IPC surfaces. The app is allowed root by the user's root manager. Do not run untrusted images, grant unrelated permissions, or use this build for sensitive tasks. The pinned upstream native archive and existing dependencies have not been independently audited; a checksum establishes identity, not malware safety.

## Build and test

Use Linux x86_64, Java 21, Android SDK platform 37 (inherited compile/target SDK), NDK 27.2.12479018 and CMake. Install the required SDK components with SDK Manager, then:
```sh
export ANDROID_SDK_ROOT=/path/to/android-sdk
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/27.2.12479018"
python3 tests/test_tcroot.py
bash scripts/build-root-apk.sh
```
The build downloads upstream v4.2.2 `jniLibs.zip` with a pinned SHA-256, rejects unexpected archive entries, compiles `tcroot.c` as an ARM64 PIE named `libtcroot.so`, invokes the existing Gradle wrapper, and verifies the APK contains the helper. Debug output: `app/build/outputs/apk/debug/`. This script does not publish or sign a production APK. A normal Android Studio build without compiling the helper can still use PRoot, but the native console reports the helper missing.

Actions runs host checks and attempts the Android APK build. See the actual workflow status/artifact before claiming a successful Android build.

## Device validation gate

**Do not mark a release stable until these pass on a real rooted ARM64 phone with SELinux enforcing.** The host parser tests do not prove Android compatibility.

- [ ] Existing PRoot import, desktop, terminal, stop, and container deletion work.
- [ ] Fork package installs alongside upstream without provider conflicts.
- [ ] Denied/missing root, blocked namespaces/mounts and invalid rootfs fail clearly without changes to host mounts.
- [ ] Check returns 0; shell runs; actual UID/GID matches app UID; NoNewPrivs=1; CapEff/CapPrm=0; no host /data or real /sys exposed.
- [ ] Guest /proc lists only its PID namespace. PTY input, resizing, Ctrl-C, and nested devpts work.
- [ ] A password-protected loopback VNC desktop opens in AVNC; no public VNC port.
- [ ] Stop, shell exit, Back, repeated launch, force-stop and root-manager revocation leave no guest processes or mounts; host mount propagation unchanged.
- [ ] External shortcuts and shared intents cannot execute in the private root terminal or mutate the active rootfs.
- [ ] Back up and restore the rootfs; package and app-data ownership remains correct.

If startup fails, check the terminal error, stop the session, revoke root authorization if needed, and use the original PRoot mode. Do not work around a failed safety requirement. Report device model, Android/ROM version, root manager/version, output of Check and sanitized errors; never share private files or credentials.

## Roadmap (not implemented)

Device-matrix validation, automated desktop launch, safe guest user mapping/package maintenance, graphics/audio integration, process lifecycle hardening and measured PRoot/native performance. No claim of GPU/container-manager/systemd compatibility or performance gain without evidence.
