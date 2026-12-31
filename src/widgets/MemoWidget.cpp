#include "widgets/MemoWidget.h"

#include "core/FontManager.h"
#include "core/GdiUtil.h"
#include "core/InlineEditor.h"
#include "core/Theme.h"
#include "core/Utf.h"

namespace nw {

namespace {

bool PointIn(const RECT& rc, POINT pt) {
    return pt.x >= rc.left && pt.x < rc.right && pt.y >= rc.top && pt.y < rc.bottom;
}

}  // namespace

std::wstring MemoWidget::NormalizeNewlines(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size() + 8);
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'\r') continue;
        if (in[i] == L'\n') {
            out += L"\r\n";
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

bool MemoWidget::HasUserData() const {
    for (wchar_t c : text_) {
        if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

json::Value MemoWidget::SaveState() const {
    json::Value state = json::Value::MakeObject();
    state.set("text", json::Value::MakeString(utf::ToUtf8(text_)));
    return state;
}

void MemoWidget::LoadState(const json::Value& state) {
    text_.clear();
    if (const json::Value* v = state.find("text"); v && v->isString()) {
        text_ = NormalizeNewlines(utf::FromUtf8(v->asString()));
    }
}

// ---------------------------------------------------------------------------
// Layout & rendering
// ---------------------------------------------------------------------------

void MemoWidget::OnLayout() {
    auto release = [](HFONT& f) {
        if (f) {
            ::DeleteObject(f);
            f = nullptr;
        }
    };
    release(labelFont_);
    release(bodyFont_);

    const wchar_t* family = FontManager::UiFamily();
    labelFont_ = gdi::CreateUiFont(std::max(8, Dip(9)), theme::kWeightMedium, family);
    bodyFont_ = gdi::CreateUiFont(Dip(12), theme::kWeightRegular, family);

    const int padX = Dip(14);
    const int padTop = Dip(12);
    const int padBottom = Dip(12);
    const int headerH = Dip(18);

    headerRect_ = RECT{padX, padTop, w_ - padX, padTop + headerH};
    bodyRect_ = RECT{padX, padTop + headerH + Dip(2), w_ - padX, h_ - padBottom};
}

void MemoWidget::DrawBackground(HDC dc) {
    theme::PaintCardBackground(dc, w_, h_, theme::kWarmWhite, dpi_);
}

RECT MemoWidget::DynamicRect() const {
    const LONG inset = 2;
    return RECT{inset, inset, w_ - inset, h_ - inset};
}

void MemoWidget::DrawDynamic(HDC dc) {
    // Small muted caption; also the visual cue for the drag strip.
    if (labelFont_) {
        gdi::DrawTextLine(dc, L"MEMO", headerRect_, labelFont_, theme::kWarmGrey,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    if (!bodyFont_) return;
    if (text_.empty()) {
        gdi::DrawTextLine(dc, L"Click to write...", bodyRect_, bodyFont_, theme::kWarmGrey,
                          DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    // Plain text, wrapped, clipped to the body rectangle (no scrollbar / rich text).
    gdi::DrawTextLine(dc, text_, bodyRect_, bodyFont_, theme::kCharcoal,
                      DT_LEFT | DT_TOP | DT_WORDBREAK | DT_EDITCONTROL);
}

void MemoWidget::OnShutdown() {
    if (hwnd_) ::KillTimer(hwnd_, kDebounceTimerId);
    savePending_ = false;
    if (labelFont_) {
        ::DeleteObject(labelFont_);
        labelFont_ = nullptr;
    }
    if (bodyFont_) {
        ::DeleteObject(bodyFont_);
        bodyFont_ = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Interaction & debounced persistence
// ---------------------------------------------------------------------------

bool MemoWidget::OnPointerDown(POINT pt, bool /*rightButton*/) {
    if (!hwnd_) return false;
    if (PointIn(bodyRect_, pt)) {
        BeginEdit();
        return true;  // memo editing never starts a drag
    }
    return false;  // header strip / padding: drag handle
}

void MemoWidget::BeginEdit() {
    RECT rc = bodyRect_;
    rc.left -= Dip(6);
    rc.top -= Dip(4);
    rc.right += Dip(6);
    rc.bottom += Dip(4);
    ::MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&rc), 2);  // client -> screen

    InlineEditor::Open(hostWindow_, hwnd_, rc, text_, true,
                       [this](const std::wstring& text) { ApplyText(text, true); },
                       []() {},  // multi-line Escape commits via onCommit
                       [this](const std::wstring& text) { ApplyText(text, false); });
}

void MemoWidget::ApplyText(const std::wstring& text, bool final) {
    const std::wstring normalized = NormalizeNewlines(text);
    const bool changed = (normalized != text_);
    text_ = normalized;
    if (changed) Refresh();

    if (final) {
        if (savePending_ || changed) {
            if (hwnd_) ::KillTimer(hwnd_, kDebounceTimerId);
            savePending_ = false;
            RequestSave();
        }
        return;
    }

    // Debounce: restart the timer on every keystroke so a burst of typing produces a
    // single disk write after a short quiet period.
    if (hwnd_) {
        savePending_ = true;
        ::SetTimer(hwnd_, kDebounceTimerId, kSaveDebounceMs, nullptr);
    }
}

void MemoWidget::OnTimer(UINT_PTR timerId) {
    if (timerId == kDebounceTimerId) {
        if (hwnd_) ::KillTimer(hwnd_, kDebounceTimerId);
        if (savePending_) {
            savePending_ = false;
            RequestSave();
        }
    }
}

}  // namespace nw
