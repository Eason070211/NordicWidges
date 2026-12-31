#include "DesktopIcons.h"

#include <oleauto.h>

namespace nw {

namespace {

// ---------------------------------------------------------------------------
// Minimal UI Automation client bindings.
//
// Calls go through the COM vtable with explicit function-pointer types instead of
// file-local C++ "interface" structs with pure virtual methods. Reason: MinGW-w64
// GCC 10 at -O2 devirtualised calls on such abstract structs that have no overrider
// in the translation unit and replaced them with __cxa_pure_virtual (verified in
// the generated assembly). That made every successful CoCreateInstance crash with
// STATUS_FATAL_APP_EXIT before the tray icon was created. Explicit vtable-slot
// dispatch is ABI-exact, immune to that optimiser behaviour, and identical under
// MSVC and MinGW-w64.
//
// Slot numbers follow the Windows SDK UIAutomationClient IDL (IUnknown = 0..2,
// 64-bit pointers => byte offset = slot * 8):
//   IUIAutomation:               GetRootElement 5, CreatePropertyCondition 23,
//                                CreateAndCondition 25
//   IUIAutomationElement:        FindFirst 5, FindAll 6, get_CurrentBoundingRectangle 43
//   IUIAutomationElementArray:   get_Length 3, GetElement 4
// ---------------------------------------------------------------------------

using ComPtr = void*;

template <typename Fn>
Fn ComSlot(ComPtr obj, int slot) {
    void** vtbl = *reinterpret_cast<void***>(obj);
    return reinterpret_cast<Fn>(vtbl[slot]);
}

using ReleaseFn = ULONG(STDMETHODCALLTYPE*)(ComPtr);
using GetRootElementFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, ComPtr* root);
using CreatePropertyConditionFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, int propertyId, VARIANT value,
                                                             ComPtr* newCondition);
using CreateAndConditionFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, ComPtr condition1,
                                                         ComPtr condition2, ComPtr* newCondition);
using FindFirstFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, int scope, ComPtr condition, ComPtr* found);
using FindAllFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, int scope, ComPtr condition, ComPtr* found);
using GetBoundingRectangleFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, RECT* retVal);
using GetLengthFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, int* length);
using GetElementFn = HRESULT(STDMETHODCALLTYPE*)(ComPtr, int index, ComPtr* element);

constexpr int kSlotRelease = 2;
constexpr int kUiaSlotGetRootElement = 5;
constexpr int kUiaSlotCreatePropertyCondition = 23;
constexpr int kUiaSlotCreateAndCondition = 25;
constexpr int kElementSlotFindFirst = 5;
constexpr int kElementSlotFindAll = 6;
constexpr int kElementSlotGetCurrentBoundingRectangle = 43;
constexpr int kArraySlotGetLength = 3;
constexpr int kArraySlotGetElement = 4;

void ComRelease(ComPtr& p) {
    if (p) {
        ComSlot<ReleaseFn>(p, kSlotRelease)(p);
        p = nullptr;
    }
}

HRESULT UiaGetRootElement(ComPtr uia, ComPtr* root) {
    return ComSlot<GetRootElementFn>(uia, kUiaSlotGetRootElement)(uia, root);
}

HRESULT UiaCreateAndCondition(ComPtr uia, ComPtr a, ComPtr b, ComPtr* out) {
    return ComSlot<CreateAndConditionFn>(uia, kUiaSlotCreateAndCondition)(uia, a, b, out);
}

HRESULT UiaCreatePropertyCondition(ComPtr uia, int propertyId, VARIANT value, ComPtr* out) {
    return ComSlot<CreatePropertyConditionFn>(uia, kUiaSlotCreatePropertyCondition)(
        uia, propertyId, value, out);
}

HRESULT ElementFindFirst(ComPtr el, int scope, ComPtr condition, ComPtr* found) {
    return ComSlot<FindFirstFn>(el, kElementSlotFindFirst)(el, scope, condition, found);
}

HRESULT ElementFindAll(ComPtr el, int scope, ComPtr condition, ComPtr* found) {
    return ComSlot<FindAllFn>(el, kElementSlotFindAll)(el, scope, condition, found);
}

HRESULT ElementGetBoundingRectangle(ComPtr el, RECT* rc) {
    return ComSlot<GetBoundingRectangleFn>(el, kElementSlotGetCurrentBoundingRectangle)(el, rc);
}

HRESULT ArrayGetLength(ComPtr arr, int* length) {
    return ComSlot<GetLengthFn>(arr, kArraySlotGetLength)(arr, length);
}

HRESULT ArrayGetElement(ComPtr arr, int index, ComPtr* el) {
    return ComSlot<GetElementFn>(arr, kArraySlotGetElement)(arr, index, el);
}

constexpr int kUiaControlTypePropertyId = 30003;
constexpr int kUiaClassNamePropertyId = 30012;
constexpr int kUiaListItemControlTypeId = 50007;
constexpr int kUiaListControlTypeId = 50008;
constexpr int kTreeScopeChildren = 2;
constexpr int kTreeScopeDescendants = 4;

const CLSID kClsidCUIAutomation = {0xff48dba4, 0x60ef, 0x4201,
                                   {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}};
const IID kIidIUIAutomation = {0x30cbe57d, 0xd9d0, 0x452a,
                               {0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee}};

std::wstring HexHr(HRESULT hr) {
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"0x%08X", static_cast<unsigned>(hr));
    return buf;
}

