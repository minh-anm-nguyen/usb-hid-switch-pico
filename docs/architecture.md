# Architecture

## The one idea

Everything the device decides is separated from everything that touches hardware, and the separation
is enforced by the build rather than by convention.

`src/core` is compiled twice: once for the microcontroller, and once natively as part of the test
suite. The native build has no SDK on its include path at all, so any core file that reached for one
would stop compiling immediately. That single fact is what makes the interesting parts of this
firmware — parsing a HID descriptor, deciding when the pointer has left the screen, merging two
keyboards into one — testable in milliseconds on a laptop, with no device, no cable and no computer
to plug into.

## Layers

```text
app/          composition root: creates everything, connects it, owns its lifetime
  │ uses
  ▼
core/         every decision the device makes. No SDK header anywhere.
  │ depends only on interfaces
  ▼
hal/          the interfaces through which hardware is reached
  ▲ implements
  │
platform/     RP2 silicon: clocks, flash, DMA, pins
usb/          the two USB roles, and the descriptors that define them
```

The dependency arrow never points from `core` outwards. Where `core` needs something from the world —
a clock, somewhere to keep settings, a cable to the other board — it declares the narrowest interface
that would satisfy it and waits to be handed one.

Two of those interfaces deliberately do not live in `hal/`. `IConfigurationStore` sits beside the
configuration repository and `IFirmwareImageStore` beside the firmware updater, because each is
shaped by exactly one consumer and says exactly what that consumer needs — which is far less than
"storage" in general could do. A firmware updater that could do more to flash than its interface
allows would be a firmware updater with more ways to brick the device.

## What lives where

| Module | Responsibility |
| --- | --- |
| `core/protocol` | The frame format on the cable, its checksums, recovering frames from a byte stream, and routing them |
| `core/hid` | Reading a device's report descriptor, and decoding the reports that follow it |
| `core/input` | Keyboard state across several devices, hotkeys, pointer position and speed |
| `core/switching` | When to change computer or desktop, and what each operating system needs to be told |
| `core/config` | Settings, their validity, and reaching them by index over the wire |
| `core/scheduler` | Running the tasks, and noticing when the other core stops |
| `core/screensaver` | Keeping an idle computer awake |
| `core/firmware` | Copying an image from the board that has the newer one |

## Patterns, and why each is there

None of these were chosen for their names. Each solves a problem the original firmware solved with a
`switch` statement that had to be edited from several directions at once.

- **Strategy** — keyboards report keys in genuinely different ways, and which way a given keyboard
  uses cannot always be known in advance. `KeyboardReportRouter` tries decoders in order and falls
  back when one refuses, which is what keeps unusual devices working. The same shape appears for
  virtual desktops, where no two operating systems agree on the mechanism, and for the screensaver.

- **Command** — a hotkey is a combination bound to a method on the object that carries the action
  out. Binding happens in one place, so the full set of key combinations the device claims can be
  read at a glance rather than reconstructed from handlers scattered around.

- **Registry** — message types and configuration fields are tables indexed by a number that arrives
  over a wire. Adding either means adding an entry, not editing a `switch` that everything else
  depends on.

- **Observer** — the descriptor parser pushes fields to a sink rather than returning a collection,
  because the number of fields a descriptor produces is not bounded by anything the firmware
  controls. The USB layers push events for the same reason the stack does: they are called from an
  interrupt with nowhere to carry a receiver.

- **Repository** — everything about persistence lives in one place, so the rest of the firmware reads
  settings from a plain structure and never has to think about flash, checksums, or what happens when
  the stored image is damaged.

- **Null object** — several devices are genuinely absent in normal operation. The board with the
  mouse attached has no keyboard whose lock lights it could set. The alternative to a do-nothing
  implementation is a null pointer every caller must remember to check, and one forgotten check is a
  crash.

- **Facade / composition root** — `DeviceRuntime` is the only place concrete types meet.

## Concurrency

Two cores, split along a natural boundary: the first drives the USB device side and the queues
heading towards the computer, the second drives the USB host side, the serial link, the status light
and the screensaver.

That split is chosen so that every queue between them has exactly one producer and exactly one
consumer — which is the condition that makes `SpscQueue` safe without locking. Locking would mean one
core spinning while the other holds a lock, on a part where both share a memory bus and the blocked
one is servicing USB with a deadline measured in microseconds.

Within a core, tasks are cooperative: each runs to completion before the next is considered. There is
nothing to synchronise and no stack to size, but a task that blocks stops everything behind it, so
each does a little work and returns.

The second core reports that it is still going round; the first refuses to feed the watchdog when
that report goes stale, and the device resets. A keyboard that has stopped responding is worse than
one that visibly reboots.

## Interoperability

The frame format, the message numbering and the USB identifiers match the firmware this project
reimplements. That is a deliberate constraint, not an accident of derivation, and the codec tests
assert byte-for-byte golden frames so it stays true.

What is deliberately *not* compatible is the stored settings format. The two carry different layouts,
and an image from one read as the other would pass its own checksum and yield settings that are
complete nonsense, so this firmware uses a different marker value and rejects the other's image.

## Security

The premise of a hardware switch is that the computer on one side cannot reach the computer on the
other. The only path from a computer into the firmware is the vendor interface, and it exists only in
configuration mode.

Even then, `MessageAdmissionPolicy` admits the computer to the configuration subset only: reading and
writing settings, saving, wiping, restarting, flashing the light. The messages that carry input are
not on that list and cannot be forged. A message wrapping another for the peer board is judged twice,
once as itself and once as what it carries, since admitting the wrapper alone would admit the entire
protocol through it.
