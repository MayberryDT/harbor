# Harbor Mobile architecture

Harbor Mobile is a standalone Qt 6 presentation adapter for the existing Harbor C
helper. The app displays direct contacts, presence, recent messages,
a profile and diagnostics. The helper continues to own identity, transport, Signal
sessions, permissions, persistence, and the authority to stop safely. [Slice 2A](SLICE-2A-IDENTITY.md)
requires an existing save on unlock and supports existing-only startup. The desktop plugin
retains its existing startup behavior.

- `mobile/protocol.*` frames bounded newline-delimited JSON objects. It buffers
  at most one incomplete line. A bad batch is discarded, and the client closes
  that connection. The Qt socket also has a bounded read buffer.
- `mobile/harborclient.*` checks the filesystem socket and private protocol
  marker before using local IPC. It binds the socket to the peer UID and PID,
  process start ticks, marker version and instance. For a helper it launched,
  it also checks the marker's launch nonce. A status snapshot must match the
  fresh request and marker before the client sends `identity.ready`.
- `mobile/helpermanager.*` validates the explicitly selected private
  directories, attaches to an existing helper or starts the selected binary,
  and retries connection failures on a bounded schedule. It uses the helper's
  existing home and state locks for engine election. A failed or unsafe runtime
  marker never authorizes startup over an existing socket. Only explicit
  Create can reserve a fresh disposable profile. Existing launches require
  the selected profile's save and identity presence record.
- `mobile/contactmodel.*` receives authenticated helper friend snapshots,
  stages one bounded generation at a time, and publishes it at its matching
  end event. Invalid data and disconnection invalidate the projection.
  Selection refers to the stable public key internally. The QML delegate
  receives display name, presence and unread count and renders plain text.
- `mobile/invitations.*` projects [direct invitations](SLICE-2B-INVITATIONS.md)
  after the same status probe. A matching helper must advertise guarded
  direct operations. The controller releases a chat only for a returned or
  explicitly approved stable key in the published contact model.
- `mobile/conversation.*` projects keyed direct events and correlates history
  and outgoing requests. Drafts and unresolved sends live in process memory.
  See [Slice 1B](SLICE-1B-MESSAGING.md) for receipt and reconnect behavior.
- `mobile/appcontroller.*` projects connection and contact state into
  `mobile/Main.qml`. An unlocked snapshot starts a private verification
  step. The helper finishes sending status, including any migration error,
  before it processes a subsequent `helper.probe`. The controller requires
  a clear primary state, a matching probe request and instance, and a
  still-verified socket before releasing staged contact and unread events.
  Failure or a five-second timeout discards the pending projection.
  Diagnostics distinguish local IPC from the helper's Tox
  network state. Private profile paths, peer keys, invitation URLs, and raw
  helper frames are excluded from diagnostics output.

## Shared lifecycle with the terminal client

The current CLI and mobile client register a locked PID file in
`<runtime>/omaq-cli/<first 16 hex digits of SHA-256 of canonical state path>`.
Both use that directory's `exit.mutex` to serialize registration with the
last-client shutdown check. The CLI now takes that lock when joining, and
exits with an error if it cannot register. This is the shared code change in
this slice. The change closes a race in which a CLI could join after the
mobile client counted active clients but before its shutdown request.

Mobile requests `helper.shutdown_if_no_groups` only for a verified helper it
started, with a matching shared ownership record and no other registered
client. It keeps the lock until a correlated reply or timeout. The CLI can
finish shutdown after the mobile owner has left if it is now the final client
and the same ownership record still matches. A mobile client that attached to
an existing helper leaves that helper to its owner. Use this checkout's CLI
and the same private runtime path when exercising overlap. Older terminal
clients cannot participate in the new registration ordering. The desktop bar
uses its own production profile and is outside this prototype's test setup.

Owner and mode checks exclude different local accounts. This is the same
user trust boundary described in [Harbor security](../SECURITY.md). No process
is stopped by PID, and no stale socket or marker is removed by the mobile
client. An interrupted or stale session may need review before retrying.
