#pragma once
// CalendarMath.h - pure Gregorian calendar arithmetic shared by CalendarWidget and the
// host-side unit tests (no Windows dependencies).

namespace nw::calmath {

constexpr bool IsLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

// Number of days in the given month (1..12).
constexpr int DaysInMonth(int year, int month) {
    constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && IsLeapYear(year)) return 29;
    return kDays[month - 1];
}

// Weekday index of the first day of the month, Monday = 0 ... Sunday = 6.
// Sakamoto's algorithm.
constexpr int FirstWeekdayMonday(int year, int month) {
    constexpr int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = year;
    if (month < 3) y -= 1;
    const int sundayZero = (y + y / 4 - y / 100 + y / 400 + t[month - 1] + 1) % 7;
    return (sundayZero + 6) % 7;
}

// Weekday index of an arbitrary date, Monday = 0 ... Sunday = 6.
constexpr int WeekdayMonday(int year, int month, int day) {
    return (FirstWeekdayMonday(year, month) + day - 1) % 7;
}

}  // namespace nw::calmath
