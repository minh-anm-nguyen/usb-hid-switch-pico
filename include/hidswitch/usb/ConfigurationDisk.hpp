#pragma once

#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::usb {

/// Receives firmware written onto the configuration volume.
///
/// Dragging a firmware file onto a disk is how these devices are normally
/// updated, and the file is recognised on the way past rather than being stored
/// and examined afterwards — there is nowhere to store it.
class IFirmwareInstallListener {
public:
    IFirmwareInstallListener() = default;
    IFirmwareInstallListener(const IFirmwareInstallListener&) = delete;
    IFirmwareInstallListener& operator=(const IFirmwareInstallListener&) = delete;

    virtual ~IFirmwareInstallListener() = default;

    /// One block of a firmware file, in order.
    ///
    /// `blockNumber` counts from zero and `blockCount` says how many there are
    /// in total, so the last one is recognisable without waiting for the write
    /// to stop.
    virtual void onFirmwareBlockReceived(std::uint32_t blockNumber, std::uint32_t blockCount,
                                         util::Span<const std::byte> payload) = 0;

protected:
    IFirmwareInstallListener(IFirmwareInstallListener&&) = default;
    IFirmwareInstallListener& operator=(IFirmwareInstallListener&&) = default;
};

/// The small volume the device presents in configuration mode.
///
/// It holds one file: a page that, opened in a browser, talks back to the
/// device over the same USB connection. Carrying the page inside the firmware
/// means there is nothing to install, nothing to keep in step with the firmware
/// version, and nothing that stops working when a website goes away.
class ConfigurationDisk {
public:
    /// Registers who receives firmware written onto the volume.
    static void setInstallListener(IFirmwareInstallListener* listener) noexcept;
};

}  // namespace hidswitch::usb
