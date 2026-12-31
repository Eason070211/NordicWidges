#pragma once
// MemoWidget.h - simple local plain-text memo (3 x 2 desktop grid cells).
//
// Clicking the memo body opens the lightweight native multi-line editor popup
// (InlineEditor). Every change updates the in-memory text immediately, repaints the
// memo and arms a short debounce timer (~600 ms) before the text is written to disk
// through the existing atomic JSON configuration writer. Persisted in "state":
//   "state": { "text": "line 1\r\nline 2" }
//
// No rich text, images, cloud sync or accounts. Each instance is independent.
// The small header strip above the text is non-interactive so the memo can be dragged
// (when unlocked); the body is fully interactive and never starts a drag.

#include "core/WidgetBase.h"

namespace nw {

class MemoWidget final : public WidgetBase {
public:
    const wchar_t* Type() const override { return L"Memo"; }

    json::Value SaveState() const override;
    void LoadState(const json::Value& state) override;

    bool OnPointerDown(POINT pt, bool rightButton) override;
    bool HasUserData() const override;

protected:
    void OnLayout() override;
    void DrawBackground(HDC dc) override;
    RECT DynamicRect() const override;
    void DrawDynamic(HDC dc) override;
    void OnShutdown() override;
    void OnTimer(UINT_PTR timerId) override;

private:
    static constexpr UINT kSaveDebounceMs = 600;

    void BeginEdit();
    void ApplyText(const std::wstring& text, bool final);
    static std::wstring NormalizeNewlines(const std::wstring& in);

    std::wstring text_;
    bool savePending_ = false;
    HFONT labelFont_ = nullptr;
    HFONT bodyFont_ = nullptr;
    RECT headerRect_{};
    RECT bodyRect_{};
};

}  // namespace nw
