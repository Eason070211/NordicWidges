// test_logic.cpp - host-side unit tests for the platform-independent logic
// (JSON config codec + Gregorian calendar math).
//
// These tests do not touch Windows APIs, so they can be built and run on any platform:
//   g++ -std=c++20 -I src -I src/core tests/test_logic.cpp src/core/Json.cpp -o test_logic
//   ./test_logic
// (On Windows they also build with cl /std:c++20 or MinGW g++.)

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/CalendarMath.h"
#include "core/Json.h"

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool condition, const char* expr, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL %s:%d  %s\n", file, line, expr);
    }
}

#define EXPECT(cond) Check((cond), #cond, __FILE__, __LINE__)

// ---------------------------------------------------------------------------
// Independent reference: days since 1970-01-01 -> weekday (Howard Hinnant's
// civil_from_days / days_from_civil). Thursday = 1970-01-01.
// ---------------------------------------------------------------------------
long long DaysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097LL + static_cast<long long>(doe) - 719468LL;
}

int ReferenceWeekdayMonday(int y, int m, int d) {
    const long long days = DaysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
    // 1970-01-01 was a Thursday (Monday-based index 3).
    const long long w = (days + 3) % 7;
    return static_cast<int>((w + 7) % 7);
}

void TestCalendar() {
    for (int year = 1900; year <= 2200; ++year) {
        for (int month = 1; month <= 12; ++month) {
            // Days in month / leap years.
            int expectedDays = 0;
            const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            expectedDays = mdays[month - 1];
            if (month == 2) {
                const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
                if (leap) expectedDays = 29;
            }
            EXPECT(nw::calmath::DaysInMonth(year, month) == expectedDays);

            // First weekday.
            const int first = nw::calmath::FirstWeekdayMonday(year, month);
            EXPECT(first == ReferenceWeekdayMonday(year, month, 1));
            EXPECT(first >= 0 && first <= 6);

            // Every day of the month maps to a correct weekday and fits the 7x6 grid.
            int lastCell = -1;
            for (int day = 1; day <= expectedDays; ++day) {
                const int cell = first + day - 1;
                EXPECT(cell >= 0 && cell < 42);  // 6 rows x 7 columns
                EXPECT(cell > lastCell);
                lastCell = cell;
                EXPECT(nw::calmath::WeekdayMonday(year, month, day) ==
                       ReferenceWeekdayMonday(year, month, day));
                EXPECT((cell % 7) == nw::calmath::WeekdayMonday(year, month, day));
            }
        }
    }

    // Spot checks with known dates.
    EXPECT(nw::calmath::FirstWeekdayMonday(2026, 12) == 1);   // 1 Dec 2026 = Tuesday
    EXPECT(nw::calmath::FirstWeekdayMonday(2024, 2) == 3);    // 1 Feb 2024 = Thursday
    EXPECT(nw::calmath::FirstWeekdayMonday(2000, 1) == 5);    // 1 Jan 2000 = Saturday
    EXPECT(nw::calmath::DaysInMonth(2000, 2) == 29);          // century leap year
    EXPECT(nw::calmath::DaysInMonth(1900, 2) == 28);          // non-leap century
    EXPECT(nw::calmath::DaysInMonth(2026, 2) == 28);
    EXPECT(nw::calmath::DaysInMonth(2028, 2) == 29);
    EXPECT(nw::calmath::DaysInMonth(2026, 11) == 30);
}

