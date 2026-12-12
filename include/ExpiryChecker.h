#pragma once

#include "FoodItem.h"
#include "Types.h"

class ExpiryChecker {
public:
    ExpiryStatus classify(const FoodItem& item, const Date& today, int warningDays) const;
    int remainingDays(const FoodItem& item, const Date& today) const;
    std::string getLabel(ExpiryStatus status) const;
};
