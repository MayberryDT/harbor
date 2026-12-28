# Slice 2C.0 · Pixel 6 invitation feasibility

**Review recommendation for #25.** Start #29 with Linux QR display in
memory and offline import of one deliberately selected image. Keep the
[Slice 2B text flow](SLICE-2B-INVITATIONS.md). Gate Android actions in
#30 separately. The phone has a scanner, but this launcher offers no
verified private scan result to a Linux caller.

## Test boundary

28 December 2026, Pixel 6, Android 17 (owner checked Settings).
The kernel's android14 suffix describes the kernel build. Omalauncher
1.22.0 (58), Google Play according to installed launcher guidance.
Arch Linux ARM aarch64 under proot, no systemd, Qt Base 6.12.1-2,
Qt Wayland 6.12.1-1, software Qt Quick. Harbor main
`3dcc3cdc108b0e4c9685dfaca20232764469e30d` includes #27.
The cached mobile build identifies `4cb0f9913d97`, with no mobile or
helper source differences to that merge. The Phase 2 variant below
is an isolated experiment. No production changes or package installs.

All rows use this build unless specified. **Confirmed** means measured
here or observed by Dennis. **Unavailable** is scoped to the interfaces
checked. **Documented** covers installed help, code or tagged source,
which may differ from the installed APK. **Untested** needs another
check. No broad grants, personal media or changes to sleep settings.

## Capability matrix

| Path and method | Evidence and result | Permission, destination and cancellation | Decision |
| --- | --- | --- | --- |
| Linux capture · device nodes and Qt enumeration | **Unavailable.** No video or media nodes or video4linux class. Qt Multimedia absent by default. With isolated Qt Multimedia 6.12.1-1 and FFmpeg plugin mapped, zero video inputs. | No camera grant requested. No preview or frames. | Hide capture. Installing Qt alone did not expose a camera. |
| Android Quick Settings | **Confirmed** tile by owner. **Untested** actual scan, custom text handling and Copy. **Unavailable** private result through installed CLI. Device pairing is unrelated. | Android controls camera access. No scan initiated. Denial, Back, history and focus after scanning unknown. | Try external scan and deliberate paste only if raw text can be copied. Keep image import. |
| Harbor and legacy links | **Confirmed** Qt QUrl accepted inert harbor and omaq schemes with an invalid placeholder host. Linux default queries returned empty for both. [Tagged manifest](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/AndroidManifest.xml) declares neither. [OpenBridge](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/kotlin/dev/omalauncher/linux/OpenBridge.kt) restricts browser forwarding to HTTP(S). | Syntax and registration checks only. No dispatch, redemption, storage or permission. Android resolver and other installed handlers **untested**. | No automatic opening. Keep both forms in helper validation. |
| Local image encode and decode | **Confirmed** offline ARM64 match, malformed input rejected and encoder cancellation below. | Private scratch, no external permission. Remove only owned output. Import cancellation in Harbor **untested**. | Use in-process codecs for #29. |
| Android picker · explicit empty destination | **Confirmed** picker appeared. Back returned to Omalauncher, status 1, zero files there. Selecting one synthetic PNG returned 0 and one byte-identical 0600 copy that decoded exactly. Dennis selected via Mirror and returned immediately to Harbor. | No extra copy with that name in Linux Downloads after pick. Permission prompts were not independently recorded. Help defaults there if no directory is given and prints paths. Suppress output. Status 1 alone is ambiguous. | Prioritize pick for #30. Use an empty private directory per operation. Require exactly one validated result. |
| Linux to Android · share a synthetic text file | **Confirmed** missing source returned 2. Valid source opened chooser, command returned 0. Back returned to Omalauncher. | Original remained under our control. No recipient selected. Permission denial, provider copies, cache lifetime and delivery **untested**. | Never show “sent” from exit 0. Verify grant lifetime and cleanup before offering export. |
| Android to Linux | **Confirmed** a separate byte-identical 0600 PNG appeared in Linux Downloads after sharing with Harbor closed. Offline decode matched. [ShareInActivity](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/kotlin/dev/omalauncher/ShareInActivity.kt) and installed guidance **document** file reception in Linux Downloads and shared text as a file. | Dennis selected Omalauncher. The chooser closed, leaving the image on screen without visible confirmation or a Harbor launch. Verified and removed the synthetic source, picked copy and Downloads copy. Other app caches, cancellation and denial untested. No verified profile binding. | Prefer picker. No automatic inbox scan or deletion of user files. |
| Wake and return | **Unavailable** via launcher CLI. Live Wayland registry advertised data-device support but no idle inhibitor. **Confirmed** a timed Qt window exited 0. | No lease acquired. Release on exit, timeout during display, permission denial and lock recovery **untested**. | Allow normal sleep. On return recheck profile, expiry and helper status before redisplay. |

