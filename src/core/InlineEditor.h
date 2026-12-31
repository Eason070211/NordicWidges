#pragma once
// InlineEditor.h - lightweight native Win32 text input popup for widget content.
//
// Desktop child windows (children of Progman / WorkerW) are not reliable keyboard
// focus targets, so text entry happens in a small, temporary top-level popup
// (WS_EX_TOOLWINDOW, never in the taskbar) that owns a normal EDIT control:
//   * To-do: single-line, Enter commits, Escape cancels.
//   * Memo : multi-line, Enter inserts a line break, Escape / focus loss commits
//            (the memo saves continuously with a debounce while typing).
// Only one editor exists at a time; opening a second one commits and closes the first.

#include "Common.h"

namespace nw {

class InlineEditor {
public:
    using TextFn = std::function<void(const std::wstring& text)>;
    using CancelFn = std::function<void()>;

    // Opens the shared popup over rectScreen (screen coordinates).
    //   widgetHwnd : the widget window that owns this edit session
    //   multiline  : true for Memo, false for To-do
    //   onCommit   : called with the final text
    //   onCancel   : called when a single-line edit is cancelled with Escape
    //   onChange   : called on every text change (may be empty)
    static void Open(HWND ownerHost, HWND widgetHwnd, const RECT& rectScreen,
                     const std::wstring& initial, bool multiline, TextFn onCommit,
                     CancelFn onCancel, TextFn onChange);

    // Closes the popup programmatically: commit=true calls onCommit(text), false onCancel().
    static void Close(bool commit);

    static bool IsOpen();
    static bool IsOpenForWidget(HWND widgetHwnd);
};

}  // namespace nw
