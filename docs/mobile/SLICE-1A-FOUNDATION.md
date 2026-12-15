# Harbor Mobile Slice 1A

Issue [#2](https://github.com/MayberryDT/harbor/issues/2) tracks acceptance.
The feature branch starts at Harbor main `8c26d529` (merged Slice 0).
See [Slice 0](SLICE-0-FEASIBILITY.md) and [Slice 0B](SLICE-0B-VERIFICATION.md)
for target evidence and unresolved shared helper issues.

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
6. Target interoperability, device checks, and final documentation pending.

Run the framing tests from the checkout with:

```sh
cmake -S mobile -B /tmp/harbor-mobile-build
cmake --build /tmp/harbor-mobile-build -j2
ctest --test-dir /tmp/harbor-mobile-build --output-on-failure
```
