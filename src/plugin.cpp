// M1 Arc RED4ext plugin: native REDscript settings and standalone ImGui.
// CET may coexist; we neither depend on it nor modify its state.
#include "registry.hpp"
#include "mod_manifest.hpp"
#include "localization.hpp"
#ifdef M1ARC_ENABLE_DEV_PREVIEW
#include "dev_fixture.hpp"
#endif
#include "graphics.hpp"
#include "input.hpp"
#include "breach_select.hpp"
#include "state.hpp"
#include "upgrade.hpp"
#include "disk_logs.hpp"
#include "system_diagnostics.hpp"
#include "controller_experiment.hpp"


#include <RED4ext/Api/v1/GameState.hpp>
#include <RED4ext/GameStates.hpp>

#include <RED4ext/RED4ext.hpp>
#include <Windows.h>
#include <winver.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace {
using RED4ext::CString;
using RED4ext::CStackFrame;
using RED4ext::IScriptable;

void Version(IScriptable*,CStackFrame* frame,CString* output,const RED4ext::rtti::IType*)
{
    frame->code++;
    if (output) *output=CString(M1ARC_BUILD_VERSION);
}
void Register(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString id,title,definitions;
    RED4ext::GetParameter(frame,&id);
    RED4ext::GetParameter(frame,&title);
    RED4ext::GetParameter(frame,&definitions);
    frame->code++;
    bool ok=false;
    try {
        const auto schema=nlohmann::json::parse(definitions.c_str());
        ok=m1arc::Settings().Register(id.c_str(),title.c_str(),schema);
    } catch (...) {}
    if (output) *output=ok;
}
void GetValue(IScriptable*,CStackFrame* frame,CString* output,const RED4ext::rtti::IType*)
{
    CString mod,key;
    RED4ext::GetParameter(frame,&mod);
    RED4ext::GetParameter(frame,&key);
    frame->code++;
    if (output) {
        const auto found=m1arc::Settings().Get(mod.c_str(),key.c_str());
        const auto value=found ? found->dump() : "null";
        *output=CString(value.c_str());
    }
}
void SetValue(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString mod,key,value;
    RED4ext::GetParameter(frame,&mod);
    RED4ext::GetParameter(frame,&key);
    RED4ext::GetParameter(frame,&value);
    frame->code++;
    bool ok=false;
    try {
        ok=m1arc::Settings().Set(mod.c_str(),key.c_str(),
                                 nlohmann::json::parse(value.c_str()));
    } catch (...) {}
    if (output) *output=ok;
}

