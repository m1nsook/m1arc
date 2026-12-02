#pragma once
#include <filesystem>
#include <system_error>

namespace m1arc {
inline constexpr char kControllerExperimentMarker[]="controller-experiment.enable";

// Checked once on plugin load. A directory, symlink or failed lookup
// never opts the player into experimental input handling.
inline bool ControllerExperimentInstalled(const std::filesystem::path& pluginFolder) noexcept try {
    std::error_code ec;
    const auto status=std::filesystem::symlink_status(pluginFolder/kControllerExperimentMarker,ec);
    return !ec && std::filesystem::is_regular_file(status);
} catch (...) { return false; }
}
