#include "fonts.hpp"
#include <Windows.h>
#include <filesystem>
#include <string>
#include <system_error>

namespace m1arc::fonts {
namespace {
std::filesystem::path Directory() {
    HMODULE module = nullptr;
    const auto location = reinterpret_cast<LPCWSTR>(&Directory);
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,location,&module))
        return {};
    wchar_t path[MAX_PATH+1]{};
    const DWORD len=GetModuleFileNameW(module,path,MAX_PATH);
    if (!len || len>=MAX_PATH) return {};
    return std::filesystem::path(path).parent_path() / L"fonts";
}
std::string Utf8(const std::filesystem::path& path) {
    const auto wide=path.wstring();
    const int n=WideCharToMultiByte(CP_UTF8,0,wide.c_str(),-1,nullptr,0,nullptr,nullptr);
    if (n<=0) return {};
    std::string output(static_cast<std::size_t>(n),'\0');
    if (!WideCharToMultiByte(CP_UTF8,0,wide.c_str(),-1,output.data(),n,
                            nullptr,nullptr)) return {};
    return output;
}
void MergeHangul(ImFontAtlas* atlas, const std::filesystem::path& dir,
                 ImFont* destination, float size) {
    if (!destination) return;
    static const ImWchar hangulRanges[] = {
        0x1100,0x11FF, 0x3130,0x318F, 0xA960,0xA97F,
        0xAC00,0xD7A3, 0xD7B0,0xD7FF, 0
    };
    const auto path = dir / L"NotoSansKR-Hangul.ttf";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path,ec)) return;
    const auto filename = Utf8(path);
    if (filename.empty()) return;
    ImFontConfig config{};
    config.MergeMode = true;
    config.DstFont = destination;
    config.OversampleH = 2;
    config.OversampleV = 2;
    atlas->AddFontFromFileTTF(filename.c_str(),size,&config,hangulRanges);
}
// Local Windows fallback for Greek (e.g. NetWatch Σ); never packaged.
void MergeGreek(ImFontAtlas* atlas,ImFont* dest,float size) {
    if (!dest) return;
    wchar_t win[MAX_PATH+1]{};
    const auto len=GetWindowsDirectoryW(win,MAX_PATH);
    if (!len || len>=MAX_PATH) return;
    const auto path=std::filesystem::path(win)/L"Fonts"/L"segoeui.ttf";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path,ec)) return;
    const auto filename=Utf8(path);
    if (filename.empty()) return;
    static const ImWchar greek[]={0x0370,0x03FF,0};
    ImFontConfig config{};
    config.MergeMode=true;
    config.DstFont=dest;
    atlas->AddFontFromFileTTF(filename.c_str(),size,&config,greek);
}
ImFont* Add(ImFontAtlas* atlas,const std::filesystem::path& dir,
            const wchar_t* file,float size,const ImWchar* ranges) {
    const auto path=dir / file;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path,ec)) return nullptr;
    const auto filename=Utf8(path);
    if (filename.empty()) return nullptr;
    ImFontConfig config{};
    // Readable at 1080p and at reduced desktop scaling: prioritize crisp stems.
    config.OversampleH=3;
    config.OversampleV=2;
    return atlas->AddFontFromFileTTF(filename.c_str(),size,&config,ranges);
}
} // namespace