## Clipboard boundaries

Dennis reported all three matched in the disposable Slice 2B window.
To reproduce, use three distinct, short synthetic markers. Clear the field before each,
compare locally, clear again and never press Add. No clipboard polling.
An explicit paste places text in the current field. Clearing the field
does not erase clipboard or keyboard history. Replace test selections
locally when finished. No extra permission is required by Harbor.

| Source and action | What it exercises | Evidence and fallback |
| --- | --- | --- |
| Desktop copy → focused Pixel Mirror destination → **Super+V** | Desktop selection delivered through Mirror | **Confirmed** match by Dennis. Prior stale Mirror paste in #27 does not diagnose either phone path. Retry with focus and a fresh desktop copy. |
| Android copy → Harbor **Paste** | Qt field paste from the current phone selection via the launcher | **Confirmed** match by Dennis. Verify the displayed value. Fall back to local image import. |
| Phone Linux copy → Harbor **Paste** | Qt field paste from the selection available to Wayland | **Confirmed** match by Dennis. Separately the offscreen Qt fixture passed explicit paste and Escape. This alone cannot prove cross-app transport. |

## QR handling and #17

[Service.qml](../../Service.qml) sends the URL and a fixed
`harbor-invite.png` under XDG_DOWNLOAD_DIR or home Downloads.
[helper/omaq.c](../../helper/omaq.c) normalizes supplied input or falls
back to the issued URL with Tox. [helper/qr.c](../../helper/qr.c)
checks absolute PNG path syntax, normalizes again and forks
HARBOR_QRENCODE, OMAQ_QRENCODE or the system qrencode, in that order.
The child receives the canonical invitation in argv after the options.
The parent waits for success and only then chmods to 0600. It does not
reserve an exclusive private output or unlink partial or completed files.
The invite event echoes URL and path without a request token. Service
matches the current nonempty URL. Clearing the view cannot clean up
the file or prevent an older writer changing the same path.
[CLI rendering](../../cli/omaq_connect/system.py) also uses argv.

**Do not reuse either invocation for mobile.** Render the already
verified live direct link in memory using libqrencode. Use Qt's bounded
image reader plus a QR-only decoder such as libzbar on grayscale pixels.
Review supported formats, licenses and memory limits before adoption.
If a process is necessary, pipe stdin and stdout with byte limits,
deadline, cancellation and reaping. Keep payloads out of argv, logs,
shared storage and persistent image caches.

[Slice 0B](SLICE-0B-VERIFICATION.md) saw success text followed by exit
1 twice. [2B](SLICE-2B-INVITATIONS.md) later reported a pass with private
tools. To avoid the argv exposure, this run used a scratch archive of
the merge, replacing only the QR child's input transport in its helper.
The child wrote canonical bytes to an anonymous temporary stream,
rewound it, duplicated it onto stdin and omitted the payload argument.
Helper hardening passed. The [Phase 2 script](../../tests/phase2.sh)
ran with its temporary names redirected into scratch, fresh HOME and
runtime, both Harbor and legacy home/state overrides unset, and an
extra descriptor for aggregate EXIT diagnostics before stderr suppression.
Capture body status first, stat the PNG, preserve the FIFO close and
test-child signals, then capture and return the removal status with
errexit disabled for that command. Count remaining test names afterwards.
Never trace the shell or print the private test streams.

| Check | Observed once |
| --- | --- |
| Gold fixture write and exact decode, remaining Phase 2 checks | Reached success, body 0, PNG mode 0600 |
| EXIT removal, shell status, remaining Phase 2 entries | 0, 0, zero |

The historical exit 1 did not recur. This modified run cannot prove
its cause or certify an unchanged run. Keep #17 open. On recurrence
capture individual close, signal, wait and removal statuses and check
for late writes by exiting test children. The trap signals without waiting.

