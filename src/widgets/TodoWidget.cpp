#include "widgets/TodoWidget.h"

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

// ---------------------------------------------------------------------------
// State persistence
// ---------------------------------------------------------------------------

std::wstring TodoWidget::NewTaskId() {
    return L"t" + std::to_wstring(++nextTaskNumber_);
}

json::Value TodoWidget::SaveState() const {
    json::Value state = json::Value::MakeObject();
    json::Value tasks = json::Value::MakeArray();
    for (const Task& t : tasks_) {
        if (t.draft) continue;  // an uncommitted draft row is never persisted
        json::Value item = json::Value::MakeObject();
        item.set("id", json::Value::MakeString(utf::ToUtf8(t.id)));
        item.set("text", json::Value::MakeString(utf::ToUtf8(t.text)));
        item.set("completed", json::Value::MakeBool(t.completed));
        tasks.push(std::move(item));
    }
    state.set("tasks", std::move(tasks));
    return state;
}

void TodoWidget::LoadState(const json::Value& state) {
    tasks_.clear();
    scrollOffset_ = 0;
    nextTaskNumber_ = 0;
    const json::Value* arr = state.find("tasks");
    if (!arr || !arr->isArray()) return;
    for (const json::Value& item : arr->items()) {
        if (!item.isObject()) continue;
        Task t;
        if (const json::Value* v = item.find("id"); v && v->isString()) {
            t.id = utf::FromUtf8(v->asString());
        }
        if (const json::Value* v = item.find("text"); v && v->isString()) {
            t.text = utf::FromUtf8(v->asString());
        }
        if (const json::Value* v = item.find("completed"); v && v->isBool()) {
            t.completed = v->asBool();
        }
        if (t.id.empty()) t.id = NewTaskId();
        // Track the numeric suffix so newly generated ids never collide with loaded ones.
        if (t.id.size() > 1 && t.id[0] == L't') {
            wchar_t* end = nullptr;
            const long n = std::wcstol(t.id.c_str() + 1, &end, 10);
            if (end && *end == L'\0' && n > nextTaskNumber_) nextTaskNumber_ = static_cast<int>(n);
        }
        tasks_.push_back(std::move(t));
    }
    ClampScroll();
}