// Called by the owning REDscript mod from its ordinary update logic.
// Actions do not execute code from JSON and are not persistent.
void ConsumeAction(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, action;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &action);
    frame->code++;
    if (output) *output = m1arc::Settings().ConsumeAction(mod.c_str(), action.c_str());
}
// Explicit mod diagnostics; never scans shared REDscript or RED4ext logs.
void LogMod(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString mod,level,message;
    RED4ext::GetParameter(frame,&mod);
    RED4ext::GetParameter(frame,&level);
    RED4ext::GetParameter(frame,&message);
    frame->code++;
    bool ok=false;
    try {
        const auto parsed=m1arc::ParseLogLevel(level.c_str());
        if (parsed) ok=m1arc::Settings().AppendLog(mod.c_str(),*parsed,message.c_str());
    } catch (...) {}
    if (output) *output=ok;
}
void GetBool(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    frame->code++;
    if (!output) return;
    const auto value = m1arc::Settings().Get(mod.c_str(), key.c_str());
    *output = value && value->is_boolean() ? value->get<bool>() : false;
}
void GetInt(IScriptable*, CStackFrame* frame, std::int32_t* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    frame->code++;
    if (!output) return;
    const auto value = m1arc::Settings().Get(mod.c_str(), key.c_str());
    *output = value && value->is_number_integer()
        ? value->get<std::int32_t>() : 0;
}
void GetFloat(IScriptable*, CStackFrame* frame, float* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    frame->code++;
    if (!output) return;
    const auto value = m1arc::Settings().Get(mod.c_str(), key.c_str());
    *output = 0.0f;
    if (!value || !value->is_number_float()) return;
    const double number = value->get<double>();
    if (std::isfinite(number) &&
        std::abs(number) <= std::numeric_limits<float>::max())
        *output = static_cast<float>(number);
}
void GetString(IScriptable*, CStackFrame* frame, CString* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    frame->code++;
    if (!output) return;
    const auto value = m1arc::Settings().Get(mod.c_str(), key.c_str());
    const std::string text = value && value->is_string()
        ? value->get<std::string>() : std::string{};
    *output = CString(text.c_str());
}
void Revision(IScriptable*, CStackFrame* frame, std::int32_t* output, const RED4ext::rtti::IType*)
{
    frame->code++;
    if (output) *output = m1arc::Store().Revision();
}
void SetBool(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    bool value = false;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    RED4ext::GetParameter(frame, &value);
    frame->code++;
    if (output) *output = m1arc::Settings().Set(mod.c_str(), key.c_str(), value);
}
void SetInt(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    std::int32_t value = 0;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    RED4ext::GetParameter(frame, &value);
    frame->code++;
    if (output) *output = m1arc::Settings().Set(mod.c_str(), key.c_str(), value);
}
void SetFloat(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, key;
    float value = 0.0f;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    RED4ext::GetParameter(frame, &value);
    frame->code++;
    if (output) *output = m1arc::Settings().Set(mod.c_str(), key.c_str(), value);
}
void SetString(IScriptable*, CStackFrame* frame, bool* output, const RED4ext::rtti::IType*)
{
    CString mod, key, value;
    RED4ext::GetParameter(frame, &mod);
    RED4ext::GetParameter(frame, &key);
    RED4ext::GetParameter(frame, &value);
    frame->code++;
    if (output) *output = m1arc::Settings().Set(mod.c_str(), key.c_str(), std::string(value.c_str()));
}

void ResetValue(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString mod,key;
    RED4ext::GetParameter(frame,&mod);
    RED4ext::GetParameter(frame,&key);
    frame->code++;
    if (output) *output=m1arc::Settings().Reset(mod.c_str(),key.c_str());
}
void ResetMod(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString mod;
    RED4ext::GetParameter(frame,&mod);
    frame->code++;
    if (output) *output=m1arc::Settings().ResetMod(mod.c_str());
}
void SaveProfile(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString name;
    RED4ext::GetParameter(frame,&name);
    frame->code++;
    if (output) *output=m1arc::Settings().SaveProfile(name.c_str());
}
void LoadProfile(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString name;
    RED4ext::GetParameter(frame,&name);
    frame->code++;
    if (output) *output=m1arc::Settings().LoadProfile(name.c_str());
}
void DeleteProfile(IScriptable*,CStackFrame* frame,bool* output,const RED4ext::rtti::IType*)
{
    CString name;
    RED4ext::GetParameter(frame,&name);
    frame->code++;
    if (output) *output=m1arc::Settings().DeleteProfile(name.c_str());
}

bool GameStateContinue(RED4ext::CGameApplication*) { return true; }
bool BaseInitializationFinished(RED4ext::CGameApplication*)
{
    m1arc::InputRouter::Get().ArmFirstRun();
    m1arc::RenderBridge::Get().LogInfo(
        "[Lifecycle] Game base initialized; shortcut setup armed");
    return true;
}
RED4ext::v1::GameState baseGameCallbacks{
    &GameStateContinue, &GameStateContinue, &BaseInitializationFinished
};