void Clear() noexcept {
    body=label=caption=titleMedium=titleBold=titleHeavy=mono=nullptr;
    iconsAvailable=false;
}
void Load() noexcept {
    Clear();
    auto& io=ImGui::GetIO();
    try {
        auto* atlas=io.Fonts;
        const auto folder=Directory();
        static const ImWchar textRanges[] = {
            0x0020,0x024F,0x0370,0x03FF,0x2000,0x206F,0x20AC,0x20AC,0
        };
        // Use a real static, pinned SemiBold (wght=600) rather than an
        // uninstanced variable font. Small/thin letters lose strokes in DX12.
        // The build validates actual usWeightClass and absence of fvar.
        // Order matters: Phosphor merges into the first loaded Karla font.
        body=Add(atlas,folder,L"Karla-Medium.ttf",17.f,textRanges);
        if (!body) body=Add(atlas,folder,L"Karla-SemiBold.ttf",17.f,textRanges);
        if (!body) {
            ImFontConfig fallback{};
            fallback.SizePixels=17.f;
            body=atlas->AddFontDefault(&fallback);
        }
        io.FontDefault=body;

        // Include all UI glyphs, including toast states; the existing font
        // file is already bundled and no additional font asset is required.
        static const ImWchar iconRanges[] = {
            0xE038,0xE038, 0xE184,0xE184, 0xE198,0xE198, 0xE1DA,0xE1DA,
            0xE2CE,0xE2CE, 0xE2D8,0xE2D8, 0xE2E2,0xE2E2, 0xE434,0xE434,
            0xE26E,0xE26E, 0xE316,0xE316, 0xE432,0xE432,
            0xE47E,0xE47E, 0xE4D6,0xE4D6, 0xE4E0,0xE4E0,
            0xE4F6,0xE4F6, 0xE4F8,0xE4F8, 0xE5BA,0xE5BA,
            0xE0E6,0xE0E6, 0xE1BC,0xE1BC, 0xE330,0xE330, 0xE472,0xE472,
            0xE30C,0xE30C, 0xE1CA,0xE1CA, 0xE39E,0xE39E, 0xE3D0,0xE3D0, 0xE4A6,0xE4A6, 0xE478,0xE478, 0xE4C2,0xE4C2, 0xE5DE,0xE5DE, 0xE61A,0xE61A, 0xE5D4,0xE5D4, 0xE670,0xE670, 0xECA0,0xECA0, 0
        };
        const auto iconFile=folder / L"Phosphor-Regular.ttf";
        std::error_code ec;
        if (std::filesystem::is_regular_file(iconFile,ec)) {
            const auto filename=Utf8(iconFile);
            ImFontConfig merged{};
            merged.MergeMode=true;
            merged.GlyphMinAdvanceX=16.f;
            merged.GlyphOffset=ImVec2(0.f,2.25f);
            merged.OversampleH=3;
            merged.OversampleV=2;
            iconsAvailable=!filename.empty() &&
                atlas->AddFontFromFileTTF(filename.c_str(),18.f,&merged,iconRanges)!=nullptr;
        }

        // Secondary sidebar text is a real 14px font, not scaled-down 18px
        // rendering. It comes after icon merging so icons stay on body.
        caption=Add(atlas,folder,L"Karla-Medium.ttf",14.f,textRanges);
        if (!caption) caption=Add(atlas,folder,L"Karla-SemiBold.ttf",14.f,textRanges);
        if (!caption) caption=body;
        label=Add(atlas,folder,L"Karla-Bold.ttf",19.f,textRanges);
        if (!label) label=body;

        mono=Add(atlas,folder,L"JetBrainsMono-Regular.ttf",15.f,textRanges);
        if (mono) MergeHangul(atlas,folder,mono,15.f);
        if (mono) MergeGreek(atlas,mono,15.f);

        // Preserve the owner's purchased Blender Pro fonts as FIRST choice.
        // Their provided ZIP does not include a redistributable license grant;
        // loading locally honors those assets without silently publishing them.
        // Chakra Petch (OFL) is the bundled, bold and legible fallback.
        titleMedium=Add(atlas,folder,L"BlenderPro-Medium.ttf",19.f,textRanges);
        titleBold=Add(atlas,folder,L"BlenderPro-Bold.ttf",20.f,textRanges);
        titleHeavy=Add(atlas,folder,L"BlenderPro-Heavy.ttf",22.f,textRanges);
        if (!titleMedium) titleMedium=Add(atlas,folder,L"ChakraPetch-SemiBold.ttf",19.f,textRanges);
        if (!titleBold) titleBold=Add(atlas,folder,L"ChakraPetch-SemiBold.ttf",20.f,textRanges);
        if (!titleHeavy) titleHeavy=Add(atlas,folder,L"ChakraPetch-Bold.ttf",22.f,textRanges);
        // Filesystem damage must not hide headings completely.
        if (!titleMedium) titleMedium=Add(atlas,folder,L"Karla-SemiBold.ttf",19.f,textRanges);
        if (!titleBold) titleBold=Add(atlas,folder,L"Karla-Bold.ttf",20.f,textRanges);
        if (!titleHeavy) titleHeavy=Add(atlas,folder,L"Karla-Bold.ttf",22.f,textRanges);
        // Korean is merged into the existing fonts, preserving the chosen
        // UI typography for Latin text and all previously working icons.
        MergeHangul(atlas,folder,body,17.f);
        if (label != body && label != caption) MergeHangul(atlas,folder,label,19.f);
        if (caption != body) MergeHangul(atlas,folder,caption,14.f);
        if (titleMedium && titleMedium != body && titleMedium != caption && titleMedium != label)
            MergeHangul(atlas,folder,titleMedium,19.f);
        if (titleBold && titleBold != body && titleBold != caption && titleBold != label && titleBold != titleMedium)
            MergeHangul(atlas,folder,titleBold,20.f);
        if (titleHeavy && titleHeavy != body && titleHeavy != caption && titleHeavy != label && titleHeavy != titleMedium && titleHeavy != titleBold)
            MergeHangul(atlas,folder,titleHeavy,22.f);
        const struct { ImFont* font; float size; } greekFonts[]={
            {body,17.f},{caption,14.f},{label,19.f},{titleMedium,19.f},
            {titleBold,20.f},{titleHeavy,22.f}};
        for (int i=0;i<6;++i) {
            bool seen=false;
            for (int j=0;j<i;++j) if (greekFonts[j].font==greekFonts[i].font) seen=true;
            if (!seen) MergeGreek(atlas,greekFonts[i].font,greekFonts[i].size);
        }
    } catch (...) {
        // Damaged optional files must not stop the game.
        if (!body && io.Fonts->Fonts.Size==0)
            body=io.Fonts->AddFontDefault();
        if (body) io.FontDefault=body;
        iconsAvailable=false;
    }
}
} // namespace m1arc::fonts
