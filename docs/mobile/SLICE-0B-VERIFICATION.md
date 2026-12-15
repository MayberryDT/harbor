# Harbor Mobile Slice 0B: communications and lifecycle verification

Investigation on 14 December 2026, source `db05c3d49e68a9040f07cda7110bd81d78a52624`, on the Omalauncher Arch Linux ARM/proot environment described in [Slice 0](SLICE-0-FEASIBILITY.md). This is a feasibility report, not production acceptance. The profiles below are disposable test identities, not copies of a production identity. Treat them and their histories as private. Do not commit, synchronize or publish their files, invitation links or safety codes. Exchange a test invitation and compare safety codes only through trusted channels.

## Failure analysis

| Failure | Evidence and current conclusion |
| --- | --- |
| `unread receipt history open failure` | `tests/omaq_test.c` sets history mode to `0000` and expects open to fail. A separate Python probe on this target could still read a mode-000 file with effective UID 0. The fixture's permission-denial assumption does not hold here; the failed assertion does not demonstrate a receipt defect. |
| `post-delivery history failure semantics missing` | `tests/phase8.sh` chmods the sender history to `0400` and expects append to fail after delivery. A separate target probe successfully appended to a mode-0400 file as emulated UID 0. The fault was not reliably injected; the result does not validate the intended post-delivery failure behavior. Repeat with a reliable I/O fault injector. |
| `direct state home temp cleanup`; `direct state reused handle binding` | In an instrumented **temporary source copy**, `reconcile_friend_state` rejected `direct-friends.tsv` because `fstat` reported owner 10050 while `geteuid()` returned 0. A minimal Python reproduction created a file with stat/fstat UID 0; after `link()` and after removing the additional hard link, both calls reported UID 10050. The test deliberately makes and removes a hard link immediately before these assertions. This is a verified ownership-translation incompatibility in this proot environment; Harbor's owner check fails closed as designed. The result does not establish that every ordinary migration fails. This affects a security boundary and requires a narrowly scoped solution and independent verification, not a relaxed check. |
| Python theme accent reload | The fixture writes same-length colors in rapid succession. Two independent same-length writes on this target produced identical `st_mtime_ns`, `st_ctime_ns` and size, both with and without `LD_PRELOAD`; `theme_stamp()` uses those fields plus inode, so the change can be missed. In a disposable test copy, adding a 50 ms pause before the second write made this single test pass; no repository test was changed. This supports the timestamp explanation for the root-run red-accent failure. It is a filesystem/timestamp observation, not shown to be ARM-specific; comparison on other filesystems remains necessary. The emulated non-root run hit a different branch expecting chmod to deny reading, which is not a reliable actual unprivileged control under proot. |
| QR generation | `helper/qr.c` executes `HARBOR_QRENCODE`, then `OMAQ_QRENCODE`, otherwise `/usr/bin/qrencode`; the default executable was absent during the initial attempt. `tests/phase2.sh` also needs `zbarimg`, which was then absent. The phase failed before receiving the QR result. A separate isolated `invite.qr` request returned `error` / `forbidden` and produced no PNG; that generic helper code covers QR write failures and does not identify a unique cause. After user approval, `pacman -Syu --needed --noconfirm qrencode zbar` installed `qrencode` 4.1.1-4, `zbar` 0.23.95-3 and seven dependencies (5.12 MiB download, 37.14 MiB installed). The system-manager, device-manager and bus reload hooks were skipped under proot. Two subsequent `sh tests/phase2.sh` runs passed the QR creation and zbar decode checkpoints and printed `phase2: ok`, but each process returned exit code 1 after its success message. The final cleanup runs in an EXIT trap and suppresses stderr; its precise failure was not captured. Therefore QR creation and decoding are verified in this test, but the overall test is not a clean pass. |

The ownership discrepancy was reproduced with `tempfile.TemporaryDirectory`, `open`, `os.stat`/`os.fstat`, `os.link` and `os.unlink`; no production data was used. `setpriv` changes the emulated effective UID, but is not evidence of a separately isolated Android UID. The observed defects and failures need comparison on a conventional non-root ARM Linux host and an existing supported build host before attributing anything to the CPU architecture. The source also uses `strstr` on the friend-map read buffer before appending its terminator; this separate source observation warrants independent review, and this investigation did not establish that it caused these failures.

### Sanitizers