HRESULT MakeIntCondition(ComPtr uia, int propertyId, LONG value, ComPtr* out) {
    VARIANT v;
    ::VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = value;
    return UiaCreatePropertyCondition(uia, propertyId, v, out);
}

HRESULT MakeStringCondition(ComPtr uia, int propertyId, const wchar_t* value, ComPtr* out) {
    VARIANT v;
    ::VariantInit(&v);
    v.vt = VT_BSTR;
    v.bstrVal = ::SysAllocString(value);
    if (!v.bstrVal) return E_OUTOFMEMORY;
    const HRESULT hr = UiaCreatePropertyCondition(uia, propertyId, v, out);
    ::VariantClear(&v);
    return hr;
}

DesktopIconScan RunScan(const ULONGLONG t0, DesktopIconScan result) {
    ComPtr uia = nullptr;
    HRESULT hr = ::CoCreateInstance(kClsidCUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                    kIidIUIAutomation, &uia);
    if (FAILED(hr) || !uia) {
        result.detail = L"UIA unavailable: CoCreateInstance(CUIAutomation) failed hr=" + HexHr(hr);
        return result;
    }
    result.uiaAvailable = true;

    ComPtr root = nullptr;
    hr = UiaGetRootElement(uia, &root);
    if (FAILED(hr) || !root) {
        result.detail = L"UIA unavailable: GetRootElement failed hr=" + HexHr(hr);
        ComRelease(uia);
        return result;
    }

    // Conditions: ListItem control type, List control type, SysListView32 class name.
    ComPtr cListItem = nullptr;
    ComPtr cList = nullptr;
    ComPtr cClass = nullptr;
    ComPtr cListAndClass = nullptr;
    ComPtr cItemAndClass = nullptr;

    MakeIntCondition(uia, kUiaControlTypePropertyId, kUiaListItemControlTypeId, &cListItem);
    MakeIntCondition(uia, kUiaControlTypePropertyId, kUiaListControlTypeId, &cList);
    MakeStringCondition(uia, kUiaClassNamePropertyId, L"SysListView32", &cClass);
    if (cList && cClass) UiaCreateAndCondition(uia, cList, cClass, &cListAndClass);
    if (cListItem && cClass) UiaCreateAndCondition(uia, cListItem, cClass, &cItemAndClass);

    // 1. Locate the desktop icon list view (List + ClassName SysListView32).
    ComPtr listView = nullptr;
    if (cListAndClass) {
        hr = ElementFindFirst(root, kTreeScopeDescendants, cListAndClass, &listView);
        if (FAILED(hr)) listView = nullptr;
    }
    result.listViewFound = (listView != nullptr);

    // 2. Enumerate the ListItem children of that list view.
    ComPtr items = nullptr;
    if (listView && cItemAndClass) {
        hr = ElementFindAll(listView, kTreeScopeChildren, cItemAndClass, &items);
        if (FAILED(hr)) items = nullptr;
        if (items) {
            int len = 0;
            ArrayGetLength(items, &len);
            if (len == 0) {
                // Some builds nest the items one level deeper inside the list view.
                ComRelease(items);
                ElementFindAll(listView, kTreeScopeDescendants, cListItem, &items);
            }
        }
    }

    // 3. Best-effort fallback: query ListItem + ClassName directly under the desktop root.
    bool usedFallbackQuery = false;
    if (!items && cItemAndClass) {
        hr = ElementFindAll(root, kTreeScopeDescendants, cItemAndClass, &items);
        if (SUCCEEDED(hr) && items) usedFallbackQuery = true;
    }

    int itemCount = 0;
    if (items) {
        ArrayGetLength(items, &itemCount);
        for (int i = 0; i < itemCount; ++i) {
            ComPtr el = nullptr;
            if (FAILED(ArrayGetElement(items, i, &el)) || !el) continue;
            RECT rc{};
            if (SUCCEEDED(ElementGetBoundingRectangle(el, &rc))) {
                if (rc.right > rc.left && rc.bottom > rc.top) result.rects.push_back(rc);
            }
            ComRelease(el);
        }
        result.succeeded = true;
    }

    wchar_t buf[256]{};
    std::swprintf(buf, 256,
                  L"UIA scan: %s, listView=%s, items=%d, rects=%d%s, elapsed=%ums",
                  result.succeeded ? L"ok" : L"failed",
                  result.listViewFound ? L"found" : L"missing",
                  itemCount, static_cast<int>(result.rects.size()),
                  usedFallbackQuery ? L" (root fallback query)" : L"",
                  static_cast<unsigned>(::GetTickCount64() - t0));
    result.detail = buf;

    ComRelease(items);
    ComRelease(listView);
    ComRelease(cItemAndClass);
    ComRelease(cListAndClass);
    ComRelease(cClass);
    ComRelease(cList);
    ComRelease(cListItem);
    ComRelease(root);
    ComRelease(uia);
    return result;
}

}  // namespace

DesktopIconScan ScanDesktopIcons() {
    const ULONGLONG t0 = ::GetTickCount64();
    DesktopIconScan result;
    try {
        result = RunScan(t0, result);
    } catch (...) {
        // Never let a scan failure abort startup - reserved areas remain as fallback.
        result.succeeded = false;
        result.rects.clear();
        result.detail = L"UIA scan aborted: unexpected C++ exception (reserved-area fallback active)";
    }
    result.elapsedMs = static_cast<unsigned>(::GetTickCount64() - t0);
    return result;
}

}  // namespace nw
