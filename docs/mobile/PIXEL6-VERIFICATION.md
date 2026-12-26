# Harbor Mobile on Pixel 6

Migration started 22 December 2026 for [issue #2](https://github.com/MayberryDT/harbor/issues/2) and [draft PR #19](https://github.com/MayberryDT/harbor/pull/19). Pixel 6 is the primary development device. OnePlus 12 remains the secondary compatibility device. The clean checkout matched the PR head at `8a43b6d0ce34d30711f61fddb76eb07a66b68080`, six commits ahead of Harbor main `8c26d529e519404117d0c451090686046949751e`.

## Environment

| Check | Pixel 6 | OnePlus 12 baseline |
| --- | --- | --- |
| Platform | Arch Linux ARM, aarch64, eight CPUs, Android kernel `6.1.162-android14-11-g9dd05ae3a1de-ab16261587`, proot | Arch Linux ARM, aarch64, eight CPUs, Android 14 kernel 6.1.157, proot |
| Resources at intake | 7.4 GiB RAM with 3.2 GiB available, 3.0 GiB swap, 73 GiB available on the checkout filesystem | 10 GiB RAM with 2.8 GiB available, 7.5 GiB swap, 147 GiB available storage |
| Graphics | Wayland with software rendering requested by the launcher. `wayland-0` is a UID-0 mode-700 socket under `/run/user/0`. | Same socket path, mode and launcher configuration |
| Native toolchain | GCC 16.1.1, Make 4.4.1, CMake 4.5.2, pkgconf 3.0.11, Python 3.14.10, Node 26.15.1, Qt 6.12.1 | GCC 16.1.1, Make 4.4.1, CMake 4.5.1, Python 3.14.10, Node 26.15.0, Qt 6.12.1 |

The approved full package transaction installed 81 packages and upgrades. Pacman timed out on the first mirror and completed via configured fallbacks. The launcher root is unbooted, so service, device and bus reload hooks were skipped. The transaction did not start a bootstrap service. `qrencode` and `zbar` from the OnePlus follow-up were outside this transaction.

```sh
pacman -Syu --needed --noconfirm gcc make binutils pkgconf cmake python nodejs \
  toxcore libsignal-protocol-c sqlite openssl libpulse libpng libjpeg-turbo \
  libwebp qt6-base qt6-declarative qt6-wayland
```

The installed `pkg-config` modules report Tox 0.2.23, Signal 2.3.3, SQLite 3.55.0, OpenSSL 4.1.1, PulseAudio `17.0-134-g77d25`, libpng 1.6.59, libjpeg 3.2.1 and libwebp 1.6.0. The installed Arch packages are `qt6-base` 6.12.1-2, `qt6-declarative` 6.12.1-1 and `qt6-wayland` 6.12.1-1. No packages were installed during the follow-up verification.

## Build and launch

From the checkout root in the launcher’s Wayland session:

```sh
git rev-parse HEAD
pkg-config --exists toxcore libsignal-protocol-c sqlite3 libcrypto libpulse libpng libjpeg libwebp
make -B -j2 helper
file helper/omaq
ldd helper/omaq
cmake -S mobile -B /tmp/harbor-mobile-build -DHARBOR_TEST_HELPER="$PWD/helper/omaq"
cmake --build /tmp/harbor-mobile-build -j2
ctest --test-dir /tmp/harbor-mobile-build --output-on-failure
cmake --build /tmp/harbor-mobile-build --target harbor-mobile_qmllint
make arch
python -I tests/cli_arch_test.py
python tests/cli-pty.py
python -m unittest discover -s tests -p '*test.py'
sh tests/no-signal-build.sh
make -j2 test
```

The Pixel profile path was absent at intake. Its root and three subdirectories were created on this device under `~/.local/share/harbor-mobile-slice0b`. The follow-up confirmed all four directories still have mode 700 and found the existing mode-600 Tox save. It reused the disposable Pixel profile in place and did not import OnePlus data. Keep this profile on the Pixel and reuse it for restart checks.

```sh
profile="$HOME/.local/share/harbor-mobile-slice0b"
HARBOR_HOME="$profile/home" HARBOR_STATE="$profile/state" \
  XDG_RUNTIME_DIR="$profile/runtime" python cli/omaq.py
```

Quit the CLI with `:quit` before starting the standalone app. Keep the launcher Wayland runtime when launching Qt.

```sh
QT_QUICK_BACKEND=software /tmp/harbor-mobile-build/harbor-mobile \
  --dev-profile slice0b --helper "$PWD/helper/omaq"
```

## Automated verification

| Check | Pixel 6 result |
| --- | --- |
| Native ARM64 helper | Rebuilt with `HAVE_TOX` and `HAVE_SIGNAL`. `file` identified an aarch64 PIE, `ldd` resolved Tox, Signal and the other dynamic libraries, and the repository hardening check passed. |
| Standalone Qt application | CMake configure and build passed for aarch64 with Qt 6.12.1. CMake reported missing optional Vulkan headers in this software-rendered environment. |
| Mobile CTest | 4/4 passed. The protocol, IPC client and contact projection tests passed, as did both real-helper cases for adoption and guarded shutdown. The shared case confirmed a CLI client waited on the exit mutex, attached to the mobile-started helper, and shut it down on `:quit` after mobile left it running. |
| QML and CLI | `harbor-mobile_qmllint`, `make arch`, the CLI architecture check, the real-helper CLI PTY suite, and `tests/no-signal-build.sh` passed. All 163 Python tests passed. The OnePlus theme reload failure did not reproduce on this run. |
| Shared sanitizer suite | `make -j2 test` built the test targets and stopped in the first binary before executing its tests. ASan's requested mapping exceeded the Android/proot user virtual-address limit. `LD_PRELOAD` was unset in this session. A supported host still needs to run the full suite. |

The lifecycle review confirmed that the mobile startup lock serializes mobile
launch attempts, the shared exit mutex guards CLI registration against the
mobile close decision, and an existing helper is left to its owner. The
mobile client leaves stale runtime artifacts in place and bounds its reconnect
attempts. The initial real-helper suite covered clean ownership and shutdown.
The 26 December follow-up below adds automated cold-start checks. Interrupted
shutdown after the request and stale runtime artifacts remain outside the
physical acceptance checks.

## Physical acceptance

The Pixel CLI opened in a Wayland terminal using the preserved profile. The
profile probe confirmed a running helper and a reachable private Unix socket.
The standalone app then launched in the same Wayland session with software
rendering, `--dev-profile slice0b`, and the absolute helper path. The app
registered in the shared client directory and the same helper PID and private
socket were present before and after launch. This confirmed local launch and
client registration. The probe cannot read the onscreen IPC or Network labels.

On 24 December 2026, the checkout matched draft PR #19 at
`3c817e31afbf41024509e5bf63b08e99a912a449`. The temporary Qt build directory
was missing. Reconfiguring and rebuilding with the existing Tox and Signal
helper succeeded, all four mobile CTest targets passed, and QML lint passed.
Before the CLI launch, the profile probe found an existing private socket it
could not connect to. After starting the CLI in tmux against the existing
Pixel profile, the probe connected and found a marker for a live helper. The
cause of the initial connection failure is unknown.

During the presence check, the user reported QML binding loop warnings for
the `text`, `button`, and `buttonText` palette roles on Wayland. Commit
`498a272` binds those roles and their matching roles to shared color values.
The app rebuilt, all four mobile CTest targets and QML lint passed, and a
follow-up Wayland launch against the same Pixel profile logged no palette
warnings. The remaining UI checks used that build.

Use the phone CLI and a separate disposable desktop profile as in the [Slice 0B communications procedure](SLICE-0B-VERIFICATION.md#encrypted-communication-procedure-and-result). Exchange the one-use invitation privately, compare the displayed safety codes over a trusted channel before acceptance, and exchange harmless messages in both directions. Quit the phone CLI with `:quit` and launch Harbor Mobile.

| Check | Pixel 6 observation |
| --- | --- |
| Desktop pairing, safety-code comparison and two-way messages | Passed by user observation on 24 December. The disposable desktop invitation worked, the safety codes matched, and indicators appeared when sending test messages. The desktop CLI added a separate Pixel contact alongside its existing OnePlus contact. The user confirmed message arrival in both directions during the close/reopen check. Exact receipt states were not recorded. |
| Desktop contact displayed, offline and online transitions shown, Diagnostics distinguishes Local IPC from Network | Passed by user observation. Diagnostics showed `Local IPC: Connected`, `Network: Online`, `Protocol: 17`, and `Contacts: 1`. The desktop contact started online, took at least 30 seconds to show offline after the desktop CLI quit, and returned online after the desktop CLI reopened. The user reported that the conversation opened quickly with `:connect` after the restart. The time until the online indicator returned was not measured. |
| Touch navigation, portrait/landscape rotation and Android app switching | Passed by user observation. The user confirmed the contact and tab touch navigation, rotation to landscape and back to portrait, and switching to another Android app and returning. No issues were reported. |
| Diagnostics → Close Harbor, reopen the same profile, then verify the existing conversation and history in the CLI | Passed by user observation. Both closes through Diagnostics worked. After reopening, Harbor Mobile showed the same contact and connected IPC. The Pixel CLI showed the earlier conversation and its history, and new messages arrived in both directions. |

Close the desktop test CLI with `:quit` and reopen it to drive the contact transitions. Use **Diagnostics → Close Harbor** for coordinated mobile closure. Reopen the same profile to check the contact still appears. Close the app before returning to the phone CLI to verify history and another round trip. Share outcomes only. Keep invite links, safety codes, names and message text private.

The profile probe found the same helper marker PID and a reachable private
socket before and after the physical close/reopen check. Those samples support
continuity with an existing helper. Mobile-owned helper shutdown remains
covered by the automated real-helper test.

## Independent lifecycle review follow-up

On 26 December 2026, the Pixel 6 exercised the changes in
`f8bf4b1321c7b9c5c4fbb7f039053248bf613369` for the
[independent review](https://github.com/MayberryDT/harbor/pull/19#issuecomment-8083455327).
The new automated tests used freshly created private profiles with Qt 6.12.1
and the repository's Tox and Signal-enabled helper. The 24 December physical
acceptance run used the saved disposable profile.

| Regression | Result |
| --- | --- |
| Close during cold startup | At the reviewed head `3d8cd30`, the close signal arrived while a gated launcher was still waiting to `exec` the real helper. With the fix, Close waits for the existing bounded verification attempt. Releasing the gate lets the manager authenticate the helper, record ownership, request guarded shutdown, and close after the correlated reply. The private socket disappeared and the Tox save remained. |
| Startup verification expires during Close | With the launcher held at the gate, the retry budget expired and the close result reported that the helper could not be verified and might still be running. The app writes this note to its launch output. The fixture had no helper socket or protocol marker. |
| Repeated Retry during an IPC handshake | At `3d8cd30`, repeated requests opened eight sockets in 150 ms. With the fix, the delayed handshake retained its original three-second deadline and one socket while requests continued. After timeout, the next attempt authenticated. A subsequent disconnect also recovered with a new handshake. |
| Overlapping mobile cold starts | Two separate mobile manager processes started against one fresh disposable profile while the initial launch was gated. The launch wrapper ran once, both managers authenticated the same real helper instance, and the owner completed guarded shutdown after the other manager closed. |

If the helper starts after the bounded close wait expires, the app can reopen
the same profile and attach once the helper authenticates. Closing an adopted
helper leaves it to its owner. If a late helper has no recorded owner and a
fresh start is needed, close the clients and end the Omalauncher Linux session
through the launcher UI. On return, use `python docs/mobile/profile-status.py`
to check for a running helper and a reachable socket before reopening the
disposable profile with the normal CLI startup path. Leave the profile and
IPC files in place. This recovery path
was documented for a launch beyond the retry budget. The expiry test withheld
the real helper for the entire wait.

The ARM64 Qt build, all four CTest targets, `harbor-mobile_qmllint`, helper
hardening, `make arch`, `python -I tests/cli_arch_test.py`,
`python tests/cli-pty.py`, `python -m unittest discover -s tests -p '*test.py'`
(163 tests), and `sh tests/no-signal-build.sh` passed. Halla could not be reached
because its hostname did not resolve from the Pixel. The conventional Linux
shared sanitizer and desktop CLI runs remain pending. The earlier Pixel
ASan initialization limit still applies.

## Scope and outstanding verification

The migration changes these verification notes and the Slice 1A cross-reference. The follow-ups correct the standalone app's palette bindings and its startup and close handling. The OnePlus results remain in [Slice 1A](SLICE-1A-FOUNDATION.md). The Pixel 6 physical acceptance checks are complete. Production acceptance still requires resolving the proot hard-link UID translation issue, independently reviewing the friend-map code, and obtaining a supported-host sanitizer run and reliable storage fault injection.

The default Git object writer on this checkout left a dangling object link
under proot. Rewriting the affected staged blobs with
`git -c core.createObject=rename hash-object -w -- <files>` and committing
with `git -c core.createObject=rename commit` succeeded. This was a per-command
Git setting for the verification commit.
