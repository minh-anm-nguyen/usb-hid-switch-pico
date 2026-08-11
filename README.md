# usb-hid-switch-pico

A hardware keyboard and mouse switch built from two RP2 microcontroller boards.

Each board is simultaneously a USB **host** — where a keyboard or mouse plugs in — and a USB
**device** — which the attached computer sees as an ordinary keyboard and mouse. The two boards are
joined by a serial link, and input is routed to whichever computer is currently selected. Switching
happens on a hotkey, or by pushing the mouse pointer past the edge of the screen.

Because the computers only ever see a plain USB HID device, there is nothing to install on them,
nothing that stops working when one of them is asleep or in its firmware setup, and no software path
between the two machines.

## How it works

The firmware presents an **absolute** pointing device rather than a mouse. That is the decision
everything else follows from: a relative pointer tells the computer only that the hand moved, so the
firmware would never know where the cursor is, and could not tell when it had reached the edge of the
screen. Knowing the position is what makes the pointer able to cross from one computer to the other
and arrive at the same height on the far side.

```text
     .---------.    .---------.  |  .---------.    .---------.
    ||   B2    ||  ||   B1    || | ||   A1    ||  ||   A2    ||
    ||  extra  ||  ||  main   || | ||  main   ||  ||  extra  ||
     '---------'    '---------'  |  '---------'    '---------'
          computer B          border         computer A
```

Screen 1 is always the one touching the border. Pushing past its outer edge, towards the other
computer, hands control over. Every other edge crossing moves between that computer's own virtual
desktops.

## Keyboard shortcuts

| Keys | What it does |
| --- | --- |
| `Left Ctrl` + `Caps Lock` | Switch to the other computer |
| `Right Ctrl` + `Right Alt` | Slow the pointer to a quarter speed, while held |
| `Right Ctrl` + `K` | Lock switching, so neither the mouse nor the hotkey moves control |
| `Right Ctrl` + `L` | Lock both computers at once |
| `Left Ctrl` + `Right Shift` + `G` | Gaming mode: relative pointer, no switching |
| `Left Ctrl` + `Right Shift` + `S` | Keep the idle computer awake, visibly |
| `Left Ctrl` + `Right Shift` + `J` | Keep it awake unobtrusively |
| `Left Ctrl` + `Right Shift` + `X` | Stop keeping it awake |
| `Left Ctrl` + `Right Shift` + `C` + `O` | Restart into configuration mode |
| `Right Shift` + `F12` + `Y` | Record the pointer's height as a screen edge, for monitors of different sizes |
| `Right Shift` + `F12` + `D` | Reset every setting |
| `Left Shift` + `Right Shift` + `A` | Put **this** board into its firmware bootloader |
| `Left Shift` + `Right Shift` + `B` | Put the **other** board into its firmware bootloader |

The switching key can be changed from the configuration page; `Caps Lock` is the default because it
is easy to reach and rarely wanted for its own purpose.

## Configuration

`Left Ctrl` + `Right Shift`, then `C` and `O`, restarts the device into configuration mode. It then
appears as a small disk drive holding one file. Opening that file gives a page that talks to the
device over the same USB connection and can change every setting.

The page is carried inside the firmware, so there is nothing to install, nothing to keep in step with
the firmware version, and nothing that stops working when a website goes away. Configuration mode
ends by itself after five minutes.

## Building

Two shapes, each with its own preset. They are mutually exclusive: the firmware is cross-compiled,
the tests run natively.

```powershell
# Firmware for the RP2040 (Raspberry Pi Pico)
cmake --preset rp2040
cmake --build --preset rp2040

# Firmware for the RP2350 (Raspberry Pi Pico 2)
cmake --preset rp2350
cmake --build --preset rp2350

# The hardware-independent core, and its tests
cmake --preset host-tests
cmake --build --preset host-tests
ctest --preset host-tests
```

The result is `build/<preset>/src/app/hid_switch.uf2`. Hold the button on the board while plugging it
in, and copy that file onto the drive that appears.

### Requirements

| Tool | Purpose |
| --- | --- |
| CMake 3.20+ | build configuration |
| Ninja | build driver used by the presets |
| `arm-none-eabi-gcc` 10+ | firmware cross-compiler |
| A native C++17 compiler | host test suite |
| Python 3 | builds the configuration disk image |

The SDK and the PIO USB library are vendored under `external/`, so the RP2040 build needs no network
access. The RP2350 build fetches one tool the first time it is configured; see
[`external/README.md`](external/README.md).

## Layout

```text
include/hidswitch/   headers, mirroring src/
  util/              vocabulary types: spans, queues, durations, flag sets
  core/              every decision the device makes, and no hardware at all
  hal/               the interfaces through which hardware is reached
  platform/          RP2-specific declarations
  usb/               descriptors and the two USB roles
  app/               the composition root
src/                 implementations, same shape
tests/               the core, exercised without a device
external/            vendored SDK and libraries
linker/              one memory map per chip
tools/               build-time helpers
webconfig/           the configuration page
```

`src/core` is compiled twice: for the microcontroller, and natively for the tests. It contains no SDK
header anywhere, which is not a convention but a fact the host build enforces — anything that reached
for one would stop compiling. See [`docs/architecture.md`](docs/architecture.md) for what that buys.

## Licence

GPL-3.0. See [LICENSE](LICENSE).

This is an independent implementation of the switching concept popularised by
[DeskHop](https://github.com/hrvach/deskhop), and stays wire-compatible with it: the serial protocol,
the message numbering and the USB identifiers all match, so a board running this firmware talks to a
board running that one.
