#include "shortcut_menu.hpp"
#include "check.hpp"
#include <filesystem>
#include <chrono>
using namespace m1arc;
using namespace m1arc::shortcuts;
int main() {
    Config config;
    REQUIRE(!config.enabled);
    REQUIRE(config.Free()==0);
    ModView mod; mod.id="example.mod";
    SettingView toggle; toggle.id="enabled"; toggle.kind=SettingKind::Boolean; toggle.value=true;
    SettingView number; number.id="weight"; number.kind=SettingKind::Integer;
    number.minimum=0; number.maximum=100; number.value=50; number.buttonId="apply";
    mod.settings={toggle,number};
    config.enabled=true;
    config.slots[0]=Link(mod,toggle);
    config.slots[2]=Link(mod,number);
    config.slots[7]=Link(mod,number,true);
    REQUIRE(config.Find(Link(mod,number))==2);
    REQUIRE(config.Find(Link(mod,number,true))==7);
    REQUIRE(config.Free()==1);
    auto json=Encode(config);
    REQUIRE(json.at("slots").size()==8);
    auto loaded=Decode(json);
    REQUIRE(Encode(loaded)==json);
    REQUIRE(!loaded.slots[1]);
    REQUIRE(loaded.slots[2]->value==50);
    json["slots"][1]=json["slots"][0];
    json["slots"][3]=42;
    auto bad=Decode(json);
    REQUIRE(!bad.slots[1] && !bad.slots[3] && bad.slots[7]);
    REQUIRE(!Decode(Json{{"format",2},{"enabled",true}}).enabled);
    std::vector<ModView> mods{mod};
    REQUIRE(Resolve(mods,*loaded.slots[2]).Available());
    mods[0].settings[0].value=false;
    REQUIRE(!Resolve(mods,*loaded.slots[2]).Available());
    REQUIRE(Resolve(mods,*loaded.slots[0]).Available());
    mods[0].settings[0].value=true;
    mods[0].settings[1].maximum=40;
    REQUIRE(!Resolve(mods,*loaded.slots[2]).Available());
    REQUIRE(Resolve(mods,*loaded.slots[7]).Available());
    mods.clear();
    REQUIRE(!Resolve(mods,*loaded.slots[7]).Available());
    REQUIRE(Direction(0,0,10)==-1);
    REQUIRE(Direction(0,-20,10)==0);
    REQUIRE(Direction(20,-20,10)==1);
    REQUIRE(Direction(20,0,10)==2);
    REQUIRE(Direction(0,20,10)==4);
    REQUIRE(Direction(-20,-20,10)==7);
    const auto dir=std::filesystem::temp_directory_path()/("m1arc-shortcut-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    StateStore store;
    store.Configure(dir/"settings.json");
    REQUIRE(store.Update([](Json& doc){doc["values"]["example.mod"]["enabled"]=true;}));
    REQUIRE(Save(store,config));
    StateStore reopened;
    reopened.Configure(dir/"settings.json");
    REQUIRE(Encode(Load(reopened))==Encode(config));
    REQUIRE(Json::parse(reopened.Snapshot())["values"]["example.mod"]["enabled"]==true);
    REQUIRE(reopened.Update([](Json& doc){doc["shortcutMenu"]["format"]=99;}));
    REQUIRE(!Save(reopened,config));
    std::filesystem::remove_all(dir);
}
