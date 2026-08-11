# Vendored dependencies

Third-party sources are committed here verbatim rather than fetched at configure time. The firmware
targets fixed silicon, so the toolchain and the SDK are part of the build definition: a checkout of a
given commit must produce the same image on any machine, with no network access and no drift caused
by an upstream tag moving underneath the project.

Local behaviour is adjusted through the SDK's own configuration variables from
`cmake/PicoPlatform.cmake`, never by patching the trees below. There is exactly one exception, listed
under "Deviations" at the end.

| Directory | Contents | Version |
| --- | --- | --- |
| `pico-sdk/` | Pico SDK for the RP2040 target, trimmed to the parts this firmware links | 1.5.1 |
| `pico-sdk/lib/tinyusb/` | TinyUSB device and host stacks, bundled inside that SDK | 0.16.0 |
| `pico-sdk-2/` | Pico SDK for the RP2350 target | 2.1.1 |
| `pico-sdk-2/lib/tinyusb/` | TinyUSB, trimmed to its sources and the Raspberry Pi board support | 0.18.0 |
| `Pico-PIO-USB/` | Bit-banged USB host implemented on the PIO blocks | supports both chips |

## Two SDKs

The two chips need different SDK generations and the trees cannot be shared:
RP2350 silicon did not exist when the 1.x series was released, and that
generation has no `src/rp2350` directory to select. Keeping both means either
target builds from a clean checkout with no version juggling.

The SDK 2.x tree is trimmed the same way: its own test suite, continuous
integration configuration and Bazel build are removed, and TinyUSB is reduced to
its sources plus the one board-support family this firmware uses. Everything
else is byte-for-byte upstream.

**The RP2350 build fetches `picotool` from the network the first time it is
configured.** The SDK 2.x series builds that tool rather than shipping it, and
there is no supported way to opt out. The RP2040 build has no such step and
remains fully offline.

## Why a PIO USB host

The RP2040 has exactly one hardware USB controller, and the firmware needs two ports at once: a
device port facing the computer, and a host port for the keyboard or mouse. `Pico-PIO-USB` supplies
the second one in software, driving D+/D- through the programmable IO blocks with DMA feeding the
transmit side. TinyUSB then treats it as an ordinary host controller.

`cmake/PicoPlatform.cmake` checks the version of whichever tree it picks for the requested chip, and
stops with an explanation rather than failing later, deep inside the SDK, with an unrelated message.

## Deviations from upstream

One patch, of two lines:

- `pico-sdk-2/tools/pioasm/pio_types.h` and `pico-sdk-2/tools/pioasm/output_format.h` gain
  `#include <cstdint>`.

The PIO assembler is a host tool the SDK builds during the RP2350 configuration step. Its sources use
`uint8_t` and `uint16_t` without including the header that declares them, which worked while the
standard library happened to pull that header in transitively. GCC 13 stopped doing so, and the tool
no longer compiles — which stops the whole RP2350 build before any of this project's code is reached.

The alternative was to pin an older host compiler, which is a far larger imposition than adding an
include the sources should always have had.
