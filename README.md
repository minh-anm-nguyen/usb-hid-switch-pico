# usb-hid-switch-pico

A hardware keyboard and mouse switch built from two RP2 microcontroller boards.

Each board is simultaneously a USB **host** — where a keyboard or mouse plugs in — and a USB
**device** — which the attached computer sees as an ordinary keyboard and mouse. The two boards are
joined by a serial link, and input is routed to whichever computer is currently selected. Switching
happens on a hotkey, or by pushing the mouse pointer past the edge of the screen.

Because the computers only ever see a plain USB HID device, there is nothing to install on them and
nothing that can be intercepted in software.

## Status

Under active development. See `docs/` for the architecture notes.

## Building

The project builds in one of two shapes, each with its own preset. They are mutually exclusive: the
firmware is cross-compiled, the tests run natively.

```powershell
# Firmware for the RP2040 (Raspberry Pi Pico)
cmake --preset rp2040
cmake --build --preset rp2040

# Firmware for the RP2350 (Raspberry Pi Pico 2)
cmake --preset rp2350
cmake --build --preset rp2350

# Hardware-independent core, plus its unit tests
cmake --preset host-tests
cmake --build --preset host-tests
ctest --preset host-tests
```

### Requirements

| Tool | Purpose |
| --- | --- |
| CMake 3.20+ | build configuration |
| Ninja | build driver used by the presets |
| `arm-none-eabi-gcc` 10+ | firmware cross-compiler |
| A native C++17 compiler | host test suite |
| Python 3 | firmware image post-processing |

The Pico SDK and the PIO USB library are vendored under `external/`, so no network access is needed
for the RP2040 target. The RP2350 target needs an SDK 2.x tree, which is vendored separately —
RP2350 silicon did not exist when SDK 1.x was released and that generation carries no support for it.

## Licence

GPL-3.0. See [LICENSE](LICENSE).

This is an independent implementation of the switching concept popularised by
[DeskHop](https://github.com/hrvach/deskhop), and stays wire-compatible with it: a board running this
firmware talks to a board running DeskHop over the same serial protocol.
