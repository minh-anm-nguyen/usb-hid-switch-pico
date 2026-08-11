/* Places the configuration disk image in the flash region the memory map
 * reserves for it.
 *
 * The image is built during the build from webconfig/config.html and included
 * here verbatim. Doing it this way rather than as a C array means the page is
 * edited as a page, and the bytes in flash are exactly the bytes the tool
 * produced.
 */

    .section .section_disk, "a"
    .global hidswitchDiskImageBegin

hidswitchDiskImageBegin:
    .incbin HIDSWITCH_DISK_IMAGE_PATH

    .global hidswitchDiskImageEnd
hidswitchDiskImageEnd:
