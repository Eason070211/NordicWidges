#include "widgets/CalendarWidget.h"

#include "core/CalendarMath.h"
#include "core/FontManager.h"
#include "core/GdiUtil.h"
#include "core/Theme.h"

namespace nw {

namespace {

constexpr const wchar_t* kMonthNames[12] = {
    L"January", L"February", L"March",     L"April",   L"May",      L"June",
    L"July",    L"August",   L"September", L"October", L"November", L"December",
};

// UK convention: Monday -> Sunday (2-letter labels keep the 7 columns readable).
constexpr const wchar_t* kWeekdayNames[7] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};

constexpr int kMaxMonthOffset = 120;

}  // namespace

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

json::Value CalendarWidget::SaveState() const {
    // The calendar is stateless: it always reopens on the current month.
    return json::Value::MakeObject();
}

void CalendarWidget::LoadState(const json::Value& /*state*/) {}

void CalendarWidget::RecomputeDisplay() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    todayYear_ = st.wYear;
    todayMonth_ = st.wMonth;
    todayDay_ = st.wDay;

    const int total = todayYear_ * 12 + (todayMonth_ - 1) + monthOffset_;
    int year = total / 12;
    int month = total % 12;  // may be negative for dates before year 1 - not a practical case
    if (month < 0) month += 12;
    displayYear_ = year;
    displayMonth_ = month + 1;

    daysInDisplayMonth_ = calmath::DaysInMonth(displayYear_, displayMonth_);
    firstWeekday_ = calmath::FirstWeekdayMonday(displayYear_, displayMonth_);
    header_ = std::wstring(kMonthNames[displayMonth_ - 1]) + L" " + std::to_wstring(displayYear_);
}

// ---------------------------------------------------------------------------
// Layout & rendering
// ---------------------------------------------------------------------------

void CalendarWidget::OnLayout() {
    auto release = [](HFONT& f) {
        if (f) {
            ::DeleteObject(f);
            f = nullptr;
        }
    };
    release(headerFont_);
    release(weekdayFont_);
    release(dayFont_);

    const wchar_t* family = FontManager::UiFamily();
    const int padX = Dip(10);
    const int padTop = Dip(9);
    const int padBottom = Dip(8);
    const int headerH = std::max(Dip(16), static_cast<int>(std::lround(h_ * 0.12)));
    const int weekdayH = std::max(Dip(11), static_cast<int>(std::lround(h_ * 0.085)));
    const int gap = Dip(2);

    headerRect_ = RECT{padX, padTop, w_ - padX, padTop + headerH};
    weekdayRect_ = RECT{padX, headerRect_.bottom + Dip(1), w_ - padX,
                        headerRect_.bottom + Dip(1) + weekdayH};

    const int gridTop = weekdayRect_.bottom + gap;
    const int gridBottom = h_ - padBottom;
    gridRect_ = RECT{padX, gridTop, w_ - padX, std::max(gridTop + 6 * 8, gridBottom)};

    colW_ = std::max(1, static_cast<int>(gridRect_.right - gridRect_.left) / 7);
    rowH_ = std::max(1, static_cast<int>(gridRect_.bottom - gridRect_.top) / 6);

    const int headerPx = std::clamp(static_cast<int>(std::lround(headerH * 0.74)), 8, Dip(20));
    const int weekdayPx = std::clamp(static_cast<int>(std::lround(weekdayH * 0.72)), 6, Dip(14));
    const int dayPx = std::clamp(static_cast<int>(std::lround(rowH_ * 0.70)), 7, Dip(16));

    headerFont_ = gdi::CreateUiFont(headerPx, theme::kWeightMedium, family);
    weekdayFont_ = gdi::CreateUiFont(weekdayPx, theme::kWeightRegular, family);
    dayFont_ = gdi::CreateUiFont(dayPx, theme::kWeightRegular, family);

    // Make sure the very first paint (inside Resize) has valid calendar data.
    RecomputeDisplay();
}

void CalendarWidget::DrawBackground(HDC dc) {
    theme::PaintCardBackground(dc, w_, h_, theme::kWarmWhite, dpi_);
}

RECT CalendarWidget::DynamicRect() const {
    const LONG inset = Dip(2);
    return RECT{inset, inset, w_ - inset, h_ - inset};
}

