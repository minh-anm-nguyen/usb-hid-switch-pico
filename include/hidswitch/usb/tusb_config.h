#ifndef HIDSWITCH_TUSB_CONFIG_H
#define HIDSWITCH_TUSB_CONFIG_H

/* Configuration for the USB stack.
 *
 * The unusual thing about this device is that it is a USB host and a USB
 * device at the same time, on the same chip. The host port is where a keyboard
 * or mouse plugs in; the device port is what the computer sees. The part has
 * only one hardware USB controller, so the host side runs on a software
 * implementation driven by the programmable IO blocks, and this file is where
 * the two halves are told about each other.
 *
 * Included by the stack's own headers by that name, so it has to be reachable
 * as <tusb_config.h> rather than by its path here.
 */

#define CFG_TUSB_OS OPT_OS_PICO

/* ---------------------------------------------------------------------------
 *  Device side: what the computer sees
 * ------------------------------------------------------------------------- */

#define CFG_TUD_ENABLED 1

/* The hardware controller. */
#define BOARD_TUD_RHPORT 0

#ifndef BOARD_DEVICE_RHPORT_SPEED
#define BOARD_DEVICE_RHPORT_SPEED OPT_MODE_FULL_SPEED
#endif

#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | BOARD_DEVICE_RHPORT_SPEED)

#ifndef CFG_TUD_ENDPOINT0_SIZE
#define CFG_TUD_ENDPOINT0_SIZE 64
#endif

/* Three HID interfaces: the primary one, the relative pointer, and the
   settings channel that only exists in configuration mode. The stack sizes its
   internal tables from this, so it counts the largest shape the device can
   take rather than the one it currently has. */
#define CFG_TUD_HID 3

/* The disk holding the configuration page. */
#define CFG_TUD_MSC 1

#define CFG_TUD_CDC 0

/* Large enough for the longest report the device sends, which is the
   twelve-byte settings frame plus its identifier. */
#define CFG_TUD_HID_EP_BUFSIZE 32

/* One disk sector. */
#define CFG_TUD_MSC_EP_BUFSIZE 512

/* ---------------------------------------------------------------------------
 *  Host side: where the keyboard and mouse plug in
 * ------------------------------------------------------------------------- */

#define CFG_TUH_ENABLED 1

/* The software controller on the programmable IO blocks. */
#define CFG_TUH_RPI_PIO_USB 1
#define BOARD_TUH_RHPORT 1

#define CFG_TUSB_RHPORT1_MODE (OPT_MODE_HOST | BOARD_DEVICE_RHPORT_SPEED)

/* A hub is supported so that a keyboard and a mouse can share one port, which
   is what people do when they have more devices than the case has sockets. */
#define CFG_TUH_HUB 1

/* Devices behind that hub, not counting the hub itself. */
#define CFG_TUH_DEVICE_MAX 4

/* Interfaces per device. Composite keyboards routinely present several — a
   keyboard, a pointer, media keys — and each is a separate interface. */
#define CFG_TUH_HID (3 * CFG_TUH_DEVICE_MAX)

#define CFG_TUH_HID_EPIN_BUFSIZE 64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64

/* Long enough for the report descriptor of a complicated keyboard. A device
   whose descriptor does not fit cannot be understood at all, and 512 bytes
   covers everything short of the most elaborate programmable boards. */
#define CFG_TUH_ENUMERATION_BUFSIZE 512

/* ---------------------------------------------------------------------------
 *  Memory
 * ------------------------------------------------------------------------- */

#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif

#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))
#endif

#endif /* HIDSWITCH_TUSB_CONFIG_H */
