# Mobile direct invitations

## Contract review at dc4062f

The desktop Service opts into bearer consent with accept=true. CLI :invite
omits accept, retaining approval. Both use request for create/revoke and id
for redeem/decide. The helper returns request on invite, invite.redeemed,
contact.decided and correlated error events. Status broadcasts invite
(url, Unix expires in seconds, bearer), then direct request (key, safety)
and request.conflict. These can precede the verification probe. Successful
redemption precedes the friend list, while acceptance follows its list.
A local addition cannot prove remote acceptance. Remote rejection, expiry
after submission, use or revocation may all look like an offline contact.
Issued invitations and pending claims live in the running helper.

The original parser accepts both schemes and group links. Generic redemption
can join the group flow. Direct creation overwrites the current link,
revocation is unconditional, and key-only decisions cannot distinguish
successive invitations claimed by the same peer. contact_exists supplies
neither a key nor a pin comparison. No preview establishes a nickname.
Device onboarding reuses direct links with an explicit device operation.
A direct URL alone cannot establish the sender's intent.

## Implementation and compatibility

The matching Tox and Signal helper advertises `guardedDirectInvites`.
The new checks in `f694a48` use existing parser fields. Old clients retain
their existing operation shapes. Mobile keeps messaging available with an
older helper and disables contact mutations until the guard is available.

| Operation | Guard |
| --- | --- |
| Create | Explicit `replace=false` fails if a live invitation already exists. Only `bearerInvites=true` permits requesting standard consent. Approval omits accept. |
| Revoke | Direct kind and the exact displayed link must match a live, unclaimed direct invitation. Replacement waits for the matching empty revoke result, then issues a guarded create. |
| Add | Direct kind rejects a parsed group before the group path. No device operation or speculative redemption. An existing friend requires a matching saved Ratchet pin. The helper returns `invite.existing` and a fresh list. |
| Decide | Echo the exact issued link and the claimant key. The helper checks expiry and the announced pending claim. A recorded conflict prevents guarded acceptance. A mismatched code offers an explicit decline. |

No change to bearer grants or the underlying safety code. Compare the entire
code privately. The app does not identify a sender from pasted data.
Clipboard copy is a request to Qt. The Android bridge can fail independently.
Show link, manual entry and ordinary paste remain available. No automatic
clipboard read, disk cache of links, QR, link dispatch or Android share action
was added. Platform integrations remain in #25.

The controller stages bounded status events under the Slice 2A probe.
The invitation model holds a single mutation in memory. A disconnect or
deadline discards it, leaving only an unconfirmed notice. Reconnect obtains
a new snapshot. A contact appears only from a published friend list.
The redemption screen distinguishes local addition from presence. A verified
duplicate reopens the existing chat. Neither path treats a transport handle
or nickname as proof.

## Reproduction

From this checkout on the Pixel, with private disposable profiles only,
run serially. The network test requires relay access and never prints frames.

```sh
umask 077
b="$HOME/.cache/harbor-2b"
mkdir -p "$b"
make -j1 helper
sh tests/helper-hardening.sh helper/omaq
cmake -S mobile -B "$b" -DHARBOR_TEST_HELPER="$PWD/helper/omaq"
cmake --build "$b" -j1
cmake --build "$b" --target harbor-mobile_qmllint -j1
ctest --test-dir "$b" -j1 --output-on-failure
python tests/mobile-invitations.py helper/omaq
make -j1 arch
python -I tests/cli_arch_test.py
python tests/cli-pty.py
python -m unittest discover -s tests -p '*test.py'
sh tests/no-signal-build.sh
make -j1 test
./tests/phase2.sh
./tests/phase8.sh
git diff --check origin/main
```

For each unpaired Pixel fixture use a fresh temporary HOME. Reuse that
same directory for the restart only. Preserve the Wayland session and
launcher runtime for the single-process lock. Close through Diagnostics.

```sh
pixel=$(mktemp -d "$b/p.XXXXXX")
mkdir -p "$pixel/.local/share"
HOME="$pixel" QT_QUICK_BACKEND=software "$b/harbor-mobile" --dev-profile slice2a --helper "$PWD/helper/omaq"
```

On the desktop, from a matching plugin or checkout with a built helper,
use a separate private directory per peer. This invocation disables the
terminal QR renderer in that process because it otherwise passes the link
to an external command. Keep links and codes outside reports and chat.

```sh
umask 077
p=$(mktemp -d)
mkdir "$p/home" "$p/state" "$p/runtime"
env HARBOR_HOME="$p/home" HARBOR_STATE="$p/state" XDG_RUNTIME_DIR="$p/runtime" \
  python3 -I -c 'import runpy,sys; m=runpy.run_path("cli/omaq.py"); sys.modules["omaq_connect.app"].qr_lines=lambda text: []; sys.exit(m["main"]([]))'
```