void CalendarWidget::DrawDynamic(HDC dc) {
    if (!headerFont_ || !weekdayFont_ || !dayFont_) return;

    // Header: "December 2026"
    gdi::DrawTextLine(dc, header_, headerRect_, headerFont_, theme::kCharcoal,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Weekday labels, Monday first.
    for (int i = 0; i < 7; ++i) {
        RECT cell{gridRect_.left + i * colW_, weekdayRect_.top, gridRect_.left + (i + 1) * colW_,
                  weekdayRect_.bottom};
        gdi::DrawTextLine(dc, kWeekdayNames[i], cell, weekdayFont_, theme::kWarmGrey,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    const bool showingCurrentMonth =
        (monthOffset_ == 0 && displayYear_ == todayYear_ && displayMonth_ == todayMonth_);
    const int dotR = std::max(2, Dip(2));
    const int dotReserve = dotR * 2 + 1;

    // Day numbers.
    for (int day = 1; day <= daysInDisplayMonth_; ++day) {
        const int index = firstWeekday_ + day - 1;
        const int col = index % 7;
        const int row = index / 7;
        if (row >= 6) break;

        const LONG x = gridRect_.left + col * colW_;
        const LONG y = gridRect_.top + row * rowH_;

        RECT numberRect{x, y, x + colW_, y + rowH_ - dotReserve};
        if (numberRect.bottom <= numberRect.top) numberRect = RECT{x, y, x + colW_, y + rowH_};

        const bool isToday = showingCurrentMonth && day == todayDay_;
        gdi::DrawTextLine(dc, std::to_wstring(day), numberRect, dayFont_,
                          theme::kCharcoal,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (isToday) {
            const int cx = static_cast<int>(x + colW_ / 2);
            const int cy = static_cast<int>(y + rowH_ - dotR - 1);
            HBRUSH brush = ::CreateSolidBrush(theme::kMutedSage);
            if (brush) {
                HGDIOBJ oldBrush = ::SelectObject(dc, brush);
                HGDIOBJ oldPen = ::SelectObject(dc, ::GetStockObject(NULL_PEN));
                ::Ellipse(dc, cx - dotR, cy - dotR, cx + dotR + 1, cy + dotR + 1);
                ::SelectObject(dc, oldPen);
                ::SelectObject(dc, oldBrush);
                ::DeleteObject(brush);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Lifecycle & events
// ---------------------------------------------------------------------------

void CalendarWidget::OnStart() {
    RecomputeDisplay();
    Refresh();
    ArmTimer(MsUntilNextLocalMidnight());
}

void CalendarWidget::OnShutdown() {
    if (headerFont_) {
        ::DeleteObject(headerFont_);
        headerFont_ = nullptr;
    }
    if (weekdayFont_) {
        ::DeleteObject(weekdayFont_);
        weekdayFont_ = nullptr;
    }
    if (dayFont_) {
        ::DeleteObject(dayFont_);
        dayFont_ = nullptr;
    }
}

void CalendarWidget::OnTimer(UINT_PTR /*timerId*/) {
    HandleDateChange(false);
}

void CalendarWidget::OnSystemTimeChanged() {
    HandleDateChange(true);
}

void CalendarWidget::HandleDateChange(bool forceRefresh) {
    const int prevY = todayYear_;
    const int prevM = todayMonth_;
    const int prevD = todayDay_;
    const bool hadDate = prevY != 0;

    RecomputeDisplay();
    const bool dateChanged =
        hadDate && (prevY != todayYear_ || prevM != todayMonth_ || prevD != todayDay_);
    if (dateChanged && monthOffset_ != 0) {
        monthOffset_ = 0;  // a new day resets browsing back to the current month
        RecomputeDisplay();
    }
    if (forceRefresh || !hadDate || dateChanged) Refresh();
    ArmTimer(MsUntilNextLocalMidnight());
}

bool CalendarWidget::OnMouseWheel(int delta, POINT /*pt*/) {
    if (delta == 0) return false;
    int steps = delta / WHEEL_DELTA;
    if (steps == 0) steps = delta > 0 ? 1 : -1;

    const int next = std::clamp(monthOffset_ - steps, -kMaxMonthOffset, kMaxMonthOffset);
    if (next != monthOffset_) {
        monthOffset_ = next;
        RecomputeDisplay();
        Refresh();
    }
    return true;
}

UINT CalendarWidget::MsUntilNextLocalMidnight() const {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    const long long msToday =
        ((static_cast<long long>(st.wHour) * 60 + st.wMinute) * 60 + st.wSecond) * 1000 +
        st.wMilliseconds;
    constexpr long long kDayMs = 24LL * 60 * 60 * 1000;
    return static_cast<UINT>(std::max<long long>(500, kDayMs - msToday + 60));
}

}  // namespace nw
