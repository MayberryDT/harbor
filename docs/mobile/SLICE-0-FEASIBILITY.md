# Harbor Mobile: Slice 0 feasibility

Investigation on 14 December 2026, source `db05c3d49e68a9040f07cda7110bd81d78a52624`. This is target-device evidence, not acceptance of mobile operation. No production identity was used, no plugin was installed, and the approved system packages were installed after the initial inventory.

## Target environment

`uname -a`, `cat /etc/os-release`, `free -h`, `df -h / /tmp`, `nproc`, `env` (names only), and `pacman -Q` show Arch Linux ARM, aarch64, Android 14 kernel 6.1.157, proot, eight CPUs, 10 GiB RAM (2.8 GiB available at measurement), 7.5 GiB swap, and 147 GiB available storage. These are a momentary system-wide snapshot, not guaranteed resources. There is no systemd, Docker or service supervisor in this launcher environment; the launcher says processes persist only while their terminal or window remains open, with no automatic restart. Background delivery and screen-lock behavior remain unverified. `/sdcard` is not a general path to all Android files; Android document access uses launcher mechanisms. A native Qt file picker and Android storage integration need testing.

The environment reports `XDG_SESSION_TYPE=wayland`, `WAYLAND_DISPLAY=wayland-0`, `XDG_RUNTIME_DIR=/run/user/0`, `QT_QPA_PLATFORM=wayland` and `LIBGL_ALWAYS_SOFTWARE=1`; `/run/user/0/wayland-0` is a root-owned mode-700 socket. This proves a socket and configuration exist, not that a Qt window works or is touch usable. Python 3.14.10, pacman, SQLite 3.55.0-1, OpenSSL 4.1.1-1, libpng 1.6.59-1, libpulse 17.0+r134+g77d25a1e6-2, opus 1.6.1-1 and Wayland 1.26.0-1 are installed. Initially GCC, make, pkg-config, Qt 6 QML tools and a built helper were absent from PATH/files checked.

## Dependencies and build

`Makefile` uses pkg-config for toxcore, libsignal-protocol-c, sqlite3, libcrypto, libpulse, libpng, libjpeg and libwebp. Tox uses libsodium, libconfig, libvpx and opus in the Arch package. Signal and SQLite, audio and image decoders are explicit helper gates; Tox is conditional in the Makefile, so a successful `make helper` alone must not be mistaken for a network-capable build. Do not bypass Signal or ship a build without Tox. The full test suite also needs Node and Qt QML tools, and desktop-specific fixtures may require Omarchy/Quickshell.

`pacman -Si` on the current local repository database reports aarch64 packages: gcc 16.1.1+r12+g301eb08fa2c5-1, make 4.4.1-3, pkgconf 3.0.11-1, toxcore 1:0.2.23-1, libsignal-protocol-c 2.3.3-3, libsodium 1.0.22-1, libjpeg-turbo 3.2.1-1, libwebp 1.6.0-2, qt6-base 6.12.1-2, qt6-declarative 6.12.1-1, qt6-wayland 6.12.1-1 and nodejs 26.15.0-1. Metadata is not proof of reachable mirrors or compatible binaries, and a rolling database can change. Pacman should resolve and display the complete dependency transaction; a partial upgrade is unsafe. Installed versions are recorded below.

After approval, `pacman -Syu --print --needed gcc make pkgconf toxcore libsignal-protocol-c sqlite openssl libpulse libpng libjpeg-turbo libwebp qt6-base qt6-declarative qt6-wayland nodejs` resolved 56 packages, 164.09 MiB download and 869.11 MiB installed. The same command with `--noconfirm` instead of `--print` succeeded. One mirror returned HTTP 403; fallbacks succeeded. Package hooks reported system-manager, device-manager and bus reloads skipped because this is not a booted system; a journal file attribute operation was ignored. Hooks created avahi and tox-bootstrapd system accounts. No services were started by this investigation. Versions installed match the metadata above. `pkg-config --modversion toxcore libsignal-protocol-c sqlite3 libcrypto libpulse libpng libjpeg libwebp` reports respectively 0.2.23, 2.3.3, 3.55.0, 4.1.1, 17.0-134-g77d25, 1.6.59, 3.2.1 and 1.6.0. GCC reports 16.1.1, Make 4.4.1 and Node 26.15.0.

A source-only snapshot was copied to `/tmp/harbor-slice0-build` using `tar --exclude=.git --exclude=__pycache__ -cf - . | tar -xf - -C /tmp/harbor-slice0-build`. `make helper` there succeeded, including `helper-hardening: ok`, with `HAVE_TOX`, `HAVE_SIGNAL`, avatar decoders and Pulse enabled. `ldd helper/omaq` resolves Tox, Signal, OpenSSL, SQLite, image and Pulse libraries; SHA-256 of this temporary helper is `7372276822e9e072ce44ff4d55a4de552ce5b96352e76ee052b31daf4b637e34`. No production data was copied. A local build is not a release or a security acceptance.

