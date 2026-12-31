#include "widgets/ClockWidget.h"

#include "core/FontManager.h"
#include "core/GdiUtil.h"
#include "core/Theme.h"

namespace nw {

json::Value ClockWidget::SaveState() const {
    json::Value state = json::Value::MakeObject();
    state.set("showSeconds", json::Value::MakeBool(showSeconds_));
    return state;
}

void ClockWidget::LoadState(const json::Value& state) {
    if (const json::Value* v = state.find("showSeconds"); v && v->isBool()) {
        showSeconds_ = v->asBool();
    }
}

void ClockWidget::OnLayout() {
    if (font_) {
        ::DeleteObject(font_);
        font_ = nullptr;
    }

    const wchar_t* reference = showSeconds_ ? L"00:00:00" : L"00:00";
    int fontPx = std::max(8, static_cast<int>(std::lround(h_ * 0.44)));

    HDC screen = ::GetDC(nullptr);
    HFONT font = gdi::CreateUiFont(fontPx, theme::kWeightLight, FontManager::UiFamily());
    SIZE sz = gdi::MeasureText(screen, reference, font);

    // Shrink the type so the longest possible time string always fits the card width.
    const int maxW = static_cast<int>(w_ * 0.80);
    if (sz.cx > maxW && sz.cx > 0) {
        ::DeleteObject(font);
        fontPx = std::max(8, static_cast<int>(std::lround(fontPx * static_cast<double>(maxW) / sz.cx)));
        font = gdi::CreateUiFont(fontPx, theme::kWeightLight, FontManager::UiFamily());
        sz = gdi::MeasureText(screen, reference, font);
    }
    if (screen) ::ReleaseDC(nullptr, screen);

    font_ = font;

    // Invalidation rectangle: centred box around the time text, with a small margin so
    // glyph overhang / ClearType fringes are always covered.
    const int cx = w_ / 2;
    const int cy = h_ / 2;
    const int halfW = sz.cx / 2 + Dip(8);
    const int halfH = sz.cy / 2 + Dip(4);
    textRect_.left = std::max<LONG>(0, cx - halfW);
    textRect_.top = std::max<LONG>(0, cy - halfH);
    textRect_.right = std::min<LONG>(w_, cx + halfW);
    textRect_.bottom = std::min<LONG>(h_, cy + halfH);
}

void ClockWidget::DrawBackground(HDC dc) {
    theme::PaintCardBackground(dc, w_, h_, theme::kWarmWhite, dpi_);
}

RECT ClockWidget::DynamicRect() const {
    return textRect_;
}

void ClockWidget::DrawDynamic(HDC dc) {
    if (!font_ || timeText_.empty()) return;
    gdi::DrawTextLine(dc, timeText_, textRect_, font_, theme::kCharcoal,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void ClockWidget::OnStart() {
    UpdateTime(true);
    ArmTimer(ComputeDelayMs());
}

void ClockWidget::OnShutdown() {
    if (font_) {
        ::DeleteObject(font_);
        font_ = nullptr;
    }
}

void ClockWidget::OnTimer(UINT_PTR /*timerId*/) {
    UpdateTime(false);
    ArmTimer(ComputeDelayMs());
}

void ClockWidget::OnSystemTimeChanged() {
    UpdateTime(true);
    ArmTimer(ComputeDelayMs());
}

void ClockWidget::UpdateTime(bool forceRefresh) {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);

    wchar_t buffer[16]{};
    if (showSeconds_) {
        std::swprintf(buffer, 16, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
    } else {
        std::swprintf(buffer, 16, L"%02u:%02u", st.wHour, st.wMinute);
    }

    std::wstring text(buffer);
    if (!forceRefresh && text == timeText_) return;
    timeText_ = std::move(text);
    Refresh();
}

UINT ClockWidget::ComputeDelayMs() const {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    if (showSeconds_) {
        return static_cast<UINT>(1000 - st.wMilliseconds) + 10u;
    }
    const UINT secondsLeft = 60u - std::min<WORD>(st.wSecond, 59u);
    return secondsLeft * 1000u - st.wMilliseconds + 15u;
}

}  // namespace nw
