#include "FontManager.h"

namespace nw {

namespace {

int CALLBACK EnumFontMatchProc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    *reinterpret_cast<bool*>(lParam) = true;
    return 0;  // one match is enough
}

// Ordered candidate families. "Segoe UI Variable" is an umbrella name for the
// Windows 11 variable family; the concrete installed faces are Display/Text/Small,
// so all three are probed before falling back to Segoe UI.
constexpr const wchar_t* kFontCandidates[] = {
    L"Manrope",
    L"Segoe UI Variable Display",
    L"Segoe UI Variable Text",
    L"Segoe UI Variable Small",
    L"Segoe UI",
};

struct Detected {
    const wchar_t* family = L"Segoe UI";
    const wchar_t* source = L"Segoe UI (fallback)";
};

Detected Detect() {
    for (const wchar_t* name : kFontCandidates) {
        if (FontManager::IsFamilyInstalled(name)) {
            const bool manrope = (::lstrcmpiW(name, L"Manrope") == 0);
            const bool variable = (::wcsstr(name, L"Variable") != nullptr);
            if (manrope) return Detected{name, L"Manrope (installed)"};
            if (variable) return Detected{name, L"Segoe UI Variable (installed)"};
            return Detected{name, L"Segoe UI (fallback)"};
        }
    }
    return Detected{L"Segoe UI", L"Segoe UI (fallback)"};
}

struct Cache {
    bool valid = false;
    Detected value;
};

Cache& GetCache() {
    static Cache cache;
    return cache;
}

const Detected& Cached() {
    Cache& cache = GetCache();
    if (!cache.valid) {
        cache.value = Detect();
        cache.valid = true;
    }
    return cache.value;
}

}  // namespace

bool FontManager::IsFamilyInstalled(const wchar_t* family) {
    if (!family || !*family) return false;
    HDC dc = ::GetDC(nullptr);
    if (!dc) return false;

    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, LF_FACESIZE, family, _TRUNCATE);

    bool found = false;
    ::EnumFontFamiliesExW(dc, &lf, EnumFontMatchProc, reinterpret_cast<LPARAM>(&found), 0);
    ::ReleaseDC(nullptr, dc);
    return found;
}

const wchar_t* FontManager::UiFamily() {
    return Cached().family;
}

void FontManager::InvalidateCache() {
    GetCache().valid = false;
}

std::wstring FontManager::DescribeSelection() {
    return Cached().source;
}

}  // namespace nw
