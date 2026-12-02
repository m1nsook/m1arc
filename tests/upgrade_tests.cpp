#include "upgrade.hpp"
#include "check.hpp"
#include <filesystem>
using namespace m1arc;
int main() {
    namespace fs=std::filesystem;
    const auto path=fs::temp_directory_path()/"m1arc_upgrade_tests"/"settings.json";
    std::error_code ec;
    fs::remove_all(path.parent_path(),ec);
    StateStore store;
    store.Configure(path);
    REQUIRE(store.Ready());
    REQUIRE(!upgrade::ExperimentalGamepadEnabled(nlohmann::json::parse(store.Snapshot())));
    REQUIRE(!upgrade::ExperimentalGamepadEnabled({{"overlay", {{"experimental_gamepad", "true"}}}}));
    REQUIRE(store.Update([](auto& d) { d["overlay"]["experimental_gamepad"] = true; }));
    StateStore enabled;
    enabled.Configure(path);
    REQUIRE(upgrade::ExperimentalGamepadEnabled(nlohmann::json::parse(enabled.Snapshot())));
    REQUIRE(store.Update([](auto& d) { d["overlay"]["experimental_gamepad"] = false; }));
    StateStore disabled;
    disabled.Configure(path);
    REQUIRE(!upgrade::ExperimentalGamepadEnabled(nlohmann::json::parse(disabled.Snapshot())));
    REQUIRE(upgrade::Version("1.0.10")>upgrade::Version("1.0.2"));
    REQUIRE(store.Update([](auto& d){
        d["overlay"]={{"hotkey",32},{"dark",true}};
        d["values"]["example"]["enabled"]=false;
        d["profiles"]["custom"]={{"example",{{"enabled",true}}}};
        d["language"]="ko_KR";
    }));
    auto legacy=nlohmann::json::parse(store.Snapshot());
    REQUIRE(upgrade::NeedsShortcut(legacy));
    REQUIRE(upgrade::SavedShortcut(legacy)==0);
    REQUIRE(upgrade::Prepare(store));
    REQUIRE(nlohmann::json::parse(store.Snapshot())==legacy);
    // Exiting before saving must not mark the migration completed.
    StateStore interrupted;
    interrupted.Configure(path);
    REQUIRE(upgrade::NeedsShortcut(nlohmann::json::parse(interrupted.Snapshot())));
    const int chord=PackMenuShortcut(0x79,kMenuCtrl);
    REQUIRE(store.Update([&](auto& d){upgrade::SaveShortcut(d,chord);}));
    StateStore restarted;
    restarted.Configure(path);
    auto next=nlohmann::json::parse(restarted.Snapshot());
    REQUIRE(!upgrade::NeedsShortcut(next));
    REQUIRE(upgrade::SavedShortcut(next)==chord);
    REQUIRE(upgrade::Completed(next)==upgrade::Current);
    REQUIRE(upgrade::Field(next,"previous_version")=="1.0.0");
    REQUIRE(upgrade::WelcomePending(next));
    REQUIRE(next["values"]==legacy["values"]);
    REQUIRE(next["profiles"]==legacy["profiles"]);
    REQUIRE(next["language"]==legacy["language"]);
    REQUIRE(next["overlay"]["dark"]==legacy["overlay"]["dark"]);
    REQUIRE(upgrade::Acknowledge(restarted));
    StateStore again;
    again.Configure(path);
    REQUIRE(!upgrade::WelcomePending(nlohmann::json::parse(again.Snapshot())));
    REQUIRE(again.Update([](auto& d){upgrade::SaveShortcut(d,PackMenuShortcut(0x78,0));}));
    REQUIRE(!upgrade::WelcomePending(nlohmann::json::parse(again.Snapshot())));
    // A user upgrading from 1.0.10 keeps the existing key and every saved value.
    REQUIRE(again.Update([&](auto& d) {
        d["upgrade"]["completed_version"]="1.0.10";
        d["upgrade"]["welcome_version"]="1.0.10";
        d["upgrade"]["acknowledged_version"]="1.0.10";
        d["overlay"]["hotkey"]=0x79;
        d["overlay"]["hotkey_modifiers"]=kMenuCtrl;
    }));
    const auto oldStable=nlohmann::json::parse(again.Snapshot());
    REQUIRE(upgrade::Prepare(again));
    const auto upgraded=nlohmann::json::parse(again.Snapshot());
    REQUIRE(!upgrade::NeedsShortcut(upgraded));
    REQUIRE(upgrade::SavedShortcut(upgraded)==chord);
    REQUIRE(upgraded["values"]==oldStable["values"]);
    REQUIRE(upgraded["profiles"]==oldStable["profiles"]);
    REQUIRE(upgraded["language"]==oldStable["language"]);
    REQUIRE(upgraded["overlay"]==oldStable["overlay"]);
    if (upgrade::Version(upgrade::Current)>upgrade::Version("1.0.10")) {
        REQUIRE(upgrade::Completed(upgraded)==upgrade::Current);
        REQUIRE(upgrade::WelcomePending(upgraded));
    }
    nlohmann::json fresh={{"schema",1},{"values",nlohmann::json::object()},{"profiles",nlohmann::json::object()}};
    REQUIRE(!upgrade::NeedsShortcut(fresh));
    upgrade::SaveShortcut(fresh,chord);
    REQUIRE(upgrade::Field(fresh,"previous_version").empty());
    REQUIRE(upgrade::WelcomePending(fresh));
    REQUIRE(again.Update([](auto& d) {
        d["upgrade"]["completed_version"]="1.1.0";
        d["upgrade"]["welcome_version"]="1.1.0";
        d["overlay"]["language"]="pl_PL";
    }));
    const auto previous110 = nlohmann::json::parse(again.Snapshot());
    REQUIRE(upgrade::Prepare(again));
    auto migrated = nlohmann::json::parse(again.Snapshot());
    REQUIRE(upgrade::SavedShortcut(migrated)==chord);
    REQUIRE(!upgrade::ExperimentalGamepadEnabled(migrated));
    REQUIRE(upgrade::SavedControllerShortcut(migrated)==0);
    REQUIRE(upgrade::KeyboardShortcutEnabled(migrated));
    REQUIRE(migrated["overlay"]==previous110["overlay"]);
    REQUIRE(migrated["values"]==previous110["values"]);
    REQUIRE(migrated["profiles"]==previous110["profiles"]);

    constexpr auto controller = kControllerLT | 0x0002u;
    REQUIRE(again.Update([](auto& d) {
        upgrade::SaveControllerShortcut(d, controller);
        d["overlay"]["keyboard_shortcut_enabled"]=false;
    }));
    StateStore controllerRestart;
    controllerRestart.Configure(path);
    auto controllerState = nlohmann::json::parse(controllerRestart.Snapshot());
    REQUIRE(upgrade::SavedControllerShortcut(controllerState)==controller);
    REQUIRE(!upgrade::KeyboardShortcutEnabled(controllerState));
    REQUIRE(upgrade::SavedShortcut(controllerState)==chord);
    REQUIRE(controllerRestart.Update([](auto& d) { upgrade::SaveControllerShortcut(d, 0); }));
    auto cleared = nlohmann::json::parse(controllerRestart.Snapshot());
    REQUIRE(upgrade::SavedControllerShortcut(cleared)==0);
    REQUIRE(upgrade::ControllerShortcutConfigured(cleared));
    REQUIRE(upgrade::SavedShortcut(cleared)==chord);
    for (const auto malformed : {nlohmann::json(-1), nlohmann::json(1ull<<32),
                                 nlohmann::json("LB + UP"), nlohmann::json(2.5)}) {
        cleared["overlay"]["controller_shortcut"]=malformed;
        REQUIRE(upgrade::SavedControllerShortcut(cleared)==0);
    }
    nlohmann::json controllerOnly = nlohmann::json::object();
    upgrade::SaveControllerShortcut(controllerOnly, controller);
    REQUIRE(upgrade::WelcomePending(controllerOnly));
    REQUIRE(upgrade::SavedShortcut(controllerOnly)==0);
    REQUIRE(upgrade::SavedControllerShortcut(controllerOnly)==controller);
    fs::remove_all(path.parent_path(),ec);
}
