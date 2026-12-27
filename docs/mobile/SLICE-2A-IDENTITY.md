# Harbor Mobile identity and profiles

[Issue #23](https://github.com/MayberryDT/harbor/issues/23) is the first child
of [#4](https://github.com/MayberryDT/harbor/issues/4). The implementation starts
at `7053274` (PR #22). The existing-only helper change is isolated in
`7660d1c`. The first mobile implementation was tested at `b2610a7`.
See the [review follow-up](#review-follow-up) for the current checks.

## Startup and consent

The original `main.cpp` called `connectHelper()` on startup. After a missing
socket, `HelperManager::launchIfAbsent()` could start the helper on empty
private directories. Native startup runs identity guard preflight, then
`start_backend()`, `load_tox()`, `omaq_identity_load()` and `omaq_tox_open()`.
With no save and a fresh guard result, Tox initializes and saves an unnamed
identity. The pre-change real-helper test confirmed a save survived shutdown.
A connection attempt alone cannot safely discover whether setup is needed.

The development client accepts one explicit profile and an absolute helper
path. A launcher runtime lock allows one mobile process in that session.
Each profile owns a separate home, state and helper runtime under
`~/.local/share/harbor-mobile-<name>`. The GUI retains the launcher Wayland
environment. Nicknames never select directories. Contacts and drafts live
in the selected controller and require an authenticated identity and stable
contact mapping. The switcher, migration, invitation workflows, device linking
and production activation remain outside this slice.

- `slice0b` opens the existing paired test profile only.
- `slice2a` and `slice2a-locked` allow setup only with an absent root and a
  valid helper. Cancel closes without creating the root. Create claims it
  exclusively and authorizes one helper launch. Partial roots require review.
  Never delete a profile or its socket to retry.
- Existing profiles require private directories, a private nonempty primary
  save and presence record, and no unresolved primary durability marker.
  Only the helper interprets identity data. The client sets
  `HARBOR_REQUIRE_EXISTING_IDENTITY=1` for existing launches so even a save
  lost before native open cannot trigger initialization. Use the matching
  helper build for both CLI and mobile launches. The rebuilt helper also
  requires a save on passphrase unlock regardless of the environment.
  An already running older helper does not gain this protection from a
  mobile client update.
- The verified status handshake supplies lock state and nickname. Unlock
  submits a masked passphrase once over verified IPC, clears the field,
  and requires a new handshake before displaying contacts. A locked helper
  may decline guarded shutdown because group state is unknown. Reopening can
  attach to it. The client never forces shutdown of an adopted helper.
- Profile sends a single correlated nickname change. The helper applies its
  1–18 character rule and persists the result. Timeout triggers a fresh
  authenticated status check. No passphrase is saved by the app.

## Reproduce on Pixel 6

Use a private cache and run each step serially from the checkout.

```sh
umask 077
b="$HOME/.cache/harbor-2a"
mkdir -p "$b"
make -j1 helper
sh tests/helper-hardening.sh helper/omaq
cmake -S mobile -B "$b" -DHARBOR_TEST_HELPER="$PWD/helper/omaq"
cmake --build "$b" -j1
ctest --test-dir "$b" -j1 --output-on-failure
cmake --build "$b" --target harbor-mobile_qmllint -j1
make -j1 arch
python -I tests/cli_arch_test.py
python tests/cli-pty.py
python -m unittest discover -s tests -p '*test.py'
sh tests/no-signal-build.sh
git diff --check origin/main
```

From the launcher's Wayland session, use one profile per run.

```sh
QT_QUICK_BACKEND=software "$b/harbor-mobile" --dev-profile slice2a --helper "$PWD/helper/omaq"
```

For an unlock check use a separate disposable identity protected privately
through the helper. The existing CLI offers `:identity protect` on the
selected disposable profile. Never put the passphrase in a command or report.

## Initial automated results

On 27 December 2026, the serial ARM64 build on the Pixel passed at
`b2610a7448630b3ec8d6e063e9e1e5f89c70cfc9` with Qt 6.12.1 and the real
Tox and Signal helper. All seven CTest targets passed. Mobile QML lint
reported no warnings. Helper hardening, architecture checks, CLI PTY,
all 163 Python tests, the no-Signal build rejection and diff checks passed.

- Real helper fixtures exercised cancellation, an interrupted directory
  claim, a missing helper, existing-only startup with an empty home,
  duplicate Create and Save actions, invalid names and alternating separate
  runs of two profiles with independent persisted nicknames.
- A separate helper process protected a disposable fixture using a generated
  passphrase via stdin. After restart, the test cancelled a locked session,
  reattached, tried an incorrect passphrase, suppressed a concurrent attempt,
  unlocked, verified fresh status and requested guarded shutdown.
- The IPC fixture rejected stale nickname replies and checked draft recovery
  after a verified mapping. Offscreen Qt tests checked the profile and
  unlock fields at 300 × 540 and 1200 × 91, masked input, field clearing,
  editing across unrelated updates and existing chat layouts.

## Pixel 6 observations

On 27 December 2026 the user saw setup and closed it with Cancel. The
profile root remained absent. Reopening showed setup again and Create
opened empty Contacts.
The user saw inline validation for a 19-letter nickname and confirmation
when saving a shorter one. During this session an offscreen second mobile
process targeting the other disposable profile exited with status 2 and
left its root absent.

The user confirmed the nickname field and Save nickname remained usable
with the keyboard open through landscape and portrait rotation. After
Diagnostics → Close Harbor, the helper socket disappeared. The user
confirmed that restarting the same profile retained the saved nickname.

A separate local Qt fixture prompt created an independent test identity
only after the user entered and repeated a disposable passphrase privately
and selected Create. The prompt passed the protection request to the
helper through stdin and exited before the mobile unlock test. It is a
test utility outside the repository. The user confirmed the app masked
and cleared an incorrect entry, reported the error and kept Contacts
hidden. The correct entry opened empty Contacts. The app closed through
Diagnostics and the socket disappeared.

The paired `slice0b` socket was stale at intake for this check. The
[profile probe](profile-status.py) found no live marker PID and could
not connect. The existing CLI started the matching helper with the
existing-only option and the original disposable home, state and runtime.
The socket became reachable. After `:quit` the CLI exited successfully
and the socket disappeared before the mobile launch. The user confirmed
that the same contact and earlier messages were intact. Closing through
Diagnostics removed the socket. No new message exchange was tested.

The initial Cancel check used a development build before the final layout
and launcher lock changes. The subsequent Create and edit checks used the mobile source in
`b2610a7`. The [existing production limitations](PIXEL6-VERIFICATION.md#scope-and-outstanding-verification)
remain. The shared sanitizer suite and desktop checks were not repeated.

## Review follow-up

[PR #26 review](https://github.com/MayberryDT/harbor/pull/26#issuecomment-8118917785)
covered four cases at `4e9d412`.

1. **Missing save during unlock.** The original helper reproduced the
   failure on the Pixel. After the mobile client attached to a locked
   helper with the startup variable removed, moving the encrypted save
   aside inside a temporary fixture allowed unlock to write a new save.
   Native fix `aee60a0` rejects that open. The test verifies no replacement
   before or after process exit, unchanged presence bytes, no Ready state
   or contacts, and successful restoration and restart. The restored
   fixture still rejects an incorrect passphrase and accepts the correct one.
2. **Status ordering.** A clear primary event can precede a migration error.
   Mobile now sends an instance-bound probe after the authenticated
   snapshot. The helper processes operations serially. Its reply follows
   the entire status response on the same socket. A fresh matching probe,
   a clear primary result and a rechecked peer release the initial friend
   list and unread updates. Verification expires after five seconds.
   Disconnect, lock, error or overflow discards staged events. The split
   IPC test monitors transient UI state and outgoing requests during
   delayed uncertainty and migration errors, rejects old probe IDs and
   other instances, and verifies healthy reconnect.
3. **Partial nickname success.** Only the matching group-sync error confirms
   the submitted local name. The broadcast alone cannot finish a save.
   Socket tests replay the two events and unrelated replies. The render
   test reopens Profile both before and after confirmation and checks the
   local name and group warning.
4. **Profile isolation.** Separate controller runs use a shared synthetic
   peer with different handles and a second profile-specific peer. Each
   run ends with a draft and the next starts empty. Within one session,
   reconnect restores the draft only after a verified mapping.

### Review verification on 27 December 2026

The Pixel 6 ran the [serial commands above](#reproduce-on-pixel-6) at
`59ce5fae5a0edd74bfa51daa2e2f07db1c8eb256`. The real Tox and Signal
helper rebuilt and passed hardening. All seven mobile CTest targets
passed, as did mobile QML lint without warnings, both architecture checks,
CLI PTY, all 163 Python tests, no-Signal rejection and diff checks.
For the focused reproduction, run the locked fixture after building
`identity_test` against the selected checkout.

```sh
HARBOR_MOBILE_TEST_HELPER="$PWD/helper/omaq" "$b/identity_test" lockedRestart
```

The physical rerun used an isolated temporary `HOME` with an empty
`.local/share` under the private build cache. Only the helper received
a profile runtime override. The original paired profile was untouched.
The user created a separate protected fixture through the masked local
prompt. An incorrect passphrase cleared the field and showed an error
without showing Contacts. A correct passphrase completed the post-unlock
reconnect and opened empty Contacts. Diagnostics closed the app and the
helper socket disappeared.

On a second fresh profile the user confirmed that Create opened empty
Contacts and the saved nickname remained visible after switching to
Contacts and reopening Profile. The user closed Harbor through Diagnostics.

The missing-save test used a real helper in a temporary directory.
The delayed migration failure, primary uncertainty, stale replies and
partial group update used synthetic IPC events. No live group was changed.
Desktop interaction and the shared sanitizer suite were not run in this
review pass. The [Pixel environment limitations](PIXEL6-VERIFICATION.md#scope-and-outstanding-verification)
still apply.
