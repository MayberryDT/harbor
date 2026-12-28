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
| Add | Direct kind rejects a parsed group before the group path. No device operation or speculative redemption. An existing friend requires a matching saved Ratchet pin. Established duplicates return `invite.existing` and a fresh list. See the retry conditions below. |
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

## Review follow-up on 28 December 2026

The review covers [PR #27](https://github.com/MayberryDT/harbor/pull/27#issuecomment-8125611672).
The code under test is `4cb0f9913d97796d49c6b2770dd33db4eca68095`.

### Decline and fresh invitation

With a clean build of `d12d831`, two disposable helpers completed the first
approval request and decline. The recipient restarted with one offline
contact. Adding a fresh link returned `invite.existing`. The issuer received
no second claim within 180 seconds.

A guarded Add now requires a different invitation, matching saved pin,
an outgoing rendezvous record, no Signal session and a Tox peer that has
never connected before replacing the pending transport. Expired attempts
retain a bounded marker without the token. A missing record, including one
already pruned by an old helper, cannot establish eligibility. A temporary
pin read failure blocks sending and preserves the record. An interrupted
replacement leaves a marker until the native save completes. Recovery
requires an explicit Add. The stable contact, pin and history stay in place.

The issuing helper clears Tox's cached requester on decline by creating
and deleting a temporary outbound slot before any iteration or save.
It skips existing friends. Both ends should use the revised helper.
A remote decline still has no dedicated event.

### Safety code and connection status

Open a direct conversation and choose **View safety code** (**Safety** in
compact landscape). The verified client requests the current handle and
stable key with a fresh request ID. The helper checks that mapping. Its
reply omits the key, so the client checks the complete pair in the code
as well as the request, handle and verified session. Dismissal, loss of
selection, remapping, lock or disconnect clears the in-memory result.
Standard invitations still need no comparison.

Only a current matching online or away contact shows **Connected**.
An offline contact shows **Offline**. Losing the mapping dismisses
the completion screen. A later snapshot cannot restore a stale code.

### Verification at the revised SHA

- **Real helpers on ARM64.** The serial build, helper hardening, mobile
  build, QML lint and all seven CTests passed. The relay test confirmed
  decline, recipient restart, one retained offline contact, rejection of
  a damaged address and changed pin, and idempotent original-link reuse.
  Explicit fresh Add produced a second request with matching safety data.
  The old decision failed, approval succeeded, each peer had exactly one
  contact and messages arrived both ways. With the issuer stopped, the
  restarted recipient reused its established contact for a different link.
  The separate three-peer exchanges passed both policies and decline.
  In a separate disposable two-helper check, a 300-second link was rejected
  with `invite_expired` after 301 seconds of wall-clock time.
- **Real helper with Qt controller.** Pending safety data could be requested
  after navigating away and after restarting the recipient. The draft
  survived duplicate navigation. Revoke and replacement ordering passed.
- **Simulated IPC and offscreen Qt.** Tests rejected late replies after
  selection changes, handle reuse, dismissal, lock and reconnect. They
  exercised offline, online, away, missing, invalid and remapped contacts
  and recovery without reviving a code. Action bounds passed in portrait
  and compact landscape. Cancellation used synthetic input.
- **Shared checks.** Both architecture checks, CLI PTY, no-Signal rejection,
  direct invite fingerprint, nonblocking invite, redeem feedback, Phase 2
  and diff checks passed. All 163 Python tests passed on rerun after the
  previously intermittent CLI theme reload failure.
- **Baseline limitations.** The initial native run stopped on four fixtures.
  Fresh default builds of `tests/omaq_test` on both the PR and an archive of
  `dc4062f` failed during ASan memory mapping. Rebuilding the target on both
  with `make -j1 -B SANFLAGS=-fsanitize=undefined tests/omaq_test` and running
  it produced the same four failures covering unread receipt history open,
  direct state home cleanup, reused handle binding and the removal journal.
  Phase 8 stopped at the previously reproduced post-delivery history
  failure check. Repeat sanitizer and storage checks on a supported host.
- **Physical Pixel 6 retest.** Dennis pasted the current desktop approval
  link directly into the invitation field and verified it before Add.
  The desktop showed a pending request. With approval still pending,
  Dennis closed Harbor. The same disposable Pixel profile was reopened.
  Both contacts persisted. Dennis confirmed that the full safety code
  retrieved through **View safety code** matched the desktop request
  and that messages arrived in both directions after approval.
- **Scope of the retest.** The mirror's Paste button used an earlier
  clipboard entry. Explicitly pasting the current link added a second
  desktop identity. Same-peer retry after decline remains verified by
  the automated relay test only. Dennis confirmed the desktop revoke
  prompt, but rejection of the revoked link was not tested physically.

### Physical retest procedure

Use the separate Pixel and desktop fixtures below. Keep the desktop CLI
running throughout. Issue `:invite`, paste privately on Pixel, cancel and
confirm that no contact appeared. Paste again and tap Add. On desktop use
`:requests` and `:decline`. Keep the offline entry. Issue a fresh `:invite`
and explicitly add it on the same Pixel profile. Leave the second request
pending, open chat, close through Diagnostics and reopen the same Pixel
home. Compare the entire code privately using **View safety code** and
`:requests`. On mismatch decline and stop. If equal, use `:accept`, verify
one contact per side and exchange a message each way. Separately check
replacement, revocation, five-minute expiry and rotating with the keyboard
open. Report observations only.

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

## Earlier physical evidence on 27 December 2026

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

The [28 December retest](#review-follow-up-on-28-december-2026) covers full
safety comparison after restart. Physical checks still open include
same-peer retry, cancellation, revoke and replacement behavior, five-minute
expiry and keyboard-open rotation. On a mismatch, decline and stop.
Report observations only.
Keep links, identities and codes private.
