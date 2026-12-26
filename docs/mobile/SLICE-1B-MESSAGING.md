# Harbor Mobile direct messaging

[Issue #3](https://github.com/MayberryDT/harbor/issues/3) extends the standalone
Qt client from #19 (`a53afb2`). The helper, desktop plugin and protocol are unchanged.

## Build and run

On the Pixel 6 in Omalauncher, keep builds and tests serial. Android ended
the first session during overlapping verification. Temporary output disappeared.
The recovery build used a private user cache outside the checkout.

```sh
umask 077
b="$HOME/.cache/harbor-1b"
make -j1 helper
cmake -S mobile -B "$b" -DHARBOR_TEST_HELPER="$PWD/helper/omaq"
cmake --build "$b" -j1
ctest --test-dir "$b" -j1 --output-on-failure
cmake --build "$b" --target harbor-mobile_qmllint -j1
make -j1 arch
python -I tests/cli_arch_test.py
python tests/cli-pty.py
python -m unittest discover -s tests -p '*test.py'
sh tests/no-signal-build.sh
```

Use only the paired disposable profile from [Pixel verification](PIXEL6-VERIFICATION.md).
Keep the launcher Wayland environment. If the launcher died and left a stale
socket, follow the documented CLI recovery path and quit with `:quit`. Leave
the IPC files and saved profile intact.

```sh
QT_QUICK_BACKEND=software "$b/harbor-mobile" --dev-profile slice0b --helper "$PWD/helper/omaq"
```

## What the client can establish

- A verified helper snapshot supplies the local identity. The complete friend
  list binds a contact key to its current decimal handle. Requests carry both.
  A fresh ID correlates each history request and send. Protocol 17 omits keys
  on failures, so only the matching outstanding request under the current
  mapping can change that row. Reconnect invalidates those requests.
- Drafts survive switching contacts and reconnect within the same unlocked
  identity. They disappear on exit, lock, identity change or removal. The
  composer accepts multiline plain text up to 65,536 UTF-8 bytes. The JSON
  reader accepts tabs and newlines but rejects other escaped control characters.
  The serialized request including newline must fit 395,264 bytes. Incoming
  frames are bounded by the helper's 8 MiB client output capacity.
  The composer blocks the temporary image path pattern inserted by the
  launcher keyboard, even inside a multiline draft. The user can remove
  the path or use Unicode emoji. Harbor does not open the image.
- A queued socket write means pending. An outgoing echo supplies the message
  ID and sent state. Only receipts or stored receipt evidence advance to
  delivered or read. A successful send with failed history persistence shows
  **Not saved**. The helper's failure flag alone cannot prove peer delivery.
  A definite rejection shows **Failed**. Timeout or loss of IPC leaves
  **Send uncertain**. Copying the text to an empty draft requires user action.
  No automatic resend occurs. History lacks request IDs, so an unknown send
  cannot safely be matched to a saved row by text or time alone.
- The window requests a read only while active, visible, on the loaded chat
  and at the bottom. Unread growth blocks the request until the corresponding
  incoming row arrives. The helper owns the resulting unread count.
- The view follows the latest messages until the user scrolls away. A new
  arrival then offers a jump back. The composer uses a bounded scrolling
  text area and accounts for a reported keyboard rectangle. Landscape typing
  hides the tab bar and reduces spacing. Back stays available.

## History boundary and proposed follow-up

`omaq_message_history` in `helper/message.c` clamps requests to 50.
`helper/omaq.c` exposes a tail without a cursor. The client reveals the
latest 15 first and then up to 15 more at a time within that result.
Live arrivals and unresolved local sends can extend the displayed list.
The app never reads history storage. The test links the helper's C history
functions against a temporary directory, appends 56 rows and requests 100.
The expected result is rows 6 through 55 in append order.

For separate review, advertise an optional history cursor capability. Let
the helper assign durable per-conversation append sequence numbers, including
a deterministic backfill in storage order. Return an opaque exclusive
`before` cursor bound to the identity, stable contact, history generation
and snapshot high-water mark. Use sequence order even for equal timestamps.
Reject expired cursors after clear or retention, deduplicate by message ID
and preserve the existing tail for older clients and helpers.

## Verification on 26 December 2026

Tested code `6e17c14e625e7d52338f7392b99d12d3626d1baa` on Pixel 6,
Arch Linux ARM under proot, Qt 6.12.1. The recovery run built the Tox and
Signal helper and passed helper hardening. Mobile QML lint completed without
warnings. All five CTest targets passed with no skips.

| Target | Evidence |
| --- | --- |
| protocol_test | Fragmentation, framing errors, invalid UTF-8 and bounded input |
| client_test | Private socket checks, authentication, fresh reconnect requests, controller draft restoration with a changed handle and lock invalidation |
| contact_test | Atomic contact snapshots, stale generations, selection and key changes |
| conversation_test | Tail boundary, Unicode byte limit, history/live and echo overlap, split unread events, read gating, failures, receipts and uncertainty after disconnect |
| helper_test | Fresh temporary profiles, startup and shutdown guards, CLI coexistence and real helper rejection of unbound history and send requests |

The automated helper test has no paired friend. Synthetic receipt progression
does not establish that a physical desktop received or read a message.

### Other checks and limitations

Before the interruption, `make test` stopped at ASan memory mapping before
the shared test suite could run. Phase 2 stopped at QR generation with
`qrencode` and `zbarimg` absent. Phase 8 reached the chmod-based storage
fault case and failed to observe the required post-delivery history error.
The cause remains unverified. Repeat the sanitizer and fault checks on a
supported host. Desktop QML lint reported missing Quickshell imports before
the interruption. No complete desktop lint result survived. The Omarchy
validator was unavailable. No packages were installed.

The serial recovery run also passed `make -j1 arch`, CLI architecture, CLI
PTY, all 163 Python tests and the no-Signal build guard. Compiling the
history test emitted a discarded-const warning in existing
`helper/store.c:451`. The production helper source was unchanged.

### Device follow-up

The initial mirror session used `6e17c14`. The user reported that some
keyboard images inserted a local path as text. Commit `373515c` blocks
this pattern. The new test covered a plain path, an embedded file URL
and a multi-codepoint Unicode emoji. All five CTests and mobile QML lint
passed after the fix.

The reopened build used `d9ed6c37e44e688ff5f61987f448e3dd8f056a1b`.
It includes the keyboard guard, compact landscape layout and recovery after
an invalid contact snapshot. The controller test verifies that an invalid
snapshot hides the draft and a later valid mapping on the same verified
session restores it with a fresh history request. The serial ARM64 build,
all five CTest targets with zero skips, mobile QML lint, both architecture
checks, CLI PTY, 163 Python tests and the no-Signal guard passed again.

The final presentation change in `9b73c4734d7f1f657851aab24e8075860658c941`
dims the disabled Send button and adds an explicit warning and accessibility
description. The serial build, five CTest targets, mobile lint and architecture
check passed on that revision.

### Paired device

After the restart, a profile probe found a stale socket. The normal CLI
startup recovered the disposable profile and `:quit` closed it cleanly.
The GUI launched using the verified launcher socket and software rendering.
The app process stayed up and the helper's private socket became reachable.
These observations establish process startup only.

| Manual check | Result |
| --- | --- |
| Open the contact, presence, recent history and Back | Passed by user observation on the Pixel mirror |
| Pixel to desktop | Arrival confirmed. Pixel showed **Delivered**. Exact count and other states unconfirmed. |
| Desktop to Pixel | Live arrival confirmed. Desktop CLI showed a read checkmark with the chat open. |
| Portrait keyboard, multiline paste, editing, latest message and Send | Passed with text and smileys. Image-based keyboard input exposed a local path on the initial build. |
| Image-based keyboard input on the reopened build | Warning shown and sending blocked. User found the disabled state hard to see on `d9ed6c3`. After a second guarded close and launch of `9b73c47`, the user confirmed that the dimmed button and **Send disabled** warning were clear. |
| Landscape rotation with the keyboard open | Functional but too cramped on the initial build. On `9b73c47` the user confirmed that the compact layout was usable with the latest message, a short draft, Back and Send visible together. |
| Reading older messages | Passed. The view stayed in place and showed **New messages**. Desktop arrows stayed dim until the user tapped the button in one trial and scrolled down to the new message in another. |
| Diagnostics | Double arrows appeared dim immediately and brightened only after returning to chat. The desktop CLI legend identifies this as Delivered then Read. |
| Android app switching | Passed on `d9ed6c3`. Desktop double arrows stayed dim while Harbor was in the background and brightened only on return to the Pixel chat. |
| Contacts with no chat selected | Passed. The correct contact showed unread activity and the desktop arrows stayed dim. Opening the chat cleared the unread count and brightened the arrows. |
| Guarded close and reopen with saved history | Diagnostics close passed. The private socket disappeared. On reopen the user saw each message once and the outgoing state was **Read**. |
| Desktop peer reconnect | Passed. After the desktop CLI quit and rejoined, one Pixel send arrived exactly once and no earlier sends repeated. |

The peer reconnect exercised network presence changes. A local IPC disconnect
during an outstanding send was covered by automated fixtures only.

The desktop legend in `cli/omaq_connect/modals.py` and rendering in
`view.py` use a single arrow for Sent, dim double arrows for Delivered and
bright double arrows for Read. The Diagnostics observation included the
brightness transition. The first live reply was described as a checkmark.

Use the paired desktop CLI as the peer and the GUI for every phone-side
exchange. Record only outcomes and the states actually observed. Leave
manual acceptance and merge to the maintainer.