The normal `make test` stops because the launcher's `/usr/local/lib/libfastpath.so` preload precedes ASan. Removing `LD_PRELOAD` causes ASan to fail its required virtual-address mapping under this Android/proot environment. Neither outcome establishes a Harbor defect. No Android or proot configuration was changed. An unsanitized diagnostic run is not a substitute for the required ASan/UBSan suite; run that suite in a supported environment as well.

## Reproducible build and private profile

These commands were run from the repository root. They use only committed source, so record `git rev-parse HEAD` and separately account for any source changes that need testing. The snapshot and build output are not the live plugin. Use a fresh build directory for a different revision; do not overwrite a running helper. This command creates the snapshot only if the directory does not already exist:

```sh
umask 077
mkdir -p "$HOME/.local/share/harbor-mobile-slice0b/home" \
  "$HOME/.local/share/harbor-mobile-slice0b/state" \
  "$HOME/.local/share/harbor-mobile-slice0b/runtime"
mkdir -p "$HOME/.cache/harbor-mobile-slice0b"
mkdir "$HOME/.cache/harbor-mobile-slice0b/source"
git archive HEAD | tar -xf - -C "$HOME/.cache/harbor-mobile-slice0b/source"
make -C "$HOME/.cache/harbor-mobile-slice0b/source" helper
```

Check `pkg-config --exists toxcore libsignal-protocol-c sqlite3 libcrypto libpulse libpng libjpeg libwebp`, the build output for both `-DHAVE_TOX` and `-DHAVE_SIGNAL`, `ldd` for resolved Tox and Signal, and `helper-hardening: ok`. These checks were successful in Slice 0; an independently built persistent snapshot also compiled successfully in 0B. No plugin installer is involved.

Start the phone terminal client in its own terminal:

```sh
HARBOR_HOME="$HOME/.local/share/harbor-mobile-slice0b/home" \
HARBOR_STATE="$HOME/.local/share/harbor-mobile-slice0b/state" \
XDG_RUNTIME_DIR="$HOME/.local/share/harbor-mobile-slice0b/runtime" \
python "$HOME/.cache/harbor-mobile-slice0b/source/cli/omaq.py"
```

Use `:quit` for coordinated shutdown and run the same command to restart. Never delete the profile to simulate a restart. The client uses guarded helper shutdown and can leave it running when group state requires it; inspect its status rather than force-killing it. The profile is persistent until deliberately removed by its owner. A pair of isolated PTY runs in 0B both created the socket, exited 0 on `:quit`, and retained byte-identical identity-presence records. This is local identity continuity, not conversation or transport continuity.

From a second terminal, `python docs/mobile/profile-status.py` prints only timestamp, marker PID, PID existence, private socket mode/ownership and whether a Unix socket connection was possible. It does not log messages, invitations, identity values, protocol marker contents or connection state. A PID can be reused and a successful socket connection is not proof of Tox or a successful handshake; consult the client for its displayed connection state. For monitoring, run `while true; do python docs/mobile/profile-status.py; sleep 5; done` and stop with Ctrl+C. Record only sanitized observations and timings. Omalauncher can end both monitor and helper, so missing samples do not prove when termination occurred.

## Encrypted communication procedure and result

**Basic exchange and clean restart passed by user report.** Both isolated clients initially showed online with no friends. A concurrent `profile-status.py` check found the phone marker PID present and its private socket connectable. The user confirmed matching safety codes before acceptance, sending messages in both directions, and visible delivery or read indicators. The user did not specify the exact receipt state on each message. After both clients were cleanly quit and restarted, the user confirmed that the contact and history remained and communication worked in both directions. The user observed that establishing a connection takes about one minute; the exact duration and cause were not measured. These user-observed results do not include packet-level cryptographic instrumentation. To repeat, start a new desktop test identity in a terminal using its existing `harbor-connect` installation:

```sh
umask 077
mkdir -p "$HOME/.local/share/harbor-mobile-test-desktop/home" \
  "$HOME/.local/share/harbor-mobile-test-desktop/state"
HARBOR_HOME="$HOME/.local/share/harbor-mobile-test-desktop/home" \
HARBOR_STATE="$HOME/.local/share/harbor-mobile-test-desktop/state" harbor-connect
```

The terminal executable resolves its own installed helper. Check that the top-level home and state paths are new private directories, and that each client reports its own fresh identity; never use a production window for this test. On the phone and desktop use distinct test nicknames (`:nickname <name>`). When connected, issue `:invite` on one device and transfer its one-use link directly to the other via a trusted channel; do not post it in this report or chat. On the other use `:redeem <link>`. On the inviter use `:requests`; compare the displayed safety codes privately and exactly through another trusted channel, then use `:accept`. If they do not match, decline and stop. Verify both clients show the test contact, open it with `:connect <name>`, exchange harmless text in both directions and observe delivered/read indicators. The helper's Signal-required build provides the encryption path; a UI indicator alone is not packet-level proof. Quit both clients, restart with the same profile paths, verify the same test contact and conversation appear, then exchange another message. Record pass/fail and elapsed times only, not message text or secrets.

