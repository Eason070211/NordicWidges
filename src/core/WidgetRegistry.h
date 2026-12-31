#pragma once
// WidgetRegistry.h - central registry mapping widget type keys to factories.
//
// Built-in widgets (Clock, Calendar, To-do List, Memo) register themselves here at startup.
// The interface is deliberately factory-based so future types (Weather) can be added
// without touching the host. The manager and tray "Add Widget" menus list Types()
// dynamically, so a newly registered type appears automatically.

#include "Common.h"
#include "IWidget.h"

namespace nw {

struct WidgetTypeInfo {
    std::wstring type;         // "Clock"
    std::wstring displayName;  // "Clock"
    int defaultCols = 2;       // preferred size in desktop grid cells
    int defaultRows = 2;
};

class WidgetRegistry {
public:
    using Factory = std::function<std::unique_ptr<IWidget>()>;

    static WidgetRegistry& Instance();

    bool Register(const WidgetTypeInfo& info, Factory factory);
    std::unique_ptr<IWidget> Create(std::wstring_view type) const;
    bool Find(std::wstring_view type, WidgetTypeInfo& out) const;
    std::vector<WidgetTypeInfo> Types() const;
    void Clear();

private:
    struct Entry {
        WidgetTypeInfo info;
        Factory factory;
    };
    std::vector<Entry> entries_;
};

// Registers the built-in widget types shipped in this binary.
void RegisterBuiltinWidgets();

}  // namespace nw
