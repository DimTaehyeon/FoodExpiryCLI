#include "StatisticsManager.h"

#include <map>

std::vector<StatisticsResult> StatisticsManager::calculate(const InventoryManager& inventory,
                                                           const Date& start, const Date& end) const {
    std::map<int, StatisticsResult> totals;
    for (const auto& record : inventory.getRecords()) {
        if (record.date < start || end < record.date) {
            continue;
        }
        auto total = totals.find(record.foodId);
        if (total == totals.end()) {
            const auto* item = inventory.findFood(record.foodId);
            total = totals.emplace(record.foodId, StatisticsResult{
                record.foodId, item->getName(), record.unit, start, end, 0, 0, 0, {}, {}}).first;
        }
        auto& result = total->second;
        switch (record.type) {
        case StockChangeType::INBOUND: result.inboundQuantity += record.quantityChange; break;
        case StockChangeType::CONSUME: result.consumedQuantity -= record.quantityChange; break;
        case StockChangeType::WASTE: result.wastedQuantity -= record.quantityChange; break;
        case StockChangeType::ADJUST: break;
        }
    }

    std::vector<StatisticsResult> results;
    results.reserve(totals.size());
    for (auto& entry : totals) {
        auto& result = entry.second;
        const double outgoing = result.consumedQuantity + result.wastedQuantity;
        if (outgoing > 0) {
            result.consumptionRate = 100 * result.consumedQuantity / outgoing;
            result.wasteRate = 100 * result.wastedQuantity / outgoing;
        }
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<StatisticsResult> StatisticsManager::calculateWeekly(const InventoryManager& inventory,
                                                                 const Date& referenceDate) const {
    const auto monday = referenceDate.startOfWeek();
    return calculate(inventory, monday, monday.addDays(6));
}

std::vector<StatisticsResult> StatisticsManager::calculateMonthly(const InventoryManager& inventory,
                                                                  int year, int month) const {
    const Date first(year, month, 1);
    return calculate(inventory, first, first.endOfMonth());
}