## Automated evidence on 27 December 2026

At `ac629e257347756af4ac898affdbe7eb55d70385`, the ARM64 Pixel build
with Qt 6.12.1 passed helper hardening, the seven CTest targets and mobile
QML lint with no warnings. Both architecture checks, CLI PTY, 163 Python
tests and no-Signal rejection passed. The Python suite passed initially
and on final rerun. One intervening run failed the CLI theme reload test.
Running that single test ten times on unchanged dc4062f reproduced two
failures and eight passes.

- Real helper and mobile controller fixtures checked the default day and
  five-minute lifetime, approval policy, reconnect and redisplay,
  replacement, explicit redemption of a legacy scheme, local addition,
  persisted contact after restart, verified duplicate reuse, changed
  Ratchet pin, malformed input, group rejection and expiry.
- Three disposable native helpers exercised standard auto-accept,
  approval after matching safety data, decline, stale revoke and decision,
  refused overwrite, and two-way messages on both accepted pairs. This
  test runs on one device and requires real network connectivity.
- Simulated Qt IPC checked split status, hidden pre-probe claims, stale
  responses, verification failure, lock and profile isolation. Model tests
  covered capability fallback, double submission, conflict, mismatch,
  correlation, timeout without replay and stale code removal. Offscreen
  Qt exercised explicit paste and copy with synthetic content, cancellation,
  and field and Add bounds at 300 × 540 and 1200 × 91. Offscreen clipboard
  evidence does not establish Android clipboard behavior.
- Phase 2 passed after providing qrencode, zbarimg and GraphicsMagick
  dependencies from a private package cache. Set HARBOR_QRENCODE, PATH,
  LD_LIBRARY_PATH, MAGICK_HOME, MAGICK_CONFIGURE_PATH and
  MAGICK_CODER_MODULE_PATH for those extracted tools. The first attempts
  failed on missing qrencode and decoder configuration.
- Default `make -j1 test` stopped before test execution because AddressSanitizer
  could not mmap its runtime. `make -j1 -B SANFLAGS=-fsanitize=undefined test`
  stopped on five checks in omaq_test. The same five failed when rebuilding
  that target from a separate archive of `dc4062f` with the same SANFLAGS.
  They cover unread history open failure, direct-state home temp cleanup,
  reused handle binding and two sound removals. A supported Linux host
  still needs to run the full sanitizer suite. Omarchy validation is
  unavailable in this session.
- Phase 8 stopped at the post-delivery history failure check on both the
  branch and a separate `dc4062f` build. The fixture uses chmod 400 to
  force a failed write. A separate disposable file remained writable after
  that mode change here. The later receipt checks therefore remain open.
- `sh tests/direct-invite-fingerprint.sh`, `sh tests/nonblocking-invite.sh`
  and `sh tests/redeem-feedback.sh` passed. `sh tests/protocol-compat.sh`
  initially lacked Quickshell. With private Quickshell 0.3.2 the fixture
  timed out as incompatible on both this branch and unchanged `dc4062f`.
  It expects acceptance of protocol 7 while Service.qml requires 17.
  Quickshell warned about its Qt 6.12.0 build on the 6.12.1 runtime.

## Physical evidence

Dennis saw the invitation choices on the Pixel mirror and opened a fresh
desktop client directly with Python from the installed plugin directory.
The desktop command alias was unavailable. The first mirror launch was a
development build before the review fixes for code clearing, mismatch
decline and uncertainty feedback. No production plugin was synchronized.

Pixel to desktop with the standard policy succeeded. Dennis confirmed Copy,
a temporary waiting-for-acceptance message in the desktop CLI, a Friend 0
entry on each side and successful messages in both directions. No approval
was reported. The CLI wording can be misleading for bearer links.
After closing and reopening the same temporary Pixel home with the
reviewed build, Dennis confirmed the contact and earlier messages were
still visible. The helper socket disappeared on clean close before
starting a second, fresh temporary home.

Desktop to Pixel used two fresh fixtures. Dennis confirmed the desktop
invitation could be pasted on Pixel, the desktop accepted the request and
messages arrived in both directions. This exercised CLI-issued approval
consent with the reviewed mobile build.

After a second Pixel restart Dennis exercised redemption and simulated
mismatch. Dennis confirmed that declining cleared the request on Pixel,
preserved the original chat and added no new contact. The new desktop
receiver showed Friend 0 offline and the pair
could not exchange messages. That is consistent with a local addition
without remote acceptance. The desktop receives no explicit decline
event, so offline status by itself cannot prove a decline.

Physical checks awaiting separate confirmation include full safety code
comparison, cancellation, revocation, wall-clock expiry and keyboard-open
rotation. On a mismatch, decline and stop. Report observations only.
Keep links, identities and codes private.