void RegisterTypes() {}
void PostRegisterTypes()
{
    auto* rtti=RED4ext::CRTTISystem::Get();
    if (!rtti) return;
    const auto add=[&](const char* name,
                       RED4ext::NativeFunction<void*> callback,
                       const char* type,const char* const* args,
                       std::size_t count) {
        auto* fn=RED4ext::CGlobalFunction::Create(name,name,callback);
        fn->flags=RED4ext::CBaseFunction::Flags{
            .isNative=true,.isStatic=true
        };
        fn->SetReturnType(type);
        for (std::size_t i=0;i<count;++i)
            fn->AddParam("String",args[i]);
        rtti->RegisterFunction(fn);
    };
    const char* one[]={"name"};
    const char* two[]={"modId","settingId"};
    const char* three[]={"modId","settingId","payload"};
    const char* registerArgs[]={"modId","displayName","schemaJson"};
    const char* logArgs[]={"modId","level","message"};
    add("M1Arc_Log",reinterpret_cast<RED4ext::NativeFunction<void*>>(&LogMod),"Bool",logArgs,3);

    add("M1Arc_Version",reinterpret_cast<RED4ext::NativeFunction<void*>>(&Version),"String",nullptr,0);
    add("M1Arc_RegisterJson",reinterpret_cast<RED4ext::NativeFunction<void*>>(&Register),"Bool",registerArgs,3);
    add("M1Arc_GetJson",reinterpret_cast<RED4ext::NativeFunction<void*>>(&GetValue),"String",two,2);
    add("M1Arc_ConsumeAction",reinterpret_cast<RED4ext::NativeFunction<void*>>(&ConsumeAction),"Bool",two,2);
    add("M1Arc_GetBool",reinterpret_cast<RED4ext::NativeFunction<void*>>(&GetBool),"Bool",two,2);
    add("M1Arc_GetInt",reinterpret_cast<RED4ext::NativeFunction<void*>>(&GetInt),"Int32",two,2);
    add("M1Arc_GetFloat",reinterpret_cast<RED4ext::NativeFunction<void*>>(&GetFloat),"Float",two,2);
    add("M1Arc_GetString",reinterpret_cast<RED4ext::NativeFunction<void*>>(&GetString),"String",two,2);
    add("M1Arc_Revision",reinterpret_cast<RED4ext::NativeFunction<void*>>(&Revision),"Int32",nullptr,0);
    add("M1Arc_SetJson",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SetValue),"Bool",three,3);
    // Typed setters keep REDscript consumers free from hand-escaped JSON.
    const auto addTypedSetter=[&](const char* name,
                                  RED4ext::NativeFunction<void*> callback,
                                  const char* valueType) {
        auto* fn=RED4ext::CGlobalFunction::Create(name,name,callback);
        fn->flags=RED4ext::CBaseFunction::Flags{
            .isNative=true,.isStatic=true
        };
        fn->SetReturnType("Bool");
        fn->AddParam("String","modId");
        fn->AddParam("String","settingId");
        fn->AddParam(valueType,"value");
        rtti->RegisterFunction(fn);
    };
    addTypedSetter("M1Arc_SetBool",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SetBool),"Bool");
    addTypedSetter("M1Arc_SetInt",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SetInt),"Int32");
    addTypedSetter("M1Arc_SetFloat",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SetFloat),"Float");
    addTypedSetter("M1Arc_SetString",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SetString),"String");

    add("M1Arc_ResetSetting",reinterpret_cast<RED4ext::NativeFunction<void*>>(&ResetValue),"Bool",two,2);
    add("M1Arc_ResetMod",reinterpret_cast<RED4ext::NativeFunction<void*>>(&ResetMod),"Bool",one,1);
    add("M1Arc_SaveProfile",reinterpret_cast<RED4ext::NativeFunction<void*>>(&SaveProfile),"Bool",one,1);
    add("M1Arc_LoadProfile",reinterpret_cast<RED4ext::NativeFunction<void*>>(&LoadProfile),"Bool",one,1);
    add("M1Arc_DeleteProfile",reinterpret_cast<RED4ext::NativeFunction<void*>>(&DeleteProfile),"Bool",one,1);
    // Optional, strictly version-gated game controller selection bridge.
    m1arc::breach::RegisterNative();
}

