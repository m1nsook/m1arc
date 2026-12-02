#pragma once

#include <RED4ext/Api/v1/PluginHandle.hpp>
#include <RED4ext/Api/v1/Sdk.hpp>

namespace m1arc {
bool InstallPresentationHooks(RED4ext::v1::PluginHandle handle,
                              const RED4ext::v1::Sdk& sdk) noexcept;
void UninstallPresentationHooks(RED4ext::v1::PluginHandle handle,
                                const RED4ext::v1::Sdk& sdk) noexcept;
}
