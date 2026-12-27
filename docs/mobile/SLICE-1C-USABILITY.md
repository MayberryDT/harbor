# Harbor Mobile usability on Pixel 6

[Issue #21](https://github.com/MayberryDT/harbor/issues/21) follows the
[Slice 1B messaging work](SLICE-1B-MESSAGING.md) merged in #20 at `694f8f6`.
The changes are confined to the standalone client and its render tests.

## Keyboard and window geometry

The installed Omalauncher reported 1.22.0 (58). Its global
`keyboard-button` setting stays unchanged. The
[launcher window implementation](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/kotlin/dev/omalauncher/LinuxWindowActivity.kt#L309-L365)
places a 40 dp button with 12 dp padding at the bottom right of the visible
area. It resizes the Wayland window above a docked keyboard. The button
remains when the keyboard closes. Android density and the integer Wayland
scale can differ.

A separate Qt Wayland probe on the Pixel measured 540 × 1104 logical
pixels in portrait at device pixel ratio 2. Qt reported the keyboard
hidden, an empty keyboard rectangle and zero safe-area margins. These
values provide no toggle bounds. In landscape the same probe measured 1200 × 471
before the keyboard opened and 1200 × 91 with the keyboard and two extra
key rows visible. Qt still reported the input method hidden and zero
safe-area margins. Its 1 × 21 rectangle could not describe the keyboard.
Harbor uses the resized window without subtracting the key rows again.

Harbor leaves 80 logical pixels beyond the composer row and warning,
in addition to the edge margin. Send stays on the right of the field.
Contacts and Diagnostics allow extra scroll travel at the end. The
timeline uses the available width. Only a visible docked keyboard
overlapping the window adds a bottom inset. The button allowance is
independent of this inset.

## Text and controls

The shared scale defaults to 1.2. Override it for one launch with
`HARBOR_MOBILE_TEXT_SCALE` (1.0–1.4). Set
`HARBOR_MOBILE_KEYBOARD_CLEARANCE` (0–112 logical pixels) to tune the
trailing allowance. Invalid values leave the defaults in place.

| Role | Base | Default logical pixels |
| --- | ---: | ---: |
| Chat title | 20 | 24 |
| Contact | 18 | 22 |
| Message and composer | 17 | 20 |
| Tab and action | 16 | 19 |
| Diagnostics | 15 | 18 |
| Presence | 14 | 17 |
| Timestamp and receipt | 13 | 16 |

Tabs fit their labels on narrow screens. Names elide on one line.
Controls target 48 pixels. Compact landscape uses 40 for secondary
actions and keeps Send at 48. New messages moves into the header there.
The scroll view keeps the top visible message anchored during reflow.
Read eligibility requires visible message text even when a warning
leaves only a timestamp at the bottom.

## Verification

Follow the [serial build steps](SLICE-1B-MESSAGING.md#build-and-run)
with `b="$HOME/.cache/harbor-1c"`, a private umask and the real Tox and
Signal helper. Keep the launcher Wayland environment and software backend.
Use only the existing disposable pairing for manual checks.

On 26 December 2026 the Pixel ran the software-rendered offscreen fixture
at revision `bbfc5aa360ec56023d969c799133063a8163b0a1` with Qt 6.12.1.
The synthetic chat used 1.3× text and a long contact name. At 300 × 540,
540 × 160 and 320 × 410, the 77 × 48 Send target ended 88, 82 and 88
logical pixels from the right edge respectively. These measurements
describe the Qt layout. They cannot confirm where Android intercepts taps.

The fixture checks a multiline draft, a blocked image path, a pair of
quick clicks producing one send request, a timestamp-only viewport
withholding Read until expansion, an older row across reflow and arrival,
the jump to the latest row, and narrow Diagnostics. A separate stress
fixture checks the 50-delegate bound. During visual inspection the
smiling emoji U+1F642 displayed a missing glyph. Fontconfig listed no
installed face covering it at the time of that check.

The ARM64 build, helper hardening, all six serial mobile CTests (zero
skips), mobile QML lint without warnings, and both architecture checks
passed. CLI PTY, all 163 Python tests and the no-Signal build guard also
passed on the final run. The long chat reached 50 delegates at peak. The C history fixture
compiled with the existing discarded qualifier warning in
`helper/store.c:451`.

The Slice 1C Wayland client launched in its own tmux session while the
earlier client remained open. The private helper socket stayed reachable
with the same marker PID. This confirms process continuity only.

## Pixel 6 portrait check

On the build at `bbfc5aa360ec`, the user confirmed the font size was
comfortable and the full Send button cleared the toggle with the keyboard
closed and open. One tap delivered exactly one message to the disposable
desktop and cleared the composer. The toggle hid and reopened the keyboard.
The user closed the client through Diagnostics. The earlier client and
helper stayed running.

The “Message” hint looked like typed text. Revision `4ca8d0294374`
removes the visible hint and keeps “Message” as the accessible name.
The updated render test verifies both the text and placeholder are empty
after sending. All six mobile CTests, mobile QML lint and both architecture
checks passed. The updated client reopened on the same disposable profile.
The user confirmed the empty composer was blank and easy to spot.

## Landscape keyboard

On `4ca8d0294374`, rotating with a three-line draft left only Send and
one draft line visible above the keyboard. The 160-pixel window minimum
exceeded the measured height. The earlier 540 × 160 fixture missed this.

The minimum height is now 72. Compact chats at least 900 pixels wide with
less than 210 pixels of available height place Back and the contact on
the left, history in the middle and the composer and Send on the right.
A blocking warning temporarily replaces history and suspends read checks.
The 1200 × 91 software-rendered fixture at the default scale checks
non-overlapping controls, space for all three lines, the latest position
and the trailing clearance. Longer drafts scroll within the editor.

On `914adf57157b`, all six serial mobile CTests passed with no skips,
including the new landscape case. Mobile QML lint produced no warnings.
Both architecture checks passed. On the same build, the user rotated
from portrait with the keyboard open and confirmed Back, the latest
message, all three short draft lines and Send were visible together.
One tap on Send in landscape delivered the complete three-line message
to the desktop exactly once. The floating toggle hid the keyboard and
reopened it on the next tap in landscape.

## Returning to Contacts

On `914adf57157b`, the user confirmed Back returned to Contacts in
landscape. The contact row was clipped because the Android keyboard
stayed open despite Qt’s hide request.
Omalauncher 1.22.0 tracks the
[Wayland cursor](https://github.com/SimonSchubert/omalauncher/blob/v1.22.0/app/src/main/kotlin/dev/omalauncher/wayland/TextInput.kt)
separately from its Android keyboard. Use the floating toggle to dismiss it.

The offscreen 1200 × 91 check reproduced a clipped contact row with
only 27 pixels left for the list. Revision `78438e07df25` moves the two
tabs to the left of Contacts and Diagnostics in short landscape windows.
The render test taps Back, checks that a complete contact row fits clear
of the toggle, and reopens the chat without resizing the window.
All six mobile CTests, mobile QML lint and both architecture checks passed.

On the Pixel, the user confirmed that after tapping Back in landscape
the complete contact row, including name and presence, was visible
with the keyboard still open.

With the keyboard hidden in landscape, the user confirmed that all
Diagnostics values were readable and both buttons were accessible
without scrolling. After rotating to portrait, the user confirmed all
values and both buttons stayed readable, fully visible and clear of the
keyboard toggle.

In portrait Contacts, the user confirmed the contact name and presence
were easy to read without clipping or overlap.

While the user was reading older messages, one incoming message from the
desktop left the phone’s scroll position unchanged. The **New messages**
button appeared. The desktop’s double arrows stayed dim (Delivered).
When the user tapped **New messages**, the phone jumped to the latest
message and the desktop’s arrows brightened (Read).

The user confirmed that the text size was comfortable for reading messages
and typing in landscape with the keyboard open.

## Color emoji on Pixel 6

The user saw a recognizable outline in the composer. Before installation,
a separate Qt Quick software-rendering sample showed monochrome faces
and missing glyphs in both a label and a plain-text editor. With the
user’s approval, Pacman installed only `noto-fonts-emoji` (1:20260924-1)
in the Pixel’s Linux environment. Android and launcher settings stayed
unchanged.

Fontconfig then listed Noto Color Emoji for U+1F642. The same Qt sample
showed solid yellow faces with the default font settings. The Harbor
render and conversation tests both passed with the font installed.
After Harbor reopened, the user confirmed that the smiley was solid
yellow and fully visible in the composer in portrait and landscape.

## Long names on the Pixel

A temporary Wayland window loaded the same `mobile/Main.qml` at the
default scale with a synthetic 100-character name and online presence.
It used an in-memory contact and conversation without connecting to the
helper or changing the paired profile. The user confirmed that Contacts
kept the name on one line with presence readable beneath it in portrait
and landscape. Qt reported truncation at both 540 × 1104 and 1200 × 471,
as well as at 1200 × 91 with the keyboard open.
In the chat header, the user confirmed that the name shortened cleanly
and both Back and online presence stayed readable in both orientations.

The final serial run with Noto Color Emoji installed passed all six
mobile CTests, mobile QML lint and both architecture checks on the
application code at `78438e07df25`.
