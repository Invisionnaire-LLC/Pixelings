# The desk board

Clawd, Claude Code's crab mascot in his top hat, living on a little AMOLED
screen on your desk and acting out what one of your agents is doing. It is
one of Pixelings' displays (the ESP32 Board): Pixelings picks the agent,
sends him over the USB cable, and opens his session when you tap him
(`host/deck/board.js`, see [How Pixelings talks to the board](#how-pixelings-talks-to-the-board)).

- **The desk.** He stands around before the first turn, types behind a laptop
  while Claude works (code flying off it), peeks out when it is your move and
  hoses the laptop down with a fire extinguisher while the conversation
  compacts. The laptop smokes, then burns, as the context window fills. While
  he works, little things happen: a bug crawls up and gets squished (-1 BUG),
  a paper plane lands, he stretches, the mug steams hearts, the plant blooms,
  the duck quacks, a shooting star, a TESTS PASS / LGTM / SHIP IT badge. A
  finished turn gets confetti and DONE!; a permission prompt or a question gets
  a pulsing ! and both arms waving.
- **The context bar.** The context window is a bar over Clawd's hat, like a
  game's health bar, in the fire's colours (red and flickering once it is
  ablaze), from Claude Code's own usage figures, no API keys or polling.
  Nothing else sits across the top of the screen.
- **The face.** After 30 seconds of nothing (Claude idle or waiting on you) the
  screen slides up into Clawd's face, and it is alive: random blinks (some
  double), glances, breathing, and a director that deals 27 acts by mood
  without repeats: tongue out, wink, surprised, derp, suspicious side-eye,
  heart eyes, star-struck, dizzy, a yawn, a sneeze (AH..AH..CHOO!), whistling,
  sunglasses (DEAL WITH IT), laughing, angry, pouting, chasing a fly, peekaboo,
  thinking, a disguise (NOT CLAWD), a kiss, money eyes (KA-CHING),
  a glitch, nervous sweating, dozing off, proud, confused, bouncing. Between
  acts the calm is never the same twice: 16 quirks come and go in it (a
  raised brow, a smirk, side-eye, puffed cheeks, a hum, a blank "...", a
  little hop), each with its own side, size and timing. Happier
  right after a turn, more bored the longer you leave him, nervous when the
  context is high, sleepy at night; asleep (snot bubble, Zzz, dimmed screen)
  after 30 minutes alone (10 at night). A pending permission or question makes
  him plead for you instead.
- **It notices you.** Tap him: a boop (> < HEHE) on the face, a hop and a
  heart at the desk, a startled wake if he was asleep. Shake the board: he
  gets dizzy. Tilt it: his eyes roll toward the low side. KEY (the side
  button) swaps face and desk for 15 seconds; BOOT steps the brightness.
- **Kind to the AMOLED.** The desk drifts a couple of pixels every
  few minutes; an hour into his sleep the screen goes dark but for a small
  wandering z.

- **Pixelings' agent.** Over the desk: the agent's title (else his
  folder), and with several agents which of them he is (`2/5`), with a red
  `!` when another one is asking you something. Clawd is drawn in his
  look's body colour (the face too), whatever his kind (a Codex or Grok
  agent shows as a Clawd in his colour).

The desk scenes are a port of the `powerline-band` Claude Code mod's Clawd
(`~/.claude/skills/powerline-band/hooks/clawd.ts`): same sprite, timings and
random variety, drawn at 4× on the board. The board started as
AIdeskCompanion, driven by that mod; it was dropped from Pixelings in
`bdec721` and brought back as a display.

## Hardware