## Lifecycle matrix

Rows below are pending except for the user-reported results stated in the table. Before each, start both test clients, observe a private connectable socket and Tox status in the UI, and exchange a numbered harmless test message. Keep a separate monitor terminal when the action allows it. After the action, note helper/marker PID, socket, UI state, delivery and recovery time. Send a second message in each direction. PID existence can be stale or reused; capture a fresh marker and client handshake as well. Do not assume a missing monitor sample means the helper died.

| Action | Procedure and measurements |
| --- | --- |
| Switch Linux applications | Switch away from the terminal and back; compare samples, Tox state and both message directions. Qt probe switching was user-reported working, but this helper/network scenario is pending. |
| Switch to native Android app | **30-second check passed by user observation:** both clients appeared connected, the phone received desktop messages during and after the pause, desktop indicators showed receipt, and a phone reply arrived after switching back. No disconnect was displayed. Process and socket were not independently sampled during the interval. Repeat at 5 minutes and compare process, socket, connection and queued messages. |
| Close terminal client | Use `:quit`, record whether its guarded shutdown removed the socket, then restart and check identity, chat and recovery. Two PTY quits completed cleanly; the user subsequently confirmed a real clean client restart preserved the contact, history and two-way communication. The user observed roughly one minute to reconnect; no precise timing or cause was measured. |
| Minimize / close application window | Minimize, restore and retest; separately close the actual window only after saving observations. Record whether helper remains and whether reopening reconnects. |
| Lock / unlock | **30-second check passed by user report:** the requested desktop receipt while locked, phone message after unlocking, reply and disconnect checks all passed. The user later reported that the checks passed during a 41-minute Discord call: the phone was locked when the call arrived, briefly unlocked to answer, and locked again for the remainder. The precise locked duration and timing of individual message checks were not recorded. No independent process or socket samples were captured during those intervals. Repeat with timed lock intervals and inspect delivery/recovery and process/socket. Android power restrictions may change results. |
| Wi-Fi / cellular | If cellular is available, disable Wi-Fi to switch, test messages and reconnect, then restore Wi-Fi; do not assume a route change implies delivery. Record state and recovery on both transitions. |
| Linux session restart | Quit clients cleanly, restart Omalauncher Linux session by its normal UI, reopen test profile, and check identity/history, helper and messages. No systemd restart is available. |

The launcher guidance says background programs last only while their terminal or window remains open, without automatic restart. This is platform guidance, not measured survival for all lifecycle states. Do not expose the Unix socket on TCP or introduce a new transport.

## Qt platform integration

Run `/usr/lib/qt6/bin/qml docs/mobile/qt-platform-probe.qml`. The standalone Qt 6 probe is isolated from the product. The user reported that rotation, tapping, typing, copy/paste, selecting a harmless file and switching to another app and back all worked well. It exited 0. The earlier window was observed full screen. This is useful feasibility evidence, not a measurement of exact scale, touch dimensions, IME avoidance behavior, all file locations or background reliability. Minimization and restoration as distinct window-manager operations are not independently established; rotation orientation and screenshots were not recorded. No production UI was implemented.

## Blockers and Slice 1A

Resolve or explicitly bound the verified UID translation issue without weakening ownership, socket or identity checks; investigate the theme stamp issue and independent friend-map source observation; obtain valid sanitizer and fault-injection results elsewhere. Investigate the phase 2 nonzero exit after its success message before claiming a clean suite result. Complete the outstanding lifecycle matrix, distinguish delivered and read receipt states, and confirm touch/keyboard and file behavior in the real UI. The basic disposable peer exchange and clean-restart check passed by user report. Prototype a standalone Qt client as a presentation/IPC adapter only, with helper-authoritative identity, encryption, state and validation. Do not claim reliable background delivery or automatic recovery until physically tested.

Changed files: this report; [Slice 0](SLICE-0-FEASIBILITY.md) cross-reference; `qt-platform-probe.qml` for manual platform checks; `profile-status.py` for minimal non-sensitive local lifecycle diagnostics. The source snapshot and private profiles are outside the repository and contain no production identity.
