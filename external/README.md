# Vendored dependencies

Third-party sources are committed here verbatim rather than fetched at configure time. The firmware
targets fixed silicon, so the toolchain and the SDK are part of the build definition: a checkout of a
given commit must produce the same image on any machine, with no network access and no drift caused
by an upstream tag moving underneath the project.

Nothing in this directory is edited. Local behaviour is adjusted through the SDK's own configuration
variables from `cmake/PicoPlatform.cmake`, never by patching the trees below.

| Directory | Contents | Version |
| --- | --- | --- |
| `pico-sdk/` | Raspberry Pi Pico SDK, trimmed to the RP2040 parts this firmware links | 1.5.1 |
| `pico-sdk/lib/tinyusb/` | TinyUSB device and host stacks, bundled inside the SDK | 0.16.0 |
| `Pico-PIO-USB/` | Bit-banged USB host implemented on the RP2040 PIO blocks | — |

## Why a PIO USB host

The RP2040 has exactly one hardware USB controller, and the firmware needs two ports at once: a
device port facing the computer, and a host port for the keyboard or mouse. `Pico-PIO-USB` supplies
the second one in software, driving D+/D- through the programmable IO blocks with DMA feeding the
transmit side. TinyUSB then treats it as an ordinary host controller.

## RP2350

Building for the RP2350 needs a second SDK tree in `pico-sdk-2/`, holding release 2.0.0 or newer.
SDK 1.x predates that silicon and contains no support for it — there is no `src/rp2350` directory to
select. `cmake/PicoPlatform.cmake` checks the version of whichever tree it picks and stops with an
explanation rather than failing later, deep inside the SDK, with an unrelated message.
