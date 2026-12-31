#pragma once
// TodoWidget.h - interactive local To-do list (3 x 3 desktop grid cells).
//
// Deliberately simple: no due dates, reminders, priorities, sync, accounts or repeating
// tasks. Each instance owns an independent task list persisted in its config "state"
// object:
//   "state": { "tasks": [ { "id": "t1", "text": "...", "completed": false }, ... ] }
// Array order == display order. Completed tasks stay visible with muted styling.
//
// Interaction model:
//   * "+" button (header right)   -> append a draft row and open a single-line native
//                                    popup editor; Enter commits, Escape cancels.
//   * checkbox click              -> toggle completed (does not start a drag).
//   * task text click             -> edit in place (single-line popup, pre-filled).
//   * right-click on a task       -> "Edit task" / "Delete task".
//   * mouse wheel                 -> scroll long lists.
//   * header title / empty areas  -> non-interactive (drag handle for unlocking).

#include "core/WidgetBase.h"

namespace nw {

class TodoWidget final : public WidgetBase {
public:
    const wchar_t* Type() const override { return L"Todo"; }

    json::Value SaveState() const override;
    void LoadState(const json::Value& state) override;

    bool OnPointerDown(POINT pt, bool rightButton) override;
    bool OnMouseWheel(int delta, POINT pt) override;
    bool OnContextMenu(POINT pt) override;
    bool HasUserData() const override { return !tasks_.empty(); }

protected:
    void OnLayout() override;
    void DrawBackground(HDC dc) override;
    RECT DynamicRect() const override;
    void DrawDynamic(HDC dc) override;
    void OnShutdown() override;

private:
    struct Task {
        std::wstring id;
        std::wstring text;
        bool completed = false;
        bool draft = false;  // unsaved new row shown while its editor is open
    };

    std::wstring NewTaskId();
    int FindTask(const std::wstring& id) const;
    int TaskIndexAt(POINT pt) const;
    void ClampScroll();
    void EnsureVisible(int index);
    RECT RowRect(int visibleRow) const;
    RECT CheckboxRect(int visibleRow) const;
    RECT TextRect(int visibleRow) const;
    RECT RowScreenRect(int index) const;

    void BeginAddTask();
    void BeginEditTask(const std::wstring& id);
    void CommitTaskEdit(const std::wstring& id, bool isNew, const std::wstring& text);
    void CancelTaskEdit(const std::wstring& id, bool isNew);
    void ToggleTask(const std::wstring& id);
    void DeleteTask(const std::wstring& id);

    static std::wstring Trim(const std::wstring& s);

    std::vector<Task> tasks_;
    int nextTaskNumber_ = 0;
    int scrollOffset_ = 0;

    HFONT titleFont_ = nullptr;
    HFONT taskFont_ = nullptr;
    RECT headerRect_{};
    RECT plusRect_{};
    RECT listRect_{};
    int rowH_ = 24;
    int visibleRows_ = 1;
};

}  // namespace nw