int TodoWidget::FindTask(const std::wstring& id) const {
    for (size_t i = 0; i < tasks_.size(); ++i) {
        if (tasks_[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

std::wstring TodoWidget::Trim(const std::wstring& s) {
    size_t a = 0;
    size_t b = s.size();
    auto isSpace = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; };
    while (a < b && isSpace(s[a])) ++a;
    while (b > a && isSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// ---------------------------------------------------------------------------
// Layout & rendering
// ---------------------------------------------------------------------------

void TodoWidget::OnLayout() {
    auto release = [](HFONT& f) {
        if (f) {
            ::DeleteObject(f);
            f = nullptr;
        }
    };
    release(titleFont_);
    release(taskFont_);

    const wchar_t* family = FontManager::UiFamily();
    titleFont_ = gdi::CreateUiFont(Dip(14), theme::kWeightRegular, family);
    taskFont_ = gdi::CreateUiFont(Dip(12), theme::kWeightRegular, family);

    const int padX = Dip(14);
    const int padTop = Dip(12);
    const int padBottom = Dip(10);
    const int headerH = Dip(30);
    const int plusSize = Dip(22);
    const int gap = Dip(6);

    headerRect_ = RECT{padX, padTop, w_ - padX - plusSize - gap, padTop + headerH};
    plusRect_ = RECT{w_ - padX - plusSize, padTop + (headerH - plusSize) / 2,
                     w_ - padX, padTop + (headerH - plusSize) / 2 + plusSize};

    const int listTop = padTop + headerH + Dip(4);
    listRect_ = RECT{padX - Dip(4), listTop, w_ - padX + Dip(4), h_ - padBottom};
    rowH_ = Dip(27);
    visibleRows_ = std::max(1, static_cast<int>(listRect_.bottom - listRect_.top) / std::max(1, rowH_));
    ClampScroll();
}

void TodoWidget::DrawBackground(HDC dc) {
    theme::PaintCardBackground(dc, w_, h_, theme::kWarmWhite, dpi_);
}

RECT TodoWidget::DynamicRect() const {
    const LONG inset = 2;
    return RECT{inset, inset, w_ - inset, h_ - inset};
}

RECT TodoWidget::RowRect(int visibleRow) const {
    const LONG top = listRect_.top + visibleRow * rowH_;
    return RECT{listRect_.left, top, listRect_.right, top + rowH_};
}

RECT TodoWidget::CheckboxRect(int visibleRow) const {
    const RECT row = RowRect(visibleRow);
    const int hit = Dip(24);
    const LONG cy = (row.top + row.bottom) / 2;
    return RECT{row.left + Dip(2), cy - hit / 2, row.left + Dip(2) + hit, cy - hit / 2 + hit};
}

RECT TodoWidget::TextRect(int visibleRow) const {
    const RECT row = RowRect(visibleRow);
    return RECT{row.left + Dip(28), row.top, row.right - Dip(8), row.bottom};
}

RECT TodoWidget::RowScreenRect(int index) const {
    const int visibleRow = index - scrollOffset_;
    RECT rc = RowRect(std::clamp(visibleRow, 0, std::max(0, visibleRows_ - 1)));
    rc.left = listRect_.left;
    rc.right = listRect_.right;
    ::MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&rc), 2);  // client -> screen
    return rc;
}

void TodoWidget::DrawDynamic(HDC dc) {
    // ---- header: "Tasks" + small + button ---------------------------------
    if (titleFont_) {
        gdi::DrawTextLine(dc, L"Tasks", headerRect_, titleFont_, theme::kCharcoal,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    {
        const int cx = (plusRect_.left + plusRect_.right) / 2;
        const int cy = (plusRect_.top + plusRect_.bottom) / 2;
        const int half = std::max(3, Dip(5));
        HPEN pen = ::CreatePen(PS_SOLID, std::max(1, Dip(2)), theme::kMutedSage);
        HGDIOBJ oldPen = ::SelectObject(dc, pen);
        ::MoveToEx(dc, cx - half, cy, nullptr);
        ::LineTo(dc, cx + half + 1, cy);
        ::MoveToEx(dc, cx, cy - half, nullptr);
        ::LineTo(dc, cx, cy + half + 1);
        ::SelectObject(dc, oldPen);
        ::DeleteObject(pen);
    }

    // ---- task rows ----------------------------------------------------------
    if (taskFont_) {
        const int count = static_cast<int>(tasks_.size());
        for (int r = 0; r < visibleRows_; ++r) {
            const int idx = scrollOffset_ + r;
            if (idx >= count) break;
            const Task& t = tasks_[idx];
            const RECT cbRect = CheckboxRect(r);
            const int cx = (cbRect.left + cbRect.right) / 2;
            const int cy = (cbRect.top + cbRect.bottom) / 2;
            const int rad = std::max(4, Dip(6));

            if (t.completed && !t.draft) {
                HBRUSH brush = ::CreateSolidBrush(theme::kMutedSage);
                HGDIOBJ oldBrush = ::SelectObject(dc, brush);
                HGDIOBJ oldPen = ::SelectObject(dc, ::GetStockObject(NULL_PEN));
                ::Ellipse(dc, cx - rad, cy - rad, cx + rad + 1, cy + rad + 1);
                ::SelectObject(dc, oldPen);
                ::SelectObject(dc, oldBrush);
                ::DeleteObject(brush);

                HPEN check = ::CreatePen(PS_SOLID, std::max(1, Dip(2)), theme::kWarmWhite);
                HGDIOBJ prevPen = ::SelectObject(dc, check);
                ::MoveToEx(dc, cx - rad / 2, cy, nullptr);
                ::LineTo(dc, cx - rad / 6 + 1, cy + rad / 3);
                ::LineTo(dc, cx + rad / 2, cy - rad / 3);
                ::SelectObject(dc, prevPen);
                ::DeleteObject(check);
            } else {
                HPEN ring = ::CreatePen(PS_SOLID, std::max(1, Dip(1)), theme::kWarmGrey);
                HGDIOBJ oldPen = ::SelectObject(dc, ring);
                HGDIOBJ oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
                ::Ellipse(dc, cx - rad, cy - rad, cx + rad + 1, cy + rad + 1);
                ::SelectObject(dc, oldBrush);
                ::SelectObject(dc, oldPen);
                ::DeleteObject(ring);
            }

            const RECT textRc = TextRect(r);
            const std::wstring placeholder = L"New task...";
            const std::wstring& label = (t.text.empty() && t.draft) ? placeholder : t.text;
            const COLORREF textColor =
                t.draft ? theme::kWarmGrey : (t.completed ? theme::kWarmGrey : theme::kCharcoal);
            const UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
            gdi::DrawTextLine(dc, label, textRc, taskFont_, textColor, fmt);

            if (t.completed && !t.text.empty() && !t.draft) {
                const SIZE sz = gdi::MeasureText(dc, t.text, taskFont_);
                const int maxW = std::max(0L, textRc.right - textRc.left);
                const int lineW = std::min<int>(sz.cx, maxW);
                if (lineW > 0) {
                    const int lineY = cy;
                    HPEN strike = ::CreatePen(PS_SOLID, 1, theme::kWarmGrey);
                    HGDIOBJ oldPen = ::SelectObject(dc, strike);
                    ::MoveToEx(dc, textRc.left, lineY, nullptr);
                    ::LineTo(dc, textRc.left + lineW, lineY);
                    ::SelectObject(dc, oldPen);
                    ::DeleteObject(strike);
                }
            }
        }

        // ---- subtle scroll thumb when the list overflows ---------------------
        if (count > visibleRows_) {
            const int trackH = std::max(1, static_cast<int>(listRect_.bottom - listRect_.top));
            const int thumbH = std::max(Dip(14), trackH * visibleRows_ / count);
            const int maxScroll = std::max(1, count - visibleRows_);
            const int thumbY = listRect_.top +
                               (trackH - thumbH) * std::clamp(scrollOffset_, 0, maxScroll) / maxScroll;
            RECT thumb{w_ - Dip(7), thumbY, w_ - Dip(4), thumbY + thumbH};
            HBRUSH brush = ::CreateSolidBrush(theme::kWarmGrey);
            HGDIOBJ oldBrush = ::SelectObject(dc, brush);
            HGDIOBJ oldPen = ::SelectObject(dc, ::GetStockObject(NULL_PEN));
            ::RoundRect(dc, thumb.left, thumb.top, thumb.right, thumb.bottom, Dip(4), Dip(4));
            ::SelectObject(dc, oldPen);
            ::SelectObject(dc, oldBrush);
            ::DeleteObject(brush);
        }
    }
}

void TodoWidget::OnShutdown() {
    if (titleFont_) {
        ::DeleteObject(titleFont_);
        titleFont_ = nullptr;
    }
    if (taskFont_) {
        ::DeleteObject(taskFont_);
        taskFont_ = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Interaction
// ---------------------------------------------------------------------------

void TodoWidget::ClampScroll() {
    const int count = static_cast<int>(tasks_.size());
    const int maxScroll = std::max(0, count - visibleRows_);
    scrollOffset_ = std::clamp(scrollOffset_, 0, maxScroll);
}

void TodoWidget::EnsureVisible(int index) {
    if (index < scrollOffset_) scrollOffset_ = index;
    if (index >= scrollOffset_ + visibleRows_) scrollOffset_ = index - visibleRows_ + 1;
    ClampScroll();
}

int TodoWidget::TaskIndexAt(POINT pt) const {
    if (!PointIn(listRect_, pt)) return -1;
    if (rowH_ <= 0) return -1;
    const int visibleRow = static_cast<int>(pt.y - listRect_.top) / rowH_;
    if (visibleRow < 0 || visibleRow >= visibleRows_) return -1;
    const int idx = scrollOffset_ + visibleRow;
    if (idx >= static_cast<int>(tasks_.size())) return -1;
    return idx;
}

bool TodoWidget::OnPointerDown(POINT pt, bool /*rightButton*/) {
    if (!hwnd_) return false;
    if (PointIn(plusRect_, pt)) {
        BeginAddTask();
        return true;  // + button never starts a drag
    }
    const int idx = TaskIndexAt(pt);
    if (idx < 0) return false;
    const int visibleRow = idx - scrollOffset_;
    if (tasks_[idx].draft) return true;  // draft row is owned by the open editor
    if (PointIn(CheckboxRect(visibleRow), pt)) {
        ToggleTask(tasks_[idx].id);
        return true;  // checkbox click never starts a drag
    }
    if (PointIn(TextRect(visibleRow), pt)) {
        BeginEditTask(tasks_[idx].id);
        return true;  // editing never starts a drag
    }
    return false;  // gap between checkbox and text: drag handle
}

bool TodoWidget::OnMouseWheel(int delta, POINT /*pt*/) {
    if (delta == 0) return false;
    int steps = delta / WHEEL_DELTA;
    if (steps == 0) steps = delta > 0 ? 1 : -1;
    const int count = static_cast<int>(tasks_.size());
    const int maxScroll = std::max(0, count - visibleRows_);
    const int next = std::clamp(scrollOffset_ - steps, 0, maxScroll);
    if (next != scrollOffset_) {
        scrollOffset_ = next;
        Refresh();
    }
    return true;
}

bool TodoWidget::OnContextMenu(POINT pt) {
    const int idx = TaskIndexAt(pt);
    if (idx < 0) return false;
    if (tasks_[idx].draft) return true;
    const std::wstring taskId = tasks_[idx].id;

    POINT screen = pt;
    ::ClientToScreen(hwnd_, &screen);
    HMENU menu = ::CreatePopupMenu();
    if (!menu) return true;
    ::AppendMenuW(menu, MF_STRING, 1, L"Edit task");
    ::AppendMenuW(menu, MF_STRING, 2, L"Delete task");
    HWND owner = hostWindow_ ? hostWindow_ : hwnd_;
    ::SetForegroundWindow(owner);
    const UINT cmd = ::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                        screen.x, screen.y, owner, nullptr);
    ::DestroyMenu(menu);
    ::PostMessageW(owner, WM_NULL, 0, 0);

    if (cmd == 1) BeginEditTask(taskId);
    if (cmd == 2) DeleteTask(taskId);
    return true;
}

void TodoWidget::BeginAddTask() {
    Task t;
    t.id = NewTaskId();
    t.draft = true;
    tasks_.push_back(std::move(t));
    const int idx = static_cast<int>(tasks_.size()) - 1;
    EnsureVisible(idx);
    Refresh();

    const std::wstring id = tasks_[idx].id;
    RECT rc = RowScreenRect(idx);
    rc.left -= Dip(4);
    rc.right += Dip(4);
    rc.top -= Dip(2);
    rc.bottom = rc.top + std::max(rowH_, Dip(26)) + Dip(2);
    InlineEditor::Open(hostWindow_, hwnd_, rc, L"", false,
                       [this, id](const std::wstring& text) { CommitTaskEdit(id, true, text); },
                       [this, id]() { CancelTaskEdit(id, true); }, {});
}

void TodoWidget::BeginEditTask(const std::wstring& id) {
    const int idx = FindTask(id);
    if (idx < 0) return;
    EnsureVisible(idx);
    Refresh();
    RECT rc = RowScreenRect(idx);
    rc.left -= Dip(4);
    rc.right += Dip(4);
    rc.top -= Dip(2);
    rc.bottom = rc.top + std::max(rowH_, Dip(26)) + Dip(2);
    InlineEditor::Open(hostWindow_, hwnd_, rc, tasks_[idx].text, false,
                       [this, id](const std::wstring& text) { CommitTaskEdit(id, false, text); },
                       [this, id]() { CancelTaskEdit(id, false); }, {});
}

void TodoWidget::CommitTaskEdit(const std::wstring& id, bool isNew, const std::wstring& text) {
    const int idx = FindTask(id);
    if (idx < 0) return;
    const std::wstring trimmed = Trim(text);
    if (trimmed.empty()) {
        if (isNew) tasks_.erase(tasks_.begin() + idx);
        ClampScroll();
        Refresh();
        return;  // existing task text is left unchanged
    }
    tasks_[idx].text = trimmed;
    tasks_[idx].draft = false;
    ClampScroll();
    Refresh();
    RequestSave();
}

void TodoWidget::CancelTaskEdit(const std::wstring& id, bool isNew) {
    if (isNew) {
        const int idx = FindTask(id);
        if (idx >= 0) tasks_.erase(tasks_.begin() + idx);
        ClampScroll();
        Refresh();
    }
}

void TodoWidget::ToggleTask(const std::wstring& id) {
    const int idx = FindTask(id);
    if (idx < 0) return;
    tasks_[idx].completed = !tasks_[idx].completed;
    Refresh();
    RequestSave();
}

void TodoWidget::DeleteTask(const std::wstring& id) {
    const int idx = FindTask(id);
    if (idx < 0) return;
    tasks_.erase(tasks_.begin() + idx);
    ClampScroll();
    Refresh();
    RequestSave();
}

}  // namespace nw
