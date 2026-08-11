#pragma once

#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/switching/ScreenLayout.hpp"
#include "hidswitch/util/StaticVector.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace hidswitch::core::switching {

/// What has to happen for a computer to move between its own virtual desktops.
///
/// Nothing is sent from here. The plan describes what should be sent, and the
/// caller — which owns the queues and knows which computer is listening — sends
/// it. That separation is what lets each system's peculiarities be tested by
/// examining a plan instead of by watching a screen.
struct DesktopSwitchPlan {
    /// Reports needed to persuade the system to change desktop. Empty for the
    /// systems that need no persuading.
    static constexpr std::size_t kMaxReports = 8;
    util::StaticVector<input::MouseReport, kMaxReports> reports;

    /// The edge of the new desktop the pointer should arrive on. Entering from
    /// the side it was pushed towards keeps the movement continuous.
    ScreenEdge entryEdge = ScreenEdge::None;

    /// True when pointer movement should be sent as relative from now on,
    /// rather than as a position.
    ///
    /// Windows arranges virtual desktops in a space an absolute pointer cannot
    /// address: a position always refers to the desktop currently in view, so
    /// stating one would drag the pointer back. Relative movement is the only
    /// way to stay on a desktop other than the first.
    bool useRelativePointer = false;
};

/// One system's way of moving between virtual desktops.
///
/// There is no common mechanism. Linux treats every desktop as one large
/// screen, so nothing is needed at all. Windows needs the pointer switched to
/// relative movement. macOS needs to be nudged across the boundary with a
/// short run of relative movements after being placed at the edge. Each of
/// these is a strategy, chosen from the configured operating system.
class IDesktopSwitchStrategy {
public:
    IDesktopSwitchStrategy() = default;
    IDesktopSwitchStrategy(const IDesktopSwitchStrategy&) = delete;
    IDesktopSwitchStrategy& operator=(const IDesktopSwitchStrategy&) = delete;

    virtual ~IDesktopSwitchStrategy() = default;

    /// Plans a move to `targetScreenIndex`, travelling in `direction`.
    ///
    /// `heldButtons` is passed through to the reports that need it, so that a
    /// drag in progress survives the move.
    [[nodiscard]] virtual DesktopSwitchPlan planSwitch(ScreenEdge direction,
                                                       std::uint32_t targetScreenIndex,
                                                       std::uint8_t heldButtons) const noexcept = 0;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

protected:
    IDesktopSwitchStrategy(IDesktopSwitchStrategy&&) = default;
    IDesktopSwitchStrategy& operator=(IDesktopSwitchStrategy&&) = default;

    /// The edge a pointer travelling in `direction` should arrive on: pushing
    /// right means entering from the left of the next desktop.
    [[nodiscard]] static ScreenEdge entryEdgeFor(ScreenEdge direction) noexcept;
};

/// For systems that treat their desktops as one continuous screen.
///
/// Linux and Android need nothing: the window manager has already joined the
/// desktops into a single coordinate space, so an absolute position moves
/// between them by itself. Configuring such a system with more than one screen
/// is a mistake rather than a feature, but doing nothing is harmless.
class ContinuousDesktopSwitchStrategy final : public IDesktopSwitchStrategy {
public:
    [[nodiscard]] DesktopSwitchPlan planSwitch(ScreenEdge direction,
                                               std::uint32_t targetScreenIndex,
                                               std::uint8_t heldButtons) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "continuous"; }
};

/// For Windows, where desktops beyond the first are only reachable with
/// relative pointer movement.
class WindowsDesktopSwitchStrategy final : public IDesktopSwitchStrategy {
public:
    [[nodiscard]] DesktopSwitchPlan planSwitch(ScreenEdge direction,
                                               std::uint32_t targetScreenIndex,
                                               std::uint8_t heldButtons) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "windows"; }
};

/// For macOS, which will not follow an absolute pointer across a desktop
/// boundary and has to be nudged.
///
/// The sequence is: place the pointer at the middle of the edge being crossed —
/// the middle, so that desktops of different heights all have something there —
/// then send several small relative movements in the direction of travel. One
/// movement is not reliably enough, which is why there are several.
///
/// The relative movements carry no buttons even when a drag is in progress. A
/// button repeated on the relative interface would be left pressed there when
/// the absolute interface releases it, and the pointer would stay stuck down
/// afterwards.
class MacOsDesktopSwitchStrategy final : public IDesktopSwitchStrategy {
public:
    /// How far each nudge moves, in pointer units.
    static constexpr std::int16_t kNudgeDistance = 10;

    /// How many nudges. One is not reliably enough for the boundary to be
    /// recognised.
    static constexpr std::size_t kNudgeCount = 5;

    [[nodiscard]] DesktopSwitchPlan planSwitch(ScreenEdge direction,
                                               std::uint32_t targetScreenIndex,
                                               std::uint8_t heldButtons) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "macos"; }
};

/// Picks the strategy matching a computer's configured operating system.
///
/// Holding the strategies as members rather than allocating them keeps the
/// whole thing a few bytes of vtable pointers and lets it live in the
/// composition root alongside everything else.
class DesktopSwitchStrategySelector {
public:
    DesktopSwitchStrategySelector() = default;

    [[nodiscard]] const IDesktopSwitchStrategy& forOperatingSystem(
        OperatingSystem operatingSystem) const noexcept;

private:
    ContinuousDesktopSwitchStrategy continuous_;
    WindowsDesktopSwitchStrategy windows_;
    MacOsDesktopSwitchStrategy macOs_;
};

}  // namespace hidswitch::core::switching
