#pragma once
#include <Windows.h>
#include <string>
#include <vector>

namespace m1arc::diagnostics {
inline std::string Utf8(const wchar_t* text) {
    if (!text || !*text) return "unknown";
    const int size=WideCharToMultiByte(CP_UTF8,0,text,-1,nullptr,0,nullptr,nullptr);
    if (size<=1) return "unknown";
    std::string result(static_cast<std::size_t>(size),'\0');
    if (!WideCharToMultiByte(CP_UTF8,0,text,-1,result.data(),size,nullptr,nullptr)) return "unknown";
    result.pop_back();
    for (char& ch:result) if (static_cast<unsigned char>(ch)<0x20) ch=' ';
    return result;
}
inline std::vector<std::string> SystemSummary() {
    OSVERSIONINFOW os{};
    os.dwOSVersionInfoSize=sizeof(os);
    using VersionFn=LONG (WINAPI*)(OSVERSIONINFOW*);
    const auto ntdll=GetModuleHandleW(L"ntdll.dll");
    const auto version=ntdll ? reinterpret_cast<VersionFn>(GetProcAddress(ntdll,"RtlGetVersion")) : nullptr;
    std::string windows="unknown";
    if (version && version(&os)==0)
        windows=std::to_string(os.dwMajorVersion)+"."+std::to_string(os.dwMinorVersion)+
            " build "+std::to_string(os.dwBuildNumber);
    wchar_t cpu[256]{};
    DWORD bytes=sizeof(cpu);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString",RRF_RT_REG_SZ,nullptr,cpu,&bytes)!=ERROR_SUCCESS)
        cpu[0]=L'\0';
    cpu[255]=L'\0';
    const DWORD threads=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    MEMORYSTATUSEX memory{};
    memory.dwLength=sizeof(memory);
    const bool memoryKnown=GlobalMemoryStatusEx(&memory)!=FALSE;
    return {
        "[System] Windows: "+windows+" | Process: x64",
        "[System] CPU: "+Utf8(cpu)+" | Logical processors: "+(threads ? std::to_string(threads) : "unknown"),
        "[System] Physical RAM: "+(memoryKnown ? std::to_string(memory.ullTotalPhys/(1024ull*1024ull))+" MiB" : "unknown")
    };
}
} // namespace m1arc::diagnostics