std::string ModuleFileVersion(HMODULE module)
{
    wchar_t path[MAX_PATH+1]{};
    const auto length=GetModuleFileNameW(module,path,MAX_PATH);
    if (!length || length>=MAX_PATH) return "unknown";
    DWORD unused=0;
    const DWORD size=GetFileVersionInfoSizeW(path,&unused);
    if (!size || size>1024*1024) return "unknown";
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(path,0,size,data.data())) return "unknown";
    VS_FIXEDFILEINFO* info=nullptr;
    UINT bytes=0;
    if (!VerQueryValueW(data.data(),L"\\",reinterpret_cast<void**>(&info),&bytes) ||
        !info || bytes<sizeof(VS_FIXEDFILEINFO)) return "unknown";
    return std::to_string(HIWORD(info->dwFileVersionMS))+"."+
        std::to_string(LOWORD(info->dwFileVersionMS))+"."+
        std::to_string(HIWORD(info->dwFileVersionLS))+"."+
        std::to_string(LOWORD(info->dwFileVersionLS));
}
std::filesystem::path ModuleDirectory()
{
    HMODULE dll=nullptr;
    const auto address=reinterpret_cast<LPCWSTR>(&ModuleDirectory);
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,address,&dll))
        return {};
    wchar_t buffer[MAX_PATH+1]{};
    const auto size=GetModuleFileNameW(dll,buffer,MAX_PATH);
    return size && size<MAX_PATH ?
        std::filesystem::path(buffer).parent_path() : std::filesystem::path{};
}
}

m1arc::ModLoadReport m1arc::RefreshInstalledManifests()
{
    auto report=RefreshManifests(ModuleDirectory(),Settings());
    Translations().InvalidateModCache();
    return report;
}

