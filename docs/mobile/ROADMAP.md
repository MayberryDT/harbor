# Harbor Mobile roadmap

| Work | Next evidence |
| --- | --- |
| [Slice 1A foundation](SLICE-1A-FOUNDATION.md) | Confirm the real desktop test contact and presence changes in the phone UI. Record rotation, navigation, close/reopen, and isolated history continuity. |
| [Slice 1B direct messaging](https://github.com/MayberryDT/harbor/issues/3) | Project helper-owned history and receipt state, add the composer, and test two-way desktop/phone messaging and reconnect. Start from the accepted foundation and reuse its verified IPC. |
| [Slice 2 identity and invitations](https://github.com/MayberryDT/harbor/issues/4) | Exercise existing helper identity and invite interfaces with separate disposable profiles. |
| [Lifecycle](https://github.com/MayberryDT/harbor/issues/5) and [packaging](https://github.com/MayberryDT/harbor/issues/6) | Verify lock, idle, app/window loss, network transitions, reconnect, and install/update/removal on the phone. |

Proceed to Slice 1B after the Slice 1A physical checks and review of the
prototype IPC boundary. Keep production acceptance gated on the
[Slice 0B findings](SLICE-0B-VERIFICATION.md), including the proot ownership
translation, separate friend-map review, supported-host sanitizer run, and
reliable storage fault injection. This roadmap does not establish unattended
delivery or group, attachment, calling, notification, or device-link support.
