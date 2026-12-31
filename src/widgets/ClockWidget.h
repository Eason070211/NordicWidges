#pragma once
// ClockWidget.h - 24-hour digital clock (HH:MM), Scandinavian minimal styling.
//
// Time source: GetLocalTime() (Windows local time, automatically reflects time zone and
// DST). The timer is armed for exactly the number of milliseconds until the next minute
// boundary (or next second when seconds are enabled) and re-armed after every tick, so
// the process wakes ~1x per minute while idle.

#include "core/WidgetBase.h"

namespace nw {

class ClockWidget final : public WidgetBase {
public:
    const wchar_t* Type() const override { return L"Clock"; }

    json::Value SaveState() const override;
    void LoadState(const json::Value& state) override;
    void OnSystemTimeChanged() override;

protected:
    void OnLayout() override;
    void DrawBackground(HDC dc) override;
    RECT DynamicRect() const override;
    void DrawDynamic(HDC dc) override;
    void OnStart() override;
    void OnShutdown() override;
    void OnTimer(UINT_PTR timerId) override;

private:
    void UpdateTime(bool forceRefresh);
    UINT ComputeDelayMs() const;

    HFONT font_ = nullptr;
    std::wstring timeText_;
    RECT textRect_{};
    bool showSeconds_ = false;
};

}  // namespace nw
