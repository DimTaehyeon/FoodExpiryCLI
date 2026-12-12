#include "Date.h"

#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace {
long long daysBeforeYear(int year) {
    const long long previous = year - 1;
    return 365 * previous + previous / 4 - previous / 100 + previous / 400;
}
}

Date::Date(int year, int month, int day) : Date(year, month, day, InternalDate{}) {
    if (!isValid(year, month, day)) {
        throw std::invalid_argument("유효하지 않은 날짜입니다.");
    }
}

Date::Date(int year, int month, int day, InternalDate) : year(year), month(month), day(day) {}

Date Date::today() {
    const auto now = std::time(nullptr);
#ifdef _WIN32
    std::tm localDate{};
    const auto* local = localtime_s(&localDate, &now) == 0 ? &localDate : nullptr;
#else
    const auto* local = std::localtime(&now);
#endif
    if (!local) {
        throw std::runtime_error("PC의 현재 날짜를 확인할 수 없습니다.");
    }
    return Date(local->tm_year + 1900, local->tm_mon + 1, local->tm_mday);
}

std::optional<Date> Date::parse(const std::string& text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-' ||
        text.find_first_not_of("0123456789", 0) != 4 ||
        text.find_first_not_of("0123456789", 5) != 7 ||
        text.find_first_not_of("0123456789", 8) != std::string::npos) {
        return std::nullopt;
    }
    const int year = std::stoi(text.substr(0, 4));
    const int month = std::stoi(text.substr(5, 2));
    const int day = std::stoi(text.substr(8, 2));
    if (!isValid(year, month, day)) {
        return std::nullopt;
    }
    return Date(year, month, day);
}

bool Date::isValid(int year, int month, int day) {
    return year >= 1900 && year <= 9999 && month >= 1 && month <= 12 &&
           day >= 1 && day <= daysInMonth(year, month);
}

int Date::getYear() const { return year; }
int Date::getMonth() const { return month; }
int Date::getDay() const { return day; }

std::string Date::toString() const {
    std::ostringstream formatted;
    formatted << std::setfill('0') << std::setw(4) << year << '-'
              << std::setw(2) << month << '-' << std::setw(2) << day;
    return formatted.str();
}

int Date::daysUntil(const Date& target) const {
    return static_cast<int>(target.toSerialDay() - toSerialDay());
}

Date Date::addDays(int days) const { return fromSerialDay(toSerialDay() + days); }

Date Date::startOfWeek() const {
    // 그레고리력 0001년 1월 1일(일련번호 0)을 월요일로 두고 주 시작일 계산
    return addDays(-static_cast<int>(toSerialDay() % 7));
}

Date Date::startOfMonth() const { return Date(year, month, 1, InternalDate{}); }
Date Date::endOfMonth() const { return Date(year, month, daysInMonth(year, month), InternalDate{}); }

bool Date::operator<(const Date& other) const {
    return std::tie(year, month, day) < std::tie(other.year, other.month, other.day);
}

bool Date::operator==(const Date& other) const {
    return std::tie(year, month, day) == std::tie(other.year, other.month, other.day);
}

bool Date::isLeapYear(int year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

int Date::daysInMonth(int year, int month) {
    constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && isLeapYear(year));
}

long long Date::toSerialDay() const {
    auto days = daysBeforeYear(year) + day - 1;
    for (int previous = 1; previous < month; ++previous) {
        days += daysInMonth(year, previous);
    }
    return days;
}

Date Date::fromSerialDay(long long value) {
    if (value < daysBeforeYear(1899) || value >= daysBeforeYear(10001)) {
        throw std::out_of_range("지원하는 날짜 범위를 벗어났습니다.");
    }
    int first = 1899;
    int last = 10001;
    while (first + 1 < last) {
        const int middle = first + (last - first) / 2;
        if (daysBeforeYear(middle) <= value) {
            first = middle;
        } else {
            last = middle;
        }
    }
    int dayOfYear = static_cast<int>(value - daysBeforeYear(first));
    int month = 1;
    while (dayOfYear >= daysInMonth(first, month)) {
        dayOfYear -= daysInMonth(first, month);
        ++month;
    }
    return Date(first, month, dayOfYear + 1, InternalDate{});
}