RED4EXT_C_EXPORT bool RED4EXT_CALL Main(
    RED4ext::v1::PluginHandle handle,RED4ext::v1::EMainReason reason,
    const RED4ext::v1::Sdk* sdk)
{
    if (reason==RED4ext::v1::EMainReason::Unload) {
        m1arc::RenderBridge::Get().Uninstall();
        return true;
    }
    if (reason!=RED4ext::v1::EMainReason::Load) return true;

    const auto folder=ModuleDirectory();
    if (folder.empty()) return false;
    const bool controllerExperiment=m1arc::ControllerExperimentInstalled(folder);
    m1arc::InputRouter::Get().ConfigureControllerExperiment(controllerExperiment);
    const auto logRoot=folder.parent_path().parent_path()/L"logs"/L"m1arc-logs";
    const bool diskReady=m1arc::LocalLogs().Configure(logRoot);
    const auto info=[&](const std::string& line) {
        m1arc::LocalLogs().Framework("INFO",line);
        if (sdk && sdk->logger && sdk->logger->Info) sdk->logger->Info(handle,line.c_str());
    };
    const auto warn=[&](const std::string& line) {
        m1arc::LocalLogs().Framework("WARNING",line);
        if (sdk && sdk->logger && sdk->logger->Warn) sdk->logger->Warn(handle,line.c_str());
    };
    if (!diskReady) warn("[Logs] Dedicated log folder unavailable; RED4ext logging remains active");
    m1arc::Store().Configure(folder / L"settings.json");
    if (!m1arc::Store().Ready()) {
        const auto message = "ARC_SETTINGS_UNAVAILABLE: " + m1arc::Store().LastError();
        m1arc::Settings().AddStartupDiagnostic(message);
        warn("[Settings] "+message);
    }
    if (!m1arc::upgrade::Prepare(m1arc::Store()))
        m1arc::Settings().AddStartupDiagnostic("ARC_UPGRADE_PREPARE_FAILED: "+m1arc::Store().LastError());
    m1arc::Translations().Configure(folder, m1arc::Store());
    m1arc::breach::Initialize();
    // Manifest discovery is native and data-only; REDscript supplies the
    // actual gameplay logic. No CET, Lua, or automatic code execution.
    const auto manifestReport=m1arc::LoadManifests(folder,m1arc::Settings());
    const auto loader=GetModuleHandleW(L"RED4ext.dll");
    const auto gameVersion=ModuleFileVersion(nullptr);
    const auto loaderVersion=loader ? ModuleFileVersion(loader) : "unknown";
    m1arc::Settings().SetDiagnosticEnvironment(gameVersion,loaderVersion);
    try {
        const auto diagnostic=[&](const std::string& line) {
            info(line);
            m1arc::Settings().AddStartupDiagnostic(line);
        };
        diagnostic("[Startup] M1 Arc " M1ARC_BUILD_VERSION " | Game executable: "+gameVersion+
                   " | RED4ext DLL: "+loaderVersion);
        for (const auto& line:m1arc::diagnostics::SystemSummary()) diagnostic(line);
        diagnostic(std::string("[Settings] Store: ")+(m1arc::Store().Ready() ? "ready" : "unavailable")+
                   " | Experimental gamepad: "+(controllerExperiment ? "enabled (marker present)" : "disabled (marker absent)"));
        diagnostic("[Mods] Manifest discovery: "+std::to_string(manifestReport.registered)+" registered; "+
                   std::to_string(manifestReport.rejected)+" rejected");
    } catch (...) { /* Diagnostics are optional. */ }
    for (const auto& reason:manifestReport.errors)
        m1arc::Settings().AddStartupDiagnostic("ARC_MANIFEST_REJECTED: "+reason);
    for (const auto& error:manifestReport.errors)
        warn("[Mods] ARC_MANIFEST_REJECTED: "+error);
#ifdef M1ARC_ENABLE_DEV_PREVIEW
    // Explicit development builds only. Normal DLLs ignore old markers.
    (void)m1arc::dev::RegisterIfEnabled(folder,m1arc::Settings());
#endif
    auto* rtti=RED4ext::CRTTISystem::Get();
    if (!rtti) return false;
    rtti->AddRegisterCallback(RegisterTypes);
    rtti->AddPostRegisterCallback(PostRegisterTypes);

    // Preserve the proven first-run lifecycle: no input takeover before base initialization.
    // Use RED4ext's public game-state lifecycle callback, independently.
    if (!sdk || !sdk->gameStates || !sdk->gameStates->Add ||
        !sdk->gameStates->Add(handle, RED4ext::EGameStateType::BaseInitialization,
                             &baseGameCallbacks)) {
        m1arc::Settings().AddStartupDiagnostic("ARC_BASE_CALLBACK_UNAVAILABLE: first-run setup deferred");
        warn("[Lifecycle] ARC_BASE_CALLBACK_UNAVAILABLE: first-run setup deferred");
    }

    if (!m1arc::RenderBridge::Get().Install(handle,sdk)) {
        // A missing or version-incompatible graphics symbol must never
        // prevent Cyberpunk from starting or block its input.
        warn("[Graphics] Renderer unavailable for this game build; overlay disabled");
    }
    return true;
}

RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info)
{
    info->name=L"m1arc";
    info->author=L"MISO";
    info->version=RED4EXT_V1_SEMVER(M1ARC_VERSION_MAJOR, M1ARC_VERSION_MINOR, M1ARC_VERSION_PATCH);
    // Explicit runtime from the 2.51 SDK candidate; no runtime independence.
    info->runtime=RED4EXT_V1_RUNTIME_VERSION_2_51;
    info->sdk=RED4EXT_V1_SDK_VERSION_CURRENT;
}
RED4EXT_C_EXPORT std::uint32_t RED4EXT_CALL Supports()
{
    return RED4EXT_API_VERSION_1;
}
