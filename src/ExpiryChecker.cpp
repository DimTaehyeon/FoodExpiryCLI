#include "ExpiryChecker.h"

ExpiryStatus ExpiryChecker::classify(const FoodItem& item, const Date& today, int warningDays) const {
    const int days = remainingDays(item, today);
    if (days < 0) {
        return ExpiryStatus::EXPIRED;
    }
    if (days == 0) {
        return ExpiryStatus::EXPIRES_TODAY;
    }
    return days <= warningDays ? ExpiryStatus::EXPIRING_SOON : ExpiryStatus::NORMAL;
}

int ExpiryChecker::remainingDays(const FoodItem& item, const Date& today) const {
    return today.daysUntil(item.getExpiryDate());
}

std::string ExpiryChecker::getLabel(ExpiryStatus status) const {
    switch (status) {
    case ExpiryStatus::NORMAL: return "정상";
    case ExpiryStatus::EXPIRING_SOON: return "임박";
    case ExpiryStatus::EXPIRES_TODAY: return "오늘 만료";
    case ExpiryStatus::EXPIRED: return "기한 경과";
    }
    return {};
}
