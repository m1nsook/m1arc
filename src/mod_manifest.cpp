#include "mod_manifest.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <string>
#include <system_error>
#include <tuple>
#include <vector>
#include <utility>

namespace m1arc {
namespace {
using json = nlohmann::json;
constexpr std::size_t kMaxMods = 128;
constexpr std::uintmax_t kMaxJsonBytes = 256 * 1024;
constexpr std::array<int, 3> kM1ArcVersion{M1ARC_VERSION_MAJOR, M1ARC_VERSION_MINOR, M1ARC_VERSION_PATCH};

bool ValidId(const std::string& name) {
    return !name.empty() && name.size() <= 96 &&
        std::all_of(name.begin(),name.end(),[](unsigned char c) {
            return (c>='a' && c<='z') || (c>='A' && c<='Z') ||
                   (c>='0' && c<='9') || c=='.' || c=='_' || c=='-';
        });
}

bool ParseVersion(const std::string& text,std::array<int,3>& version) {
    if (text.empty() || text.size() > 32) return false;
    std::size_t at=0;
    for (int part=0;part<3;part++) {
        if (at>=text.size() || !std::isdigit(static_cast<unsigned char>(text[at])))
            return false;
        int value=0;
        int digits=0;
        while (at<text.size() &&
               std::isdigit(static_cast<unsigned char>(text[at]))) {
            if (++digits>5) return false;
            value=value*10+(text[at++]-'0');
        }
        version[part]=value;
        if (part<2) {
            if (at>=text.size() || text[at++]!='.') return false;
        }
    }
    return at==text.size();
}

bool ReadJsonFile(const std::filesystem::path& path,json& output) {
    std::error_code ec;
    if (std::filesystem::is_symlink(path,ec) || ec) return false;
    if (!std::filesystem::is_regular_file(path,ec) || ec) return false;
    const auto bytes=std::filesystem::file_size(path,ec);
    if (ec || bytes==0 || bytes>kMaxJsonBytes) return false;
    std::ifstream stream(path,std::ios::binary);
    if (!stream) return false;
    try {
        output=json::parse(stream);
        return true;
    } catch (...) { return false; }
}

void Reject(ModLoadReport& report,const std::string& folder,const char* reason) {
    ++report.rejected;
    report.errors.push_back(folder+": "+reason);
}

} // namespace

ModLoadReport LoadManifests(const std::filesystem::path& pluginDirectory,
                            Registry& registry, bool refreshing) {
    ModLoadReport report;
    const auto root=pluginDirectory / L"mods";
    std::error_code ec;
    if (!std::filesystem::exists(root,ec)) return report;
    if (ec || !std::filesystem::is_directory(root,ec) || ec) {
        Reject(report,"mods","cannot read mod directory");
        return report;
    }

    // Deterministic traversal, with no recursive discovery or executable
    // entrypoints. The manifest is NOT a new scripting language.
    std::vector<std::filesystem::path> dirs;
    for (std::filesystem::directory_iterator it(root,ec),end;
         !ec && it!=end;it.increment(ec)) {
        if (it->is_symlink(ec)) { ec.clear(); continue; }
        if (it->is_directory(ec)) {
            if (dirs.size() >= kMaxMods) {
                Reject(report,"mods","too many mod directories (max 128)");
                break;
            }
            dirs.push_back(it->path());
        }
        ec.clear();
    }
    if (ec) Reject(report,"mods","directory enumeration failed");
    std::sort(dirs.begin(),dirs.end());

    for (const auto& folder:dirs) {
        const auto id=folder.filename().string();
        try {
        if (!ValidId(id)) {
            Reject(report,id,"invalid mod folder name");
            continue;
        }
        json manifest;
        if (!ReadJsonFile(folder / L"mod.json",manifest) ||
            !manifest.is_object()) {
            Reject(report,id,"missing or invalid mod.json");
            continue;
        }
        if (!manifest.contains("format") ||
            !manifest["format"].is_number_integer() ||
            manifest["format"].get<int>()!=1 ||
            !manifest.contains("id") || !manifest["id"].is_string() ||
            manifest["id"].get<std::string>()!=id ||
            !manifest.contains("name") || !manifest["name"].is_string() ||
            !manifest.contains("version") || !manifest["version"].is_string()) {
            Reject(report,id,"invalid manifest fields or folder/id mismatch");
            continue;
        }
        std::array<int,3> modVersion{};
        if (!ParseVersion(manifest["version"].get<std::string>(),modVersion)) {
            Reject(report,id,"invalid mod version");
            continue;
        }
        if (manifest.contains("requires")) {
            const auto& req=manifest["requires"];
            if (!req.is_object() || !req.contains("m1arc") ||
                !req["m1arc"].is_string()) {
                Reject(report,id,"invalid requires.m1arc version");
                continue;
            }
            std::array<int,3> minimum{};
            if (!ParseVersion(req["m1arc"].get<std::string>(),minimum) ||
                minimum>kM1ArcVersion) {
                Reject(report,id,"requires newer M1 Arc");
                continue;
            }
        }
        // Optional display metadata. Scopes are a fixed nine-value enum;
        // reject malformed values rather than displaying an arbitrary icon.
        std::string scope = "Miscellaneous";
        std::string shortDesc;
        if (manifest.contains("scope")) {
            if (!manifest["scope"].is_string()) {
                Reject(report,id,"scope must be a string");
                continue;
            }
            scope = manifest["scope"].get<std::string>();
            if (!ValidModScope(scope)) {
                Reject(report,id,"unknown scope (must match a documented category)");
                continue;
            }
        }
        if (manifest.contains("shortDesc")) {
            if (!manifest["shortDesc"].is_string()) {
                Reject(report,id,"shortDesc must be a string");
                continue;
            }
            shortDesc = manifest["shortDesc"].get<std::string>();
            if (shortDesc.size() > 180 ||
                std::any_of(shortDesc.begin(),shortDesc.end(),[](unsigned char c) {
                    return c < 0x20u;
                })) {
                Reject(report,id,"shortDesc exceeds 180 bytes or contains control characters");
                continue;
            }
        }
        // Optional author metadata must never prevent a working legacy mod from loading.
        const auto optionalText=[&](const char* key,std::size_t max) {
            const auto it=manifest.find(key);
            if (it==manifest.end() || !it->is_string()) return std::string{};
            auto value=it->get<std::string>();
            if (value.size()>max || std::any_of(value.begin(),value.end(),[](unsigned char c) {
                return c<0x20u || c==0x7fu;
            })) return std::string{};
            return value;
        };
        auto author=optionalText("author",120);
        auto nexusProfile=optionalText("nexusProfile",96);
        // One ASCII username segment only; no URL, escaping or path traversal.
        if (!std::all_of(nexusProfile.begin(),nexusProfile.end(),[](unsigned char c) {
            return (c>='a' && c<='z') || (c>='A' && c<='Z') ||
                   (c>='0' && c<='9') || c=='_' || c=='-';
        })) nexusProfile.clear();
        auto description=optionalText("description",1024);
        auto nexusProject=optionalText("nexusProject",256);
        // Accept only a canonical Cyberpunk 2077 Nexus project URL.
        constexpr std::string_view prefix="https://www.nexusmods.com/cyberpunk2077/mods/";
        const auto validProject=[&] {
            if (!nexusProject.starts_with(prefix)) return false;
            auto id=std::string_view(nexusProject).substr(prefix.size());
            if (!id.empty() && id.back()=='/') id.remove_suffix(1);
            return !id.empty() && id.size()<=12 && id.front()!='0' &&
                std::all_of(id.begin(),id.end(),[](char c){return c>='0' && c<='9';});
        };
        if (!validProject()) nexusProject.clear();
        json settings;
        // Fixed filename: no untrusted executable names or paths in manifests.
        if (!ReadJsonFile(folder / L"settings.json",settings) ||
            !registry.Register(id,manifest["name"].get<std::string>(),settings,
                               std::move(scope),std::move(shortDesc),manifest["version"].get<std::string>(),
                               std::move(author),std::move(nexusProfile),std::move(description),std::move(nexusProject),refreshing,manifest.value("tabs",json::array()))) {
            Reject(report,id,"invalid settings.json or registration failed");
            continue;
        }
        ++report.registered;
        report.loadedIds.push_back(id);
        } catch (...) {
            // Malformed inputs must NEVER unwind across the RED4ext DLL entrypoint.
            Reject(report,id,"invalid manifest or settings field type");
        }
    }
    return report;
}

ModLoadReport RefreshManifests(const std::filesystem::path& pluginDirectory, Registry& registry) {
    const auto before=registry.Snapshot();
    ModLoadReport report;
    if (pluginDirectory.empty()) {
        Reject(report,"mods","plugin directory unavailable");
    } else {
        report=LoadManifests(pluginDirectory,registry,true);
    }
    std::vector<std::string> diagnostics;
    for (const auto& old:before) {
        // Script-only registrations and the dev fixture are not file-backed.
        if (old.version.empty()) continue;
        if (std::find(report.loadedIds.begin(),report.loadedIds.end(),old.id)==report.loadedIds.end()) {
            ++report.retained;
            diagnostics.push_back("ARC_REFRESH_RETAINED: "+old.id);
        }
    }
    for (const auto& reason:report.errors)
        diagnostics.push_back("ARC_REFRESH_REJECTED: "+reason);
    diagnostics.insert(diagnostics.begin(),"Manifest refresh: "+std::to_string(report.registered)+
        " loaded; "+std::to_string(report.rejected)+" rejected; "+std::to_string(report.retained)+" retained");
    registry.SetRefreshDiagnostics(std::move(diagnostics));
    return report;
}

} // namespace m1arc
