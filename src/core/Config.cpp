#include "Config.h"

#include <objbase.h>
#include <shlobj.h>

#include "Utf.h"

namespace nw {

namespace {

bool ReadWholeFile(const std::wstring& path, std::string& out) {
    HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > (16 << 20)) {
        ::CloseHandle(file);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = out.empty() ||
                    ::ReadFile(file, out.data(), static_cast<DWORD>(out.size()), &read, nullptr);
    ::CloseHandle(file);
    if (!ok) return false;
    out.resize(read);
    return true;
}

bool WriteWholeFile(const std::wstring& path, std::string_view data) {
    const std::wstring tmp = path + L".tmp";
    HANDLE file = ::CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = data.empty() ||
                    ::WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    ::CloseHandle(file);
    if (!ok || written != data.size()) {
        ::DeleteFileW(tmp.c_str());
        return false;
    }
    if (!::MoveFileExW(tmp.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ::DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

std::wstring ReadString(const json::Value& obj, const char* key, const wchar_t* def = L"") {
    const json::Value* v = obj.find(key);
    if (!v || !v->isString()) return def;
    return utf::FromUtf8(v->asString());
}

int ReadInt(const json::Value& obj, const char* key, int def) {
    const json::Value* v = obj.find(key);
    if (!v || !v->isNumber()) return def;
    return static_cast<int>(v->asInt(def));
}

bool ReadBool(const json::Value& obj, const char* key, bool def) {
    const json::Value* v = obj.find(key);
    if (!v || !v->isBool()) return def;
    return v->asBool(def);
}

}  // namespace

std::wstring ConfigDirectory() {
    static const std::wstring cached = [] {
        PWSTR base = nullptr;
        std::wstring dir;
        if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &base)) &&
            base) {
            dir = base;
            if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
            dir += L"NordicWidgets";
            ::CoTaskMemFree(base);
        }
        return dir;
    }();
    return cached;
}

std::wstring ConfigFilePath() {
    const std::wstring dir = ConfigDirectory();
    return dir.empty() ? std::wstring() : dir + L"\\widgets.json";
}

std::wstring LogFilePath() {
    const std::wstring dir = ConfigDirectory();
    return dir.empty() ? std::wstring() : dir + L"\\nordicwidgets.log";
}

void EnsureConfigDirectory() {
    const std::wstring dir = ConfigDirectory();
    if (dir.empty()) return;
    ::SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
}

std::wstring NewGuidString() {
    GUID guid{};
    if (FAILED(::CoCreateGuid(&guid))) {
        // Extremely unlikely; fall back to time + tick based pseudo-id.
        LARGE_INTEGER li{};
        ::QueryPerformanceCounter(&li);
        wchar_t buf[64];
        std::swprintf(buf, 64, L"{%08X-%08X-%08X-%08X-%08X%08X}", static_cast<unsigned>(::GetTickCount()),
                      static_cast<unsigned>(li.LowPart), static_cast<unsigned>(li.HighPart),
                      static_cast<unsigned>(::GetCurrentProcessId()),
                      static_cast<unsigned>(::GetCurrentThreadId()),
                      static_cast<unsigned>(::GetTickCount64() & 0xFFFFFFFFu));
        return buf;
    }
    wchar_t buf[64]{};
    ::StringFromGUID2(guid, buf, 64);
    return buf;
}

bool LoadConfig(AppConfig& out) {
    out = AppConfig{};
    const std::wstring path = ConfigFilePath();
    if (path.empty()) return false;

    std::string text;
    if (!ReadWholeFile(path, text)) return false;

    json::Value root;
    std::string err;
    if (!json::Parse(text, root, &err) || !root.isObject()) {
        // Keep a copy of the damaged file for inspection instead of silently overwriting it.
        ::CopyFileW(path.c_str(), (path + L".invalid").c_str(), FALSE);
        return false;
    }

    if (const json::Value* settings = root.find("settings"); settings && settings->isObject()) {
        out.settings.avoidDesktopIcons = ReadBool(*settings, "avoidDesktopIcons", true);
        if (const json::Value* areas = settings->find("reservedAreas");
            areas && areas->isArray()) {
            for (const json::Value& a : areas->items()) {
                if (!a.isObject()) continue;
                ReservedArea area;
                area.monitor = ReadString(a, "monitor");
                area.col = ReadInt(a, "col", 0);
                area.row = ReadInt(a, "row", 0);
                area.cols = std::max(0, ReadInt(a, "cols", 0));
                area.rows = std::max(0, ReadInt(a, "rows", 0));
                if (area.cols > 0 && area.rows > 0) out.settings.reservedAreas.push_back(area);
            }
        }
    }

    const json::Value* widgets = root.find("widgets");
    if (widgets && widgets->isArray()) {
        for (const json::Value& item : widgets->items()) {
            if (!item.isObject()) continue;
            WidgetConfig w;
            w.id = ReadString(item, "id");
            w.type = ReadString(item, "type");
            w.monitor = ReadString(item, "monitor");
            if (w.id.empty()) w.id = NewGuidString();
            if (w.type.empty()) continue;

            if (const json::Value* pos = item.find("position"); pos && pos->isObject()) {
                w.col = ReadInt(*pos, "col", 0);
                w.row = ReadInt(*pos, "row", 0);
                w.offsetX = ReadInt(*pos, "offsetX", 0);
                w.offsetY = ReadInt(*pos, "offsetY", 0);
            }
            if (const json::Value* size = item.find("size"); size && size->isObject()) {
                w.cols = std::max(1, ReadInt(*size, "cols", 2));
                w.rows = std::max(1, ReadInt(*size, "rows", 2));
                w.pixelWidth = ReadInt(*size, "pixelWidth", 0);
                w.pixelHeight = ReadInt(*size, "pixelHeight", 0);
            }
            w.dpi = static_cast<UINT>(std::max(48, ReadInt(item, "dpi", 96)));
            w.locked = ReadBool(item, "locked", false);
            w.enabled = ReadBool(item, "enabled", true);
            if (const json::Value* state = item.find("state"); state && state->isObject()) {
                w.state = *state;
            }
            out.widgets.push_back(std::move(w));
        }
    }
    out.loadedFromDisk = true;
    return true;
}

bool SaveConfig(const AppConfig& cfg) {
    EnsureConfigDirectory();
    const std::wstring path = ConfigFilePath();
    if (path.empty()) return false;

    json::Value root = json::Value::MakeObject();
    root.set("schema", json::Value::MakeInt(1));

    json::Value settings = json::Value::MakeObject();
    settings.set("avoidDesktopIcons", json::Value::MakeBool(cfg.settings.avoidDesktopIcons));
    json::Value areas = json::Value::MakeArray();
    for (const ReservedArea& a : cfg.settings.reservedAreas) {
        json::Value item = json::Value::MakeObject();
        item.set("monitor", json::Value::MakeString(utf::ToUtf8(a.monitor)));
        item.set("col", json::Value::MakeInt(a.col));
        item.set("row", json::Value::MakeInt(a.row));
        item.set("cols", json::Value::MakeInt(a.cols));
        item.set("rows", json::Value::MakeInt(a.rows));
        areas.push(std::move(item));
    }
    settings.set("reservedAreas", std::move(areas));
    root.set("settings", std::move(settings));

    json::Value widgets = json::Value::MakeArray();
    for (const WidgetConfig& w : cfg.widgets) {
        json::Value item = json::Value::MakeObject();
        item.set("id", json::Value::MakeString(utf::ToUtf8(w.id)));
        item.set("type", json::Value::MakeString(utf::ToUtf8(w.type)));
        item.set("monitor", json::Value::MakeString(utf::ToUtf8(w.monitor)));

        json::Value pos = json::Value::MakeObject();
        pos.set("col", json::Value::MakeInt(w.col));
        pos.set("row", json::Value::MakeInt(w.row));
        if (w.offsetX != 0) pos.set("offsetX", json::Value::MakeInt(w.offsetX));
        if (w.offsetY != 0) pos.set("offsetY", json::Value::MakeInt(w.offsetY));
        item.set("position", std::move(pos));

        json::Value size = json::Value::MakeObject();
        size.set("cols", json::Value::MakeInt(w.cols));
        size.set("rows", json::Value::MakeInt(w.rows));
        size.set("pixelWidth", json::Value::MakeInt(w.pixelWidth));
        size.set("pixelHeight", json::Value::MakeInt(w.pixelHeight));
        item.set("size", std::move(size));

        item.set("dpi", json::Value::MakeInt(w.dpi));
        item.set("locked", json::Value::MakeBool(w.locked));
        item.set("enabled", json::Value::MakeBool(w.enabled));
        item.set("state", w.state.isObject() ? w.state : json::Value::MakeObject());

        widgets.push(std::move(item));
    }
    root.set("widgets", std::move(widgets));

    const std::string text = json::Dump(root, 2) + "\n";
    return WriteWholeFile(path, text);
}

}  // namespace nw