QR generation additionally invokes `/usr/bin/qrencode` (overridable by `HARBOR_QRENCODE`, then `OMAQ_QRENCODE`); at the initial investigation neither `qrencode` nor the phase-2 test decoder `zbarimg` was installed. Both were subsequently installed with approval in Slice 0B; see the follow-up report for the QR test result and its nonzero process exit.

## Client and tests

`python cli/omaq.py --help` passed; `python tests/cli_arch_test.py` passed. An interactive PTY launch used private mode-700 `/tmp/harbor-slice0-test/{home,state,runtime}` via `HARBOR_HOME`, `HARBOR_STATE`, and `XDG_RUNTIME_DIR`, with `TERM=xterm timeout 5s python cli/omaq.py`. Initially the UI reported `Harbor helper not found`; timeout returned 124. After building, a second isolated PTY run created a fresh disposable identity, private socket and protocol marker, rendered the normal interface, and exited 0 on `:quit`; its socket was removed. This verifies local startup and cleanup, not a real message or network connection. No symlink was installed.

`python -m unittest discover -s tests -p '*test.py'` ran 163 tests with one failure: `cli_unit_test.PackageA.test_bad_theme_files_never_crash_and_a_failed_reload_is_retried` expected red accent but observed default blue. Cause is not established. `make arch` and `sh tests/no-signal-build.sh` passed. Standard `make test` built its targets but failed on the first ASan test: inherited `LD_PRELOAD=/usr/local/lib/libfastpath.so` precedes the ASan runtime. Running the test with `env -u LD_PRELOAD` instead fails because ASan cannot map its required address space under this proot/Android environment. This does not establish a product failure. A separate `make -B test SANFLAGS=` rebuilt without sanitizers and failed the first test binary on `unread receipt history open failure`, `direct state home temp cleanup`, and `direct state reused handle binding`; later suite steps did not run. Causes are unverified; the process runs as root, which can affect permission tests. This run is not a substitute for the sanitizer suite. `sh tests/phase2.sh` failed `qr write failed`; the default encoder is absent, but its captured error was not retained, so causation is not confirmed. `sh tests/phase8.sh` failed `post-delivery history failure semantics missing`; cause is unverified and the test had progressed beyond startup. `omarchy plugin validate .` could not run because `omarchy` is absent. `/usr/lib/qt6/bin/qmllint ChatSurface.qml pages/ChatPage.qml Service.qml` exited 0 with many warnings, including unresolved Quickshell and qs imports; this is not a valid desktop integration check.

The CLI starts the repository helper in a detached session, with private home/state and nonce; it reads the protocol marker and adopts only a matching instance, nonce and PID. It verifies the socket is owned, private and a socket, and exchanges bounded newline-delimited JSON. The helper puts `omaq.sock` under state and rejects paths exceeding Unix socket limits. Mobile should retain these boundaries, helper ownership and reconnect semantics, rather than reimplement protocol or crypto. Root here means same-UID applications are within the socket's trust boundary. Desktop QML also depends on Quickshell/Omarchy components, while standalone Qt needs its own presentation and lifecycle adapter.

## Remaining verification and decision

A disposable QML file in `/tmp/harbor-slice0-qt/main.qml` imported QtQuick and QtQuick.Window, showed a 360×640 window with text and used a five-second Timer to call `Qt.quit()`. `timeout 12s /usr/lib/qt6/bin/qml /tmp/harbor-slice0-qt/main.qml` exited 0 on the configured Wayland session, without diagnostics. The complete probe was:

```qml
import QtQuick
import QtQuick.Window
Window {
    width: 360; height: 640; visible: true; title: "Harbor Qt probe"
    Rectangle {
        anchors.fill: parent; color: "#24303a"
        Text { anchors.centerIn: parent; color: "white"; text: "Qt Quick on Wayland" }
    }
    Timer { interval: 5000; running: true; onTriggered: Qt.quit() }
}
```

The user observed the probe open as a full-screen window on the phone. It closed before they could interact with it. A second, longer-lived Qt Quick Controls probe provided a counter button, text field and close button. The user reported being able to interact fully with the window. This supports basic touch and text-entry feasibility; rotation, scaling, clipboard, audio and file picker remain unverified. Test physical touch and keyboard, rotation, resizing, foreground/background and screen lock/unlock; measure helper survival and network behavior. With a separately created disposable desktop identity, physically exchange invitations, compare safety codes and test encrypted two-way messages and reconnection. Do not copy a live identity or Ratchet state. Calls, notifications, permissions, storage access and battery effects need their own device tests.

Recommendation: proceed to a narrowly scoped Slice 1 prototype while investigating the outstanding native test failures. The native build, isolated helper startup and user-observed basic Qt interaction passed. Package availability and a Wayland socket are encouraging but insufficient evidence. No multi-device synchronization is implied by this feasibility work.

Follow-up investigation and lifecycle test matrix: [Slice 0B verification](SLICE-0B-VERIFICATION.md).
