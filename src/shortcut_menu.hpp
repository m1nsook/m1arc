#pragma once
#include "registry.hpp"
#include "setting_rules.hpp"
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace m1arc::shortcuts {
using Json = nlohmann::json;
constexpr std::size_t Count = 8;
struct Slot {
    std::string mod, setting, kind, button;
    Json value;
    bool SameTarget(const Slot& other) const {
        return mod == other.mod && setting == other.setting && button == other.button;
    }
};
struct Config {
    bool enabled = false;
    std::array<std::optional<Slot>, Count> slots{};
    int Find(const Slot& target) const {
        for (std::size_t i=0;i<Count;++i)
            if (slots[i] && slots[i]->SameTarget(target)) return static_cast<int>(i);
        return -1;
    }
    int Free() const {
        for (std::size_t i=0;i<Count;++i) if (!slots[i]) return static_cast<int>(i);
        return -1;
    }
};
inline std::string Kind(SettingKind kind) {
    switch (kind) {
    case SettingKind::Boolean: return "boolean";
    case SettingKind::Integer: return "integer";
    case SettingKind::Float: return "float";
    case SettingKind::Choice: return "choice";
    case SettingKind::Action: return "action";
    case SettingKind::Hotkey: return "hotkey";
    }
    return {};
}
inline Slot Link(const ModView& mod, const SettingView& row, bool inlineButton=false) {
    Slot result{mod.id,row.id,Kind(row.kind),inlineButton?row.buttonId:std::string{},nullptr};
    if (!inlineButton && (row.kind==SettingKind::Integer || row.kind==SettingKind::Float || row.kind==SettingKind::Choice))
        result.value=row.value;
    return result;
}
inline Json Encode(const Config& config) {
    Json slots=Json::array();
    for (const auto& entry:config.slots) {
        if (!entry) { slots.push_back(nullptr); continue; }
        const auto& s=*entry;
        slots.push_back({{"mod",s.mod},{"setting",s.setting},{"kind",s.kind},{"button",s.button},{"value",s.value}});
    }
    return {{"format",1},{"enabled",config.enabled},{"slots",slots}};
}
inline Config Decode(const Json& doc) {
    Config result;
    if (!doc.is_object() || !doc.contains("format") || doc["format"]!=1) return result;
    if (doc.contains("enabled") && doc["enabled"].is_boolean()) result.enabled=doc["enabled"].get<bool>();
    if (!doc.contains("slots") || !doc["slots"].is_array()) return result;
    const auto& slots=doc["slots"];
    for (std::size_t i=0;i<Count && i<slots.size();++i) {
        try {
            const auto& j=slots[i];
            if (!j.is_object()) continue;
            Slot s{j.at("mod").get<std::string>(),j.at("setting").get<std::string>(),
                   j.at("kind").get<std::string>(),j.value("button",std::string{}),j.value("value",Json(nullptr))};
            if (s.mod.empty() || s.setting.empty() || s.mod.size()>128 || s.setting.size()>128 ||
                s.button.size()>128 || s.kind.size()>16 || result.Find(s)>=0) continue;
            if (s.kind!="boolean" && s.kind!="integer" && s.kind!="float" &&
                s.kind!="choice" && s.kind!="action" && s.kind!="hotkey") continue;
            if (s.button.empty()) {
                if (s.kind=="integer" && !s.value.is_number_integer()) continue;
                if (s.kind=="float" && !s.value.is_number()) continue;
                if (s.kind=="choice" && !s.value.is_string()) continue;
            }
            result.slots[i]=std::move(s);
        } catch (...) { /* Invalid slot never shifts other positions. */ }
    }
    return result;
}
inline Config Load(const StateStore& store) {
    try {
        const auto doc=Json::parse(store.Snapshot());
        if (doc.contains("shortcutMenu")) return Decode(doc.at("shortcutMenu"));
    } catch (...) {}
    return {};
}
inline bool Save(StateStore& store,const Config& config) {
    return store.Update([&](Json& doc) {
        if (doc.contains("shortcutMenu")) {
            const auto& old=doc.at("shortcutMenu");
            if (!old.is_object() || !old.contains("format") || old.at("format")!=1)
                throw std::runtime_error("Unsupported shortcut menu configuration");
        }
        doc["shortcutMenu"]=Encode(config);
    });
}
struct Resolved {
    const ModView* mod=nullptr;
    const SettingView* setting=nullptr;
    std::string reason;
    bool Available() const { return mod && setting && reason.empty(); }
};
inline Resolved Resolve(const std::vector<ModView>& mods,const Slot& slot) {
    for (const auto& mod:mods) if (mod.id==slot.mod) {
        for (const auto& setting:mod.settings) if (setting.id==slot.setting) {
            Resolved result{&mod,&setting,{}};
            if (Kind(setting.kind)!=slot.kind || (!slot.button.empty() && slot.button!=setting.buttonId))
                result.reason="Target changed";
            else if (!rules::Blocked(mod,setting).empty()) result.reason="Disabled by another setting";
            else if (slot.button.empty() && slot.kind=="choice" &&
                     (!slot.value.is_string() || std::find(setting.choices.begin(),setting.choices.end(),slot.value.get<std::string>())==setting.choices.end()))
                result.reason="Saved option no longer exists";
            else if (slot.button.empty() && (slot.kind=="integer" || slot.kind=="float") &&
                     (!slot.value.is_number() || slot.value.get<double>()<setting.minimum || slot.value.get<double>()>setting.maximum))
                result.reason="Saved value outside current range";
            return result;
        }
        return {&mod,nullptr,"Setting unavailable"};
    }
    return {nullptr,nullptr,"Mod unavailable"};
}
// Same clockwise convention as the visual geometry, with slot zero at north.
inline int Direction(float x,float y,float deadZone) {
    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x,y)<=deadZone) return -1;
    constexpr float step=0.7853981633974483f;
    const float angle=std::atan2(x,-y);
    const int sector=static_cast<int>(std::floor(angle/step+.5f));
    return (sector+8)%8;
}
} // namespace m1arc::shortcuts
