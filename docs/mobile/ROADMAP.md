# Harbor Mobile roadmap

| Work | Next evidence |
| --- | --- |
| [Slice 1A foundation](SLICE-1A-FOUNDATION.md) | Completed in #19. See [Pixel checks](PIXEL6-VERIFICATION.md). |
| [Slice 1B direct messaging](https://github.com/MayberryDT/harbor/issues/3) | Merged in #20. See [messaging evidence and limitations](SLICE-1B-MESSAGING.md). |
| [Slice 1C usability](https://github.com/MayberryDT/harbor/issues/21) | [Pixel results and launcher limitations](SLICE-1C-USABILITY.md) recorded. Merged in [#22](https://github.com/MayberryDT/harbor/pull/22). |
| [Slice 2 identity and invitations](https://github.com/MayberryDT/harbor/issues/4) | [2A identity and profiles](SLICE-2A-IDENTITY.md) merged in #26. [2B direct invitations](SLICE-2B-INVITATIONS.md#review-follow-up-on-28-december-2026) merged in #27. |
| [Slice 2C invitations](https://github.com/MayberryDT/harbor/issues/25) | Review the [Pixel 6 capability matrix](SLICE-2C-FEASIBILITY.md) (#28) before #29. Prioritize private QR display and offline image import. Gate Android actions and real exchanges in #30 on device evidence. |
| [Lifecycle](https://github.com/MayberryDT/harbor/issues/5) and [packaging](https://github.com/MayberryDT/harbor/issues/6) | Verify lock, idle, app/window loss, network transitions, reconnect, and install/update/removal on the phone. |

Keep production acceptance gated on the
[Slice 0B findings](SLICE-0B-VERIFICATION.md), including the proot ownership
translation, separate friend-map review, supported-host sanitizer run, and
reliable storage fault injection. This roadmap does not establish unattended
delivery or group, attachment, calling, notification, or device-link support.
