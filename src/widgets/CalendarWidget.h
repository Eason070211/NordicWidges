#pragma once
// CalendarWidget.h - read-only month calendar (UK week: Monday -> Sunday).
//
// Shows the current month and year, a fixed 7 x 6 date grid, and a small low-saturation
// dot under today's date. Updates once per day (timer armed for local midnight); the
// mouse wheel browses adjacent months (display only - no events, reminders or editing).
// Date arithmetic is pure Gregorian calendar math; the "today" anchor comes from
// GetLocalTime(), so time zone / DST changes are reflected on the next wake-up.

#include "core/WidgetBase.h"

namespace nw {

class CalendarWidget final : public WidgetBase {
public:
    const wchar_t* Type() const override { return L"Calendar"; }

    json::Value SaveState() const override;
    void LoadState(const json::Value& state) override;
    void OnSystemTimeChanged() override;
    bool OnMouseWheel(int delta, POINT pt) override;

protected:
    void OnLayout() override;
    void DrawBackground(HDC dc) override;
    RECT DynamicRect() const override;
    void DrawDynamic(HDC dc) override;
    void OnStart() override;
    void OnShutdown() override;
    void OnTimer(UINT_PTR timerId) override;

private:
    void RecomputeDisplay();
    UINT MsUntilNextLocalMidnight() const;
    void HandleDateChange(bool forceRefresh);

    HFONT headerFont_ = nullptr;
    HFONT weekdayFont_ = nullptr;
    HFONT dayFont_ = nullptr;

    RECT headerRect_{};
    RECT weekdayRect_{};
    RECT gridRect_{};
    int colW_ = 0;
    int rowH_ = 0;

    int monthOffset_ = 0;  // 0 = current month
    int todayYear_ = 0;
    int todayMonth_ = 0;
    int todayDay_ = 0;
    int displayYear_ = 0;
    int displayMonth_ = 0;
    int daysInDisplayMonth_ = 30;
    int firstWeekday_ = 0;  // Monday-based index of day 1
    std::wstring header_;
};

}  // namespace nw
