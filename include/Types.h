#pragma once

#include "Date.h"

#include <optional>
#include <string>

enum class StockChangeType { INBOUND, CONSUME, WASTE, ADJUST };
enum class ExpiryStatus { NORMAL, EXPIRING_SOON, EXPIRES_TODAY, EXPIRED };

struct ShopSettings {
    int expiryWarningDays = 3;
};

struct StockRecord {
    int id;
    int foodId;
    std::string foodName;
    std::string category;
    std::string unit;
    StockChangeType type;
    double quantityChange;
    double beforeQuantity;
    double afterQuantity;
    Date date;
    std::string memo;
};

struct StatisticsResult {
    int foodId;
    std::string foodName;
    std::string unit;
    Date startDate;
    Date endDate;
    double inboundQuantity = 0;
    double consumedQuantity = 0;
    double wastedQuantity = 0;
    std::optional<double> consumptionRate;
    std::optional<double> wasteRate;
};