void TestJsonRoundTrip() {
    const std::string text = R"JSON({
  "schema": 1,
  "widgets": [
    {
      "id": "{7D4C2B0E-3A61-4E8B-9C2F-51A0D2E6B9A4}",
      "type": "Clock",
      "monitor": "\\\\.\\DISPLAY1",
      "position": { "col": 10, "row": 0 },
      "size": { "cols": 2, "rows": 2, "pixelWidth": 150, "pixelHeight": 150 },
      "dpi": 96,
      "locked": false,
      "enabled": true,
      "state": { "showSeconds": false, "note": "caf\u00e9 \u2615 \ud83d\udd52" }
    }
  ]
})JSON";

    nw::json::Value root;
    std::string error;
    EXPECT(nw::json::Parse(text, root, &error));
    if (!root.isObject()) {
        EXPECT(false);
        return;
    }
    EXPECT(root.find("schema") && root.find("schema")->asInt() == 1);
    const nw::json::Value* widgets = root.find("widgets");
    EXPECT(widgets && widgets->isArray() && widgets->items().size() == 1);
    const nw::json::Value& w = widgets->items()[0];
    EXPECT(w.find("type")->asString() == "Clock");
    EXPECT(w.find("monitor")->asString() == "\\\\.\\DISPLAY1");
    EXPECT(w.find("position")->find("col")->asInt() == 10);
    EXPECT(w.find("dpi")->isInteger() && w.find("dpi")->asInt() == 96);
    EXPECT(w.find("locked")->isBool() && w.find("locked")->asBool() == false);
    EXPECT(w.find("state")->find("note")->asString() == "caf\xC3\xA9 \xE2\x98\x95 \xF0\x9F\x95\x92");

    // Dump -> parse again -> identical dump.
    const std::string dumped = nw::json::Dump(root, 2);
    nw::json::Value again;
    EXPECT(nw::json::Parse(dumped, again, &error));
    EXPECT(nw::json::Dump(again, 2) == dumped);

    // Compact dump has no whitespace outside strings.
    const std::string compact = nw::json::Dump(root, -1);
    EXPECT(compact.find(": ") == std::string::npos);

    // Escaping.
    nw::json::Value tricky = nw::json::Value::MakeObject();
    tricky.set("s", nw::json::Value::MakeString("a\"b\\c\nd\te\x01"));
    const std::string trickyDump = nw::json::Dump(tricky, -1);
    nw::json::Value trickyBack;
    EXPECT(nw::json::Parse(trickyDump, trickyBack, &error));
    EXPECT(trickyBack.find("s")->asString() == "a\"b\\c\nd\te\x01");

    // Numbers.
    nw::json::Value num;
    EXPECT(nw::json::Parse("[-3, 0, 1234567890123, 1.5, 1e3, -0.25]", num, &error));
    EXPECT(num.items().size() == 6);
    EXPECT(num.items()[0].asInt() == -3);
    EXPECT(num.items()[2].asInt() == 1234567890123LL);
    EXPECT(num.items()[3].asNumber() == 1.5);
    EXPECT(num.items()[4].asNumber() == 1000.0);
    EXPECT(num.items()[5].asNumber() == -0.25);

    // Malformed documents must fail cleanly.
    const char* bad[] = {
        "", "{", "{\"a\":}", "[1,]", "{\"a\":1,}", "\"unterminated", "nul",
        "{\"a\":1} trailing", "{\"a\":01}gap", "[1 2]",
    };
    for (const char* sample : bad) {
        nw::json::Value v;
        std::string err;
        EXPECT(!nw::json::Parse(sample, v, &err));
        EXPECT(!err.empty());
    }

    // Deep nesting is rejected instead of overflowing the stack.
    std::string deep(200, '[');
    deep.append(200, ']');
    nw::json::Value deepValue;
    EXPECT(!nw::json::Parse(deep, deepValue, &error));
}

void TestJsonObjectSemantics() {
    nw::json::Value obj = nw::json::Value::MakeObject();
    obj.set("a", nw::json::Value::MakeInt(1));
    obj.set("b", nw::json::Value::MakeInt(2));
    obj.set("a", nw::json::Value::MakeInt(3));  // replace in place
    EXPECT(obj.members().size() == 2);
    EXPECT(obj.members()[0].first == "a");
    EXPECT(obj.find("a")->asInt() == 3);
    EXPECT(obj.find("missing") == nullptr);

    // Missing members on non-objects return safe defaults.
    nw::json::Value str = nw::json::Value::MakeString("x");
    EXPECT(str.find("a") == nullptr);
    EXPECT(str.asInt(7) == 7);
    EXPECT(str.items().empty());
    EXPECT(str.asNumber(2.5) == 2.5);
}