## Reproduction and packaging

Run serially in a private shell. Shell probes work over SSH or tmux.
For windows preserve the phone session runtime, Wayland display and
software backend. A detached shell may lack these. Confirm the existing
socket before using the launcher session. Never redirect the GUI lock
to evade another client. Use the [2B disposable launch](SLICE-2B-INVITATIONS.md#reproduction)
with a new temporary HOME. Close via Diagnostics and verify guarded
shutdown before removing the test profile. Here the client exited 0, released the
session lock and left no sockets under the disposable profile. Android Settings, picker,
share targets, focus and local copies require the phone UI. Super+V
requires the desktop Mirror window.

```sh
umask 077
work=$(mktemp -d) || exit 1
uname -m
pacman -Q qt6-base qt6-wayland qt6-multimedia qrencode zbar
omalauncher version
omalauncher --help
for scheme in harbor omaq; do
  xdg-mime query default "x-scheme-handler/$scheme" | wc -c
done
for entry in /dev/video* /dev/media* /sys/class/video4linux; do
  if test -e "$entry"; then echo exposed; fi
done
```

Version listed location, calendar, airpods, battery, environment, steps,
notify, share, folders, ls, get, put, pick, devices and version. Help
also describes sync. No generic scanner, result callback or wake lease.
Help maps 2 to arguments, 3 to denied and 4 to unavailable or timeout.
For picker and chooser tests use only synthetic content and check the
destination after each attempt. The tagged
[PhoneBridge](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/kotlin/dev/omalauncher/linux/PhoneBridge.kt)
maps an empty pick and the 110-second selection timeout to the same
error. It grants read access to FileProvider URIs and returns success
when it starts the chooser. Deleting the source immediately could
race the receiver. Treat returned paths as untrusted data.

```sh
mkdir -m 700 "$work/pick"
omalauncher pick "$work/pick" >/dev/null 2>&1
echo "picker exit $?"
find "$work/pick" -type f -printf . | wc -c
head -c 12 /dev/urandom | base64 > "$work/Harbor-check.txt"
omalauncher share "$work/Harbor-check.txt" >/dev/null 2>&1
echo "chooser exit $?"
```

For the success case create one uniquely named synthetic QR PNG in
Android Download with exclusive creation. That test source reported
0660 through proot, so keep invitation material out of this location.
Repeat pick with this file, compare bytes and decoded output privately,
then use Android Files to share the same fixture to Linux only.
Check the exact synthetic basename in Linux Downloads before and after.
After returning, compare only test files to their synthetic originals,
then remove the test files and private work directory when idle. Use `rmdir "$work/pick" "$work"` from outside the directory after all probes.

Inspect the live registry using a Wayland registry listener and one
display round trip. Check for idle inhibition before attempting a lease.

Qt Multimedia import initially failed. Download-only pacman with an
isolated cache and refreshed scratch database resolved a mirror timeout
and stale dependency. Extract verified packages under scratch with
bsdtar, set LD_LIBRARY_PATH to the extracted usr/lib and QT_PLUGIN_PATH
to its qt6/plugins for the probe only. In a QCoreApplication with
QT_MEDIA_BACKEND=ffmpeg, count `QMediaDevices::videoInputs().size()`
and check the process mappings for libffmpegmediaplugin. Never print
device names. No reason to ship this stack for image import.

The base package query lacked qrencode and zbar. The private 2B ARM64
cache supplied qrencode 4.1.1 and zbarimg 0.23.95. Set `p` to its
extracted usr directory in a subshell. This equivalent offline check
never prints the generated payload.

```sh
export PATH="$p/bin:$PATH" LD_LIBRARY_PATH="$p/lib"
export HARBOR_QRENCODE="$p/bin/qrencode" MAGICK_HOME="$p"
export MAGICK_CONFIGURE_PATH="$p/share/GraphicsMagick-1.3.50/config"
export MAGICK_CODER_MODULE_PATH="$p/lib/GraphicsMagick-1.3.50/modules-Q16/coders"
cd "$work" || exit 1
python - <<'PY'
from pathlib import Path
import os, secrets, subprocess as sp
f = Path("probe.png")
def read():
    return sp.run(["zbarimg", "--raw", "-q", str(f)], capture_output=True)
try:
    data = secrets.token_hex(72).encode()
    sp.run(["qrencode", "-o", str(f), "-s", "6"], input=data, check=True)
    result = read()
    assert result.returncode == 0 and result.stdout.rstrip(b"\r\n") == data
    assert f.stat().st_mode & 0o777 == 0o600
    f.write_bytes(os.urandom(64))
    result = read()
    assert result.returncode == 1 and not result.stdout
finally:
    f.unlink(missing_ok=True)
child = sp.Popen(["qrencode", "-o", str(f)], stdin=sp.PIPE)
try:
    child.terminate()
    status = child.wait(timeout=5)
    assert status == -15 and not f.exists()
finally:
    if child.poll() is None:
        child.kill()
        child.wait()
    child.stdin.close()
    f.unlink(missing_ok=True)
PY
```

Observed exact match (0), invalid bytes (1, empty output), termination
before input (SIGTERM, no output). Mid-write cancellation, hostile
dimensions and ambiguous symbols still need #29 tests.

For #6 retain the [base helper and Qt prerequisites](SLICE-0-FEASIBILITY.md).
Current helper PNG output needs qrencode and libpng at runtime. Phase 2
also needs zbarimg and its GraphicsMagick PNG modules and configuration.
These command-line test tools need not be invoked by an in-process mobile
build. Verify actual ARM package dependencies, including transitive
tools, on clean install. Check library availability, image plugins and
an offline fixture on upgrade. Preserve text entry if QR is unavailable.

## Proposed journeys and review gates

- **Desktop ↔ Pixel.** For desktop to Pixel, create once, transport the
  link privately, paste into Use an invitation, review and Add. Mirror
  needs the focused destination and Super+V. For Pixel to desktop,
  copy privately into the desktop confirmation field. QR on either
  screen helps only with a verified reader on the receiving side.
- **Phone ↔ phone.** Issuer chooses Show my QR code. Recipient uses an
  external scanner that can copy plain text, switches back, pastes,
  reviews and taps Add. If copying fails, transfer a file privately or
  use text. The app switch and possible clipboard retention are costs.
  No second-phone results. Confirm the spare Pixel model (possibly 7a)
  and install Omalauncher before testing both directions. OnePlus 12
  is optional.
- **Same phone.** Import QR image → select one image → offline decode →
  review → Add. A Linux-only chooser needs a Linux-accessible copy first.
  Sharing into Downloads adds a second selection and manual cleanup.
  Warn about persistent copies before export. Never remove the original.

**Decisions for #29.** Approve in-memory rendering and a bounded,
QR-only decoder after packaging review. Define byte, pixel and time
limits before allocation. Reject multiple candidates, malformed input,
group or device operations. Require explicit creation, five minutes for
new in-person invitations and 24 hours for remote ones where supported.
Reuse the same invitation, warning, approval policy and countdown across
views. Confirm revoke or replacement and await helper confirmation.
Keep a black-on-white quiet zone through rotation. Invalidate on lock,
profile or verification change, expiry, consumption, pending claim or
revocation. Bind asynchronous work to the verified helper instance,
profile, request and current invitation or import flow. Ignore late
results. Clear buffers and owned staging on every exit and recover only
provably owned stale files after restart. Preserve [authenticated IPC and
guarded shutdown](ARCHITECTURE.md), explicit Add and safety comparison.

**#30.** Prefer a reusable launcher contract for a foreground,
user-initiated scan or single document. Request only the needed
permission at the action. Return bounded bytes privately once to the
initiating caller with a request ID and distinct cancel, denied, timeout
and unavailable outcomes. Restore focus, drop results on disconnect,
and avoid clipboard, logs and shared files. For export, scope read
access to the selected target and define when it ends. For wake, bind
a short lease to the visible window and release on hide, disconnect,
timeout or exit. No upstream request submitted.

Until verified, retain Linux text and image paths. Test permission
denial, return after lock, stale callbacks, expiry, replacement, reuse,
decline then fresh invite, keyboard-open rotation, restart and two-way
messaging on disposable peers. Measure app switches, manual copies,
failed attempts and time before reconsidering a companion. No companion
or implementation work in this slice.
