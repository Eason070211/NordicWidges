#include "WidgetRegistry.h"

#include "widgets/CalendarWidget.h"
#include "widgets/ClockWidget.h"
#include "widgets/MemoWidget.h"
#include "widgets/TodoWidget.h"

namespace nw {

WidgetRegistry& WidgetRegistry::Instance() {
    static WidgetRegistry registry;
    return registry;
}

bool WidgetRegistry::Register(const WidgetTypeInfo& info, Factory factory) {
    if (info.type.empty() || !factory) return false;
    for (Entry& e : entries_) {
        if (e.info.type == info.type) {
            e.info = info;
            e.factory = std::move(factory);
            return true;
        }
    }
    entries_.push_back(Entry{info, std::move(factory)});
    return true;
}

std::unique_ptr<IWidget> WidgetRegistry::Create(std::wstring_view type) const {
    for (const Entry& e : entries_) {
        if (e.info.type == type) return e.factory();
    }
    return nullptr;
}

bool WidgetRegistry::Find(std::wstring_view type, WidgetTypeInfo& out) const {
    for (const Entry& e : entries_) {
        if (e.info.type == type) {
            out = e.info;
            return true;
        }
    }
    return false;
}

std::vector<WidgetTypeInfo> WidgetRegistry::Types() const {
    std::vector<WidgetTypeInfo> result;
    result.reserve(entries_.size());
    for (const Entry& e : entries_) result.push_back(e.info);
    return result;
}

void WidgetRegistry::Clear() { entries_.clear(); }

void RegisterBuiltinWidgets() {
    WidgetRegistry& registry = WidgetRegistry::Instance();
    registry.Register(WidgetTypeInfo{L"Clock", L"Clock", 2, 2},
                      [] { return std::make_unique<ClockWidget>(); });
    registry.Register(WidgetTypeInfo{L"Calendar", L"Calendar", 3, 2},
                      [] { return std::make_unique<CalendarWidget>(); });
    registry.Register(WidgetTypeInfo{L"Todo", L"To-do List", 3, 3},
                      [] { return std::make_unique<TodoWidget>(); });
    registry.Register(WidgetTypeInfo{L"Memo", L"Memo", 3, 2},
                      [] { return std::make_unique<MemoWidget>(); });
    // Future: Weather - register here (e.g. WidgetTypeInfo{L"Weather", L"Weather", 2, 2})
    // once implemented; the manager and tray "Add Widget" menus populate from this list.
}

}  // namespace nw
