#include "disk_logs.hpp"
#include "diagnostic_labels.hpp"
#include "check.hpp"
#include <iterator>

int main() {
    using namespace m1arc;
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/"m1arc_disk_logs_tests";
    std::error_code ec;
    fs::remove_all(root,ec);
    DiskLogs first, second;
    first.Framework("INFO","not configured");
    REQUIRE(first.Configure(root));
    first.Framework("INFO","startup\nmessage");
    first.Mod("m1nsook.example","INFO","test");
    first.Mod("../bad","INFO","ignored");
    REQUIRE(DiskLogs::ModFilename("CON")=="mod-%43%4F%4E.log");
    REQUIRE(DiskLogs::ModFilename("test")!=DiskLogs::ModFilename("Test"));
    REQUIRE(DiskLogs::ModFilename("../bad").empty());
    const auto session=fs::directory_iterator(root)->path();
    const auto read=[](const fs::path& path) {
        std::ifstream in(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    REQUIRE(read(session/"framework.log").find("[INFO] startup message")!=std::string::npos);
    REQUIRE(read(session/"mods"/"mod-m1nsook.example.log").find("[INFO] test")!=std::string::npos);
    REQUIRE(second.Configure(root));
    REQUIRE(std::distance(fs::directory_iterator(root),fs::directory_iterator{})==2);
    for (int i=0;i<600;++i) first.Mod("limit","DEBUG",std::string(2048,'x'));
    REQUIRE(fs::file_size(session/"mods"/"mod-limit.log")<=DiskLogs::kModLimit);
    REQUIRE(std::string(diagnostics::DisplayMode(true,true,false,false,false))=="exclusive fullscreen");
    REQUIRE(std::string(diagnostics::DisplayMode(true,false,true,true,false))=="borderless (estimated)");
    REQUIRE(std::string(diagnostics::DisplayMode(true,false,true,true,true))=="windowed");
    REQUIRE(std::string(diagnostics::DisplayMode(false,false,true,true,false))=="unknown");
    REQUIRE(std::string(diagnostics::IdentityMatch(true,true,false))=="no");
    REQUIRE(std::string(diagnostics::IdentityMatch(true,false,true))=="unknown");
    fs::remove_all(root,ec);
    return 0;
}
