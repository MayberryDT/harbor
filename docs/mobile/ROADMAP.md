# Harbor Mobile roadmap

| Work | Next evidence |
| --- | --- |
| [Slice 1A foundation](SLICE-1A-FOUNDATION.md) | Completed in #19. See [Pixel checks](PIXEL6-VERIFICATION.md). |
| [Slice 1B direct messaging](https://github.com/MayberryDT/harbor/issues/3) | See [implementation and pending acceptance](SLICE-1B-MESSAGING.md). Verify GUI messaging, receipts and reconnect on Pixel. |
| [Slice 2 identity and invitations](https://github.com/MayberryDT/harbor/issues/4) | Exercise existing helper identity and invite interfaces with separate disposable profiles. |
| [Lifecycle](https://github.com/MayberryDT/harbor/issues/5) and [packaging](https://github.com/MayberryDT/harbor/issues/6) | Verify lock, idle, app/window loss, network transitions, reconnect, and install/update/removal on the phone. |

Keep production acceptance gated on the
[Slice 0B findings](SLICE-0B-VERIFICATION.md), including the proot ownership
translation, separate friend-map review, supported-host sanitizer run, and
reliable storage fault injection. This roadmap does not establish unattended
delivery or group, attachment, calling, notification, or device-link support.
