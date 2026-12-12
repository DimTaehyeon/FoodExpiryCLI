#pragma once

#include "InventoryManager.h"

class StatisticsManager {
public:
    std::vector<StatisticsResult> calculate(const InventoryManager& inventory,
                                            const Date& start, const Date& end) const;
    std::vector<StatisticsResult> calculateWeekly(const InventoryManager& inventory,
                                                  const Date& referenceDate) const;
    std::vector<StatisticsResult> calculateMonthly(const InventoryManager& inventory,
                                                   int year, int month) const;
};