[Waveshare ESP32-C6-Touch-AMOLED-2.16](https://www.waveshare.com/esp32-c6-touch-amoled-2.16.htm):
ESP32-C6 (no FPU, no PSRAM), 16 MB flash, 480×480 AMOLED (CO5300 over QSPI),
CST9217 touch, QMI8658 accelerometer, AXP2101 power chip. Plugged into the
Mac by USB-C, the cable powers it and carries the data; off the cable it runs
on its battery (or any USB charger), but Pixelings reaches it by cable only
for now (see [Bluetooth](#bluetooth)).

Each frame is drawn once into a list of device-space rectangles and replayed
into 40-row strips (no PSRAM: a whole frame never exists); strips are hashed
in 32-pixel column blocks and only what changed is pushed. Measured on the
board: the face 65–85 fps, the desk 35–50 fps, the desk ablaze about 20 fps.

## Build and flash

Needs [PlatformIO](https://platformio.org) on Python 3.10–3.14 (the ESP32
platform refuses newer Pythons; Homebrew's `platformio` runs on 3.15):

```bash
python3.12 -m venv ~/.local/share/pio-venv && ~/.local/share/pio-venv/bin/pip install platformio
```

```bash
ln -sf ~/.local/share/pio-venv/bin/pio ~/.local/bin/pio
```

Then, from `firmware/`:

```bash
pio run -e waveshare_amoled_216_c6 -t upload --upload-port /dev/cu.usbmodem2101
```

The board boots to idle Clawd on his own. The port name may differ; `ls /dev/cu.usbmodem*` shows it.

## Tests, frames and video on the Mac

The scene, link and sense code builds natively. From `firmware/`:

```bash
pio test -e native
```

To look at every scene, act and meter state without the board, render frames
to `firmware/frames/`:

```bash
pio run -e frames && .pio/build/frames/program && for f in frames/*.ppm; do python3 -I tools/ppm2png.py "$f" "${f%.ppm}.png"; done
```

The showcase video (the demo, every face act and quirk, taps and shakes,
the desk events), rendered through the same code the board runs:

```bash
pio run -e showcase && .pio/build/showcase/program | ffmpeg -f rawvideo -pix_fmt rgb24 -s 480x480 -r 25 -i - -c:v libx264 -pix_fmt yuv420p showcase.mp4
```

`program --idle=600` instead renders ten idle minutes from boot, a frame every
2 seconds (pipe it to ffmpeg with `-r 1`).

## Demo mode

The show in 84 seconds: idle; the desk drops in; the context
heats from 20% to a blaze; compacting; a turn done (the celebration); a
permission prompt; then 36 seconds of the face. Usage numbers the board never
heard get sample values, cleared when the demo ends. With Pixelings quit (it
holds the port), type into a serial monitor (`pio device monitor` from
`firmware/`):

- `demo` plays it; any state line ends it, so Pixelings ends it once it runs.
- `mode working 85` jumps to one scene (`mode waiting`, then 30 seconds,
  shows the face).
- `info` answers with what the board is showing (mode, the face's act,
  fps, tilt, raw accelerometer, whether touch and motion came up) as one
  JSON line; `history` with the last minute, second by second.

`host/demo.sh` and its test, which did this from the shell, are in the
history at `bdec721^`.

## Bluetooth

The firmware still advertises over Bluetooth LE (as `Clawd-XXXX`) and takes
the same lines there as on the cable, replying and sending its taps as
notifications; the service and characteristic UUIDs are in
`firmware/src/link/ble.h`. There is no pairing: the board takes one
connection at a time, and clears pairings other firmware left in its flash at
boot. If this board ever ran Clawdmeter, forget it in System Settings →
Bluetooth first: a Mac that remembers it as Clawdmeter's keyboard cannot
connect to it.

Pixelings drives the board over USB only for now. The Mac side of the
Bluetooth link was `clawd-ble` (`host/ble/ClawdBLE.swift`, a login agent
that watched a file and sent its line on), with `host/ble/update.sh` for
signed firmware updates over the air; both are in the history at
`bdec721^` and are not part of Pixelings. The board still checks updates
against the public key in `firmware/src/link/update_key.h`: without the
key's private half (made by the old `host/ble/install.sh`) an update goes on
by cable only.

## How Pixelings talks to the board

`host/deck/board.js` (`startBoard(hub, log)`) looks for the board every 2
seconds among the serial ports: Espressif's vendor id (0x303a) with the
ESP32-C6's own USB port (product 0x1001, its USB-Serial/JTAG). No other
serial device is ever opened: opening some of them resets them. On a Mac it
opens the port's `cu.` device. Unplugged, it looks again; with no board, it
just waits.

It sends one line whenever the agent shown or what he is doing changes,
every minute anyway (the board falls back to idle Clawd after 20 minutes
without a line), and again at once when the board says `scene ready` (it just
started, say after a reset). Lines are JSON, one object each, protocol v2:

```json
{"v":2,"sid":"<session id>","kind":"ask","ask":"question","sinceMs":1500,"sinceAt":1760800000000,"pct":42,"title":"Fix the login","folder":"web","body":"5f9bf5","species":"clawd","place":1,"agents":3,"asking":2}
```

```json
{"v":2,"agents":0}
```

| Field | Meaning |
| --- | --- |
| `v` | `2`. |
| `sid` | The agent's session id. |
| `kind` | `working`, `ask`, `done` (a turn just finished: your move), `waiting`, `compacting`, `idle`, as the hub has it. On the board: working types, compacting sprays, ask, done and waiting peek out from behind the laptop (ask with the pulsing `!`), idle stands alone with no desk. |
| `ask` | `permission` or `question`, with `ask` only. |
| `sinceMs` | How long ago this kind began, in ms. |
| `sinceAt` | When it began, epoch ms: tells one stretch from the next and seeds the random picks. |
| `pct` | His context window used, 0–100, when known. |
| `title`, `folder` | His title and folder, plain ASCII, at most 32 characters, no braces. The board shows the title, else the folder. |
| `body` | His look's body colour, `rrggbb`. |
| `species` | `clawd`, `codex` or `grokbot` (not drawn yet: he is a Clawd). |
| `place`, `agents` | Which agent he is (0 first, in seat order) and how many there are. `agents` 0 and no `sid`: nobody, Clawd alone and idle. |
| `asking` | How many agents ask you something. |

A line has no nested objects: the board's line reader starts over at a `{`
inside a line (a line that lost its end in a full buffer), so titles lose
their braces too. Each agent gets his own desk (its prop picked from his
`sid`), which drops in when he is first shown.

**Which agent.** The one asking you, the one asking longest first; else the
one busy most recently (working or compacting, the latest to start first),
then a turn just done, then idle. A tap around him shows the next agent in
seat order (the deck's order, which never moves), round again after the
last; he stays until someone starts asking after the tap, he leaves, or 5
minutes go by. This is chosen in Pixelings (`choose`, `nextAgent` in
`board.js`), not on the board: only Pixelings has all the agents.

The board sends back one line per tap:

```json
{"v":2,"tap":"open","sid":"<session id>"}
```

`open` for a tap on Clawd (his face while it is up, or within 40 px of him
at the desk: `tapOnClawd` in `firmware/src/scene/screen.cpp`), `next` for a
tap anywhere else. `sid` is the agent it showed (cut to 63 characters).
Everything else the board prints (its fps log, `scene ready`, replies to
`info`) is not a tap and is ignored, but for `scene ready`.

### The old mod's lines (v1)

The board still reads the `powerline-band` mod's protocol v1, with up to
three Claude Code threads at one table. Its sender, `host/clawd-send.sh`, is
in the history at `bdec721^`:

```json
{"v":1,"mode":"working","sinceMs":1234,"sinceAt":1760800000000,"from":"idle","deskMs":56789,"deskAt":1760799944445,"pct":42,"sid":"<session id>"}
```

| Field | Meaning |
| --- | --- |
| `v` | Protocol version, `1`. Lines with another version (but 2) are ignored. |
| `mode` | `idle`, `working`, `waiting`, `compacting`. |
| `sinceMs` | How long ago this mode began, in ms. |
| `sinceAt` | When the mod's sender saw this mode begin, epoch ms. Only seeds the random picks. |
| `from` | The mode before it. |
| `deskMs` | How long ago the desk first dropped in; `0` before the first turn. |
| `deskAt` | The mod's own `deskSince`, epoch ms; `0` before the first turn. Seed only. |
| `pct` | The context bar's scaled percent, 0–100. |
| `sid` | The session that sent it. |
| `name` | The session's folder, its Clawd's name tag on the desk. |
| `ask` | `permission` or `question` while the session waits on one; absent otherwise. |
| `u5`, `r5` | The 5-hour window: % used, seconds until it resets. |
| `u7`, `r7` | The weekly window: % used, seconds until it resets. |
| `cost` | The session's cost in dollars (not shown on the board). |
| `model` | Short model name, e.g. `Opus 5.5` (not shown on the board). |
| `tod` | Local time of day in seconds (Clawd's night mood; no clock is shown). |

The fields after `sid` are optional; what a line leaves out keeps its last
value. Each thread (`sid`) gets its own Clawd at one shared table, up to
three, two drawn at 3x, three at 2x; a thread quiet for 10 minutes leaves,
and with three there a fourth takes the place of one quiet for a minute. The
face comes up only once every thread is quiet, about the one waiting on you
if any. A v2 line clears the table down to its one agent.

## Touch and motion

- Tap: a boop on the face (a startled wake if he was asleep), a hop and a
  heart at the desk (a press under 0.45 s that moved less than 30 px; a tap
  that comes and goes between two reads still counts). Each tap also goes
  to Pixelings: on him it opens his session, around him it shows the next
  agent.
- Shake: Clawd gets dizzy (spiral eyes on the face, stars round his hat at the
  desk).
- Tilt: his eyes roll toward the low side. The board learns how it rests on
  its stand in its first seconds, so only a lean from there counts. The
  direction comes from Clawdmeter's hardware-checked rotation table for this
  board (see `firmware/src/sense/motion.h`); if his eyes roll uphill anyway,
  flip `TILT_X_SIGN` there.
- KEY (GPIO 10): with the face up, shows the desk for 15 s; at
  the desk, brings his face up for 15 s.
- BOOT (GPIO 9): full, 60%, 30% brightness, in turn.
- Power (the AXP2101's key, read over I2C): a short press holds the face up
  whatever Claude is doing, until the next short press. Holding it 6 s turns
  the board off; a short press turns it back on. Not yet seen working on the
  board: through the case, no press has reached the chip so far.

## Restoring the factory firmware

A full backup of the board's original flash is in `backups/` (not committed).
From the repo root:

```bash
~/Library/Arduino15/packages/esp32/tools/esptool_py/5.1.0/esptool --port /dev/cu.usbmodem2101 write-flash 0 backups/factory-01_Fac-16MB.bin
```