// Exercises the 1.1.0 persisted state shapes that TodoWidget / MemoWidget and the
// config "settings" block rely on (array order == task display order, CRLF memo text,
// reserved areas). The JSON layer is the same one used by the Windows build.
void TestWidgetStateShapes() {
    std::string error;

    // To-do state: tasks array with id/text/completed, order preserved on round trip.
    nw::json::Value todo = nw::json::Value::MakeObject();
    nw::json::Value tasks = nw::json::Value::MakeArray();
    const char* ids[] = {"t1", "t2", "t3"};
    const char* texts[] = {"Buy milk", "Call \xE2\x98\x95 Caf\xC3\xA9", "Ship 1.1.0"};
    const bool done[] = {false, true, false};
    for (int i = 0; i < 3; ++i) {
        nw::json::Value item = nw::json::Value::MakeObject();
        item.set("id", nw::json::Value::MakeString(ids[i]));
        item.set("text", nw::json::Value::MakeString(texts[i]));
        item.set("completed", nw::json::Value::MakeBool(done[i]));
        tasks.push(std::move(item));
    }
    todo.set("tasks", std::move(tasks));
    nw::json::Value parsedTodo;
    EXPECT(nw::json::Parse(nw::json::Dump(todo, 2), parsedTodo, &error));
    const nw::json::Value* arr = parsedTodo.find("tasks");
    EXPECT(arr && arr->isArray() && arr->items().size() == 3);
    if (arr && arr->items().size() == 3) {
        for (int i = 0; i < 3; ++i) {
            EXPECT(arr->items()[i].find("id")->asString() == ids[i]);
            EXPECT(arr->items()[i].find("text")->asString() == texts[i]);
            EXPECT(arr->items()[i].find("completed")->asBool() == done[i]);
        }
    }

    // Memo state: multi-line CRLF text survives JSON escaping unchanged.
    nw::json::Value memo = nw::json::Value::MakeObject();
    const std::string memoText = "line 1\r\nline 2\r\n\r\nlast";
    memo.set("text", nw::json::Value::MakeString(memoText));
    nw::json::Value parsedMemo;
    EXPECT(nw::json::Parse(nw::json::Dump(memo, 2), parsedMemo, &error));
    EXPECT(parsedMemo.find("text")->asString() == memoText);

    // Settings with reserved areas (manual desktop-icon fallback).
    nw::json::Value settings = nw::json::Value::MakeObject();
    settings.set("avoidDesktopIcons", nw::json::Value::MakeBool(true));
    nw::json::Value areas = nw::json::Value::MakeArray();
    nw::json::Value area = nw::json::Value::MakeObject();
    area.set("monitor", nw::json::Value::MakeString("\\\\.\\DISPLAY1"));
    area.set("col", nw::json::Value::MakeInt(0));
    area.set("row", nw::json::Value::MakeInt(0));
    area.set("cols", nw::json::Value::MakeInt(1));
    area.set("rows", nw::json::Value::MakeInt(20));
    areas.push(std::move(area));
    settings.set("reservedAreas", std::move(areas));
    nw::json::Value parsedSettings;
    EXPECT(nw::json::Parse(nw::json::Dump(settings, 2), parsedSettings, &error));
    const nw::json::Value* ra = parsedSettings.find("reservedAreas");
    EXPECT(ra && ra->isArray() && ra->items().size() == 1);
    if (ra && ra->items().size() == 1) {
        EXPECT(ra->items()[0].find("cols")->asInt() == 1);
        EXPECT(ra->items()[0].find("rows")->asInt() == 20);
        EXPECT(ra->items()[0].find("monitor")->asString() == "\\\\.\\DISPLAY1");
    }
}

}  // namespace

int main() {
    TestCalendar();
    TestJsonRoundTrip();
    TestJsonObjectSemantics();
    TestWidgetStateShapes();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
