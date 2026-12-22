# Harbor Mobile Slice 1A

Issue [#2](https://github.com/MayberryDT/harbor/issues/2) tracks acceptance.
The feature branch starts at Harbor main `8c26d529` (merged Slice 0).
See [Slice 0](SLICE-0-FEASIBILITY.md) and [Slice 0B](SLICE-0B-VERIFICATION.md)
for target evidence and unresolved shared helper issues.
See [Pixel 6 verification](PIXEL6-VERIFICATION.md) for the primary development
device's migration and acceptance evidence. The results below are from the
OnePlus 12, which remains the secondary compatibility device.

## Progress

1. The standalone CMake project and Qt Core framer build on aarch64 with Qt
   6.12.1 and CMake 4.5.1. The line cap follows the CLI protocol constant.
   Unlike the CLI, this adapter rejects malformed batches and clears partial
   frames on reset. CTest covers fragmentation, multiple objects, invalid
   UTF-8, malformed input, reset, and oversized lines.
2. IPC connects asynchronously to a private filesystem socket. It verifies
   socket type, owner, permissions and inode, a no-follow private protocol
   marker, Linux peer UID/PID and process start ticks. It matches a fresh status
   request and validates the protocol and helper instance before sending
   `identity.ready` or projecting data. CTest exercises valid and mismatched
   handshakes, unsafe socket type, disconnect and fresh reconnect correlation.
3. HelperManager requires explicit private development paths. It discovers an
   existing helper before startup, shares the CLI presence namespace, and
   leaves the helper's home/state locks as the final startup arbitration.
   It binds ownership to the authenticated marker's PID and launch nonce, then
   uses only the correlated guarded shutdown operation with no other registered
   client. Existing helpers are left running on mobile close. Unsafe or stale
   runtime artifacts are never removed by the app. Disconnect retries are
   bounded. A real-helper CTest starts and authenticates a fresh helper, attaches
   a second IPC connection to the same instance, and verifies guarded cleanup.
4. ContactModel projects only completed, validated helper friend generations.
   A disconnect clears the projection. It rejects duplicate stable keys or
   numeric IDs, validates presence and caps the list at the helper's 64 entries.
   Selection follows the stable contact key through presence changes. Tests
   cover snapshots, changed presence, invalid data and stale generations.
5. Standalone Qt Quick contacts and diagnostics run on Wayland with software
   rendering. The binary requires `--dev-profile slice0b` and an absolute
   helper path. The app does not inherit terminal profile overrides or
   redirect its GUI session to the helper's runtime directory. CMake build,
   CTest and the module's QML lint pass.
6. Target CLI ownership and shutdown interoperability pass in a disposable
   profile. Architecture, roadmap, launch commands and remaining acceptance
   checks are recorded here. Physical checks and desktop-contact presence
   still require user observations.

Run the framing tests from the checkout with:

```sh
cmake -S mobile -B /tmp/harbor-mobile-build
cmake --build /tmp/harbor-mobile-build -j2
ctest --test-dir /tmp/harbor-mobile-build --output-on-failure
```

## Build and run on Omalauncher

The target run used aarch64 Arch Linux ARM, GCC 16.1.1, CMake 4.5.1, and
Qt 6.12.1 (`qt6-base`, `qt6-declarative`, and `qt6-wayland`).
See [Slice 0](SLICE-0-FEASIBILITY.md) for the repository helper dependencies.
Use a Tox and Signal-enabled helper. Python 3 is needed for the optional
real-helper and CLI interoperability test. CMake embeds the checked-out
revision at configuration time. Configure again after changing revisions.

From the repository root:

```sh
git rev-parse HEAD
pkg-config --exists toxcore libsignal-protocol-c sqlite3 libcrypto libpulse libpng libjpeg libwebp
make helper
cmake -S mobile -B /tmp/harbor-mobile-build -DHARBOR_TEST_HELPER="$PWD/helper/omaq"
cmake --build /tmp/harbor-mobile-build -j2
ctest --test-dir /tmp/harbor-mobile-build --output-on-failure
cmake --build /tmp/harbor-mobile-build --target harbor-mobile_qmllint
QT_QUICK_BACKEND=software /tmp/harbor-mobile-build/harbor-mobile \
  --dev-profile slice0b --helper "$PWD/helper/omaq"
```

The binary selects the existing private
`~/.local/share/harbor-mobile-slice0b/{home,state,runtime}` directories.
Run it from the launcher Wayland session with that session's display and
runtime variables. For the CLI, point all three paths at the disposable profile
and use the CLI from this checkout:

```sh
profile="$HOME/.local/share/harbor-mobile-slice0b"
HARBOR_HOME="$profile/home" HARBOR_STATE="$profile/state" \
  XDG_RUNTIME_DIR="$profile/runtime" python cli/omaq.py
```

Use **Diagnostics → Close Harbor** and CLI `:quit` for coordinated shutdown.
If the app attaches to an existing helper, coordinate shutdown through its
owner. For controlled overlap use the same state and runtime in both clients.
Never remove private data or force-stop a helper to test restart.

## Verification and remaining acceptance

| Check | Target evidence |
| --- | --- |
| ARM64 build, standalone launch | CMake, Qt and the repository Makefile build successfully. A Wayland launch with software rendering started a private, reachable helper using the existing Slice 0B profile. |
| IPC and lifecycle | CTest covers framing, wrong peer/instance/nonce, version mismatch, disconnect/reconnect, contact snapshots and stale state. The real-helper test checks start/adoption/shutdown. Its PTY case checks the CLI waits on the shared mutex, attaches to the running helper, survives mobile close, then shuts it down via `:quit`. |
| Desktop CLI compatibility | `python tests/cli_arch_test.py`, `python tests/cli-pty.py`, `make arch`, helper hardening, and `sh tests/no-signal-build.sh` were exercised on this target. The CLI unit suite ran 163 tests with the single previously documented theme timestamp failure. The changed CLI files only coordinate local client registration. |
| Shared sanitizers | `make test` stops before the suite runs because the launcher preload precedes ASan. Removing the preload for the first test exposes the known Android/proot address-space limit. A supported build host must run the suite. |
| Real desktop contact and physical UI | User confirmation pending. The socket probe does not verify the rendered contact list or a presence transition. |
| Baseline security and reliability | The Slice 0B ownership and storage fault limitations and the separate friend-map review remain open. There is no unattended delivery evidence for this slice. |

For the physical check, bring up the previously paired disposable desktop
profile. On the phone, open Contacts, select the test contact, switch to
Diagnostics, and record the Local IPC, Network and contact count. Observe the
contact's offline and online transitions by closing and reopening the desktop
test client. Rotate portrait to landscape and back, and switch to another
window and return. Close Harbor from Diagnostics and reopen it with the same
command. Check that the contact still appears. Close the app and use the phone
CLI on the same profile to confirm the existing test conversation history is
still present. Record outcomes without names, messages, codes, or other
private values. The native app intentionally has no history view.

Source changes are in `mobile/`, the two CLI registration files listed in
[Architecture](ARCHITECTURE.md), and these mobile documents. Use the draft PR's
branch commits to identify the code under test. See [Roadmap](ROADMAP.md) for
the Slice 1B recommendation and later acceptance gates.
