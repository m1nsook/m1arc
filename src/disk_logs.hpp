#pragma once

#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace m1arc {

// Separate, best-effort local files. Never alter RED4ext's own logging policy.
class DiskLogs {
public:
    static constexpr std::size_t kFrameworkLimit=2u*1024u*1024u;
    static constexpr std::size_t kModLimit=512u*1024u;
    static constexpr std::size_t kAllModsLimit=6u*1024u*1024u;

    bool Configure(const std::filesystem::path& root) noexcept try {
        std::lock_guard lock(mutex_);
        if (!session_.empty()) return true;
        std::filesystem::create_directories(root);
        const auto stamp=Timestamp("%Y-%m-%d_%H-%M-%S");
        for (unsigned suffix=0;suffix<1000;++suffix) {
            const auto candidate=root/("session-"+stamp+(suffix ? "-"+std::to_string(suffix) : ""));
            if (!std::filesystem::create_directory(candidate)) continue;
            std::filesystem::create_directory(candidate/"mods");
            session_=candidate;
            return true;
        }
        return false;
    } catch (...) { return false; }

    void Framework(std::string_view level,std::string_view message) noexcept {
        Write("framework.log",level,message,false);
    }

    void Mod(std::string_view id,std::string_view level,std::string_view message) noexcept try {
        const auto filename=ModFilename(id);
        if (!filename.empty()) Write("mods/"+filename,level,message,true);
    } catch (...) {}

    // Encode uppercase to avoid Windows case-insensitive collisions. The
    // fixed prefix also avoids reserved device filenames such as CON.log.
    static std::string ModFilename(std::string_view id) {
        if (id.empty() || id.size()>96) return {};
        std::string name="mod-";
        constexpr char hex[]="0123456789ABCDEF";
        for (const unsigned char ch:id) {
            if ((ch>='a' && ch<='z') || (ch>='0' && ch<='9') || ch=='_' || ch=='-' || ch=='.')
                name+=static_cast<char>(ch);
            else if (ch>='A' && ch<='Z') {
                name+='%'; name+=hex[ch>>4]; name+=hex[ch&15];
            } else return {};
        }
        return name+".log";
    }

private:
    static std::string Timestamp(const char* format) {
        const auto now=std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        if (localtime_s(&local,&now)!=0) return "unknown-time";
#else
        if (!localtime_r(&now,&local)) return "unknown-time";
#endif
        char buffer[32]{};
        if (!std::strftime(buffer,sizeof(buffer),format,&local)) return "unknown-time";
        return buffer;
    }

    void Write(const std::string& file,std::string_view level,std::string_view message,bool mod) noexcept try {
        std::lock_guard lock(mutex_);
        if (session_.empty() || message.empty() || (mod && modBytes_>=kAllModsLimit)) return;
        auto& bytes=sizes_[file];
        const auto cap=mod ? kModLimit : kFrameworkLimit;
        if (bytes>=cap) return;
        std::string line="["+Timestamp("%H:%M:%S")+"] ["+std::string(level)+"] ";
        for (const unsigned char ch:message.substr(0,2048))
            line+=ch<0x20 ? ' ' : static_cast<char>(ch);
        line+='\n';
        if (line.size()>cap-bytes || (mod && line.size()>kAllModsLimit-modBytes_)) {
            bytes=cap; // stop this file rather than allowing repeated over-limit writes
            return;
        }
        std::ofstream out(session_/file,std::ios::binary|std::ios::app);
        if (!out) { bytes=cap; return; }
        out.write(line.data(),static_cast<std::streamsize>(line.size()));
        out.flush();
        if (!out) { bytes=cap; return; }
        bytes+=line.size();
        if (mod) modBytes_+=line.size();
    } catch (...) {}

    std::mutex mutex_;
    std::filesystem::path session_;
    std::unordered_map<std::string,std::size_t> sizes_;
    std::size_t modBytes_=0;
};

inline DiskLogs& LocalLogs() {
    static DiskLogs logs;
    return logs;
}

} // namespace m1arc
