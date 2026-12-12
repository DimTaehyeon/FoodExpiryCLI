#pragma once

#include <optional>
#include <string>

class Date {
public:
    Date(int year, int month, int day);
    static Date today();
    static std::optional<Date> parse(const std::string& text);
    static bool isValid(int year, int month, int day);

    int getYear() const;
    int getMonth() const;
    int getDay() const;
    std::string toString() const;
    int daysUntil(const Date& target) const;
    Date addDays(int days) const;
    Date startOfWeek() const;
    Date startOfMonth() const;
    Date endOfMonth() const;
    bool operator<(const Date& other) const;
    bool operator==(const Date& other) const;

private:
    struct InternalDate {};
    Date(int year, int month, int day, InternalDate);
    static bool isLeapYear(int year);
    static int daysInMonth(int year, int month);
    long long toSerialDay() const;
    static Date fromSerialDay(long long value);

    int year;
    int month;
    int day;
};
