#pragma once
namespace m1arc::diagnostics {
// The DXGI state is authoritative for exclusive mode; window geometry
// alone is only an estimate of borderless mode, not the game's setting.
constexpr const char* DisplayMode(bool known,bool fullscreen,bool geometry,bool fillsMonitor,bool framed) noexcept {
    if (!known) return "unknown";
    if (fullscreen) return "exclusive fullscreen";
    if (!geometry) return "windowed (geometry unavailable)";
    return fillsMonitor && !framed ? "borderless (estimated)" : "windowed";
}
constexpr const char* IdentityMatch(bool haveSwap,bool haveQueue,bool equal) noexcept {
    return !haveSwap || !haveQueue ? "unknown" : equal ? "yes" : "no";
}
}
