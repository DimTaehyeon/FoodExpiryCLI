#include "InventoryManager.h"
#include "InputRules.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace {
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
}

int InventoryManager::registerFood(const std::string& name, const std::string& category,
                                   double quantity, const std::string& unit,
                                   const Date& receivedDate, const Date& expiryDate,
                                   const std::string& location, std::string& error) {
    if (!validateQuantity(quantity, unit, false, error)) {
        return -1;
    }
    if (Date::today() < receivedDate) {
        error = "입고일은 오늘과 같거나 이전이어야 합니다.";
        return -1;
    }
    if (nextFoodId == std::numeric_limits<int>::max() || nextRecordId == std::numeric_limits<int>::max()) {
        error = "식자재 또는 이력 ID의 상한에 도달했습니다.";
        return -1;
    }
    try {
        FoodItem item(nextFoodId, name, category, quantity, unit, receivedDate, expiryDate, location);
        StockRecord record{nextRecordId, nextFoodId, item.getName(), item.getCategory(), unit,
                           StockChangeType::INBOUND, quantity, 0, quantity, receivedDate, {}};
        const auto inserted = items.emplace(nextFoodId, std::move(item));
        try {
            records.push_back(std::move(record));
        } catch (...) {
            items.erase(inserted.first);
            throw;
        }
    } catch (const std::invalid_argument& exception) {
        error = exception.what();
        return -1;
    }
    ++nextRecordId;
    error.clear();
    return nextFoodId++;
}

const FoodItem* InventoryManager::findFood(int id) const {
    const auto found = items.find(id);
    return found == items.end() ? nullptr : &found->second;
}

FoodItem* InventoryManager::findActiveFood(int id, std::string& error) {
    const auto found = items.find(id);
    if (found == items.end()) {
        error = "해당 ID의 식자재가 없습니다.";
        return nullptr;
    }
    if (found->second.isArchived()) {
        error = "이미 보관 처리된 식자재입니다.";
        return nullptr;
    }
    return &found->second;
}

bool InventoryManager::consume(int id, double quantity, std::string& error) {
    auto* item = findActiveFood(id, error);
    if (!item) {
        return false;
    }
    return validateQuantity(quantity, item->getUnit(), false, error) &&
           applyChange(*item, StockChangeType::CONSUME, -quantity, {}, error);
}

bool InventoryManager::discard(int id, double quantity, const std::string& reason, std::string& error) {
    auto* item = findActiveFood(id, error);
    if (!item) {
        return false;
    }
    return validateQuantity(quantity, item->getUnit(), false, error) &&
           applyChange(*item, StockChangeType::WASTE, -quantity, input_rules::trim(reason), error);
}

bool InventoryManager::adjustQuantity(int id, double actualQuantity, const std::string& reason,
                                      std::string& error) {
    auto* item = findActiveFood(id, error);
    if (!item || !validateQuantity(actualQuantity, item->getUnit(), true, error)) {
        return false;
    }
    const auto change = input_rules::quantityTicks(actualQuantity) - input_rules::quantityTicks(item->getQuantity());
    return applyChange(*item, StockChangeType::ADJUST, input_rules::fromTicks(change),
                       input_rules::trim(reason), error);
}

bool InventoryManager::updateFood(int id, const std::string& name, const std::string& category,
                                  const Date& expiryDate, const std::string& location,
                                  std::string& error) {
    auto* item = findActiveFood(id, error);
    if (!item) {
        return false;
    }
    try {
        item->updateInfo(name, category, expiryDate, location);
    } catch (const std::invalid_argument& exception) {
        return fail(error, exception.what());
    }
    error.clear();
    return true;
}

bool InventoryManager::archiveFood(int id, std::string& error) {
    auto* item = findActiveFood(id, error);
    if (!item) {
        return false;
    }
    if (item->hasStock()) {
        return fail(error, "재고가 0인 식자재만 보관할 수 있습니다.");
    }
    item->setArchived(true);
    error.clear();
    return true;
}

std::vector<FoodItem> InventoryManager::getItems(bool includeArchived) const {
    std::vector<FoodItem> result;
    for (const auto& entry : items) {
        if (includeArchived || !entry.second.isArchived()) {
            result.push_back(entry.second);
        }
    }
    return result;
}

std::vector<FoodItem> InventoryManager::searchByName(const std::string& keyword) const {
    auto result = getItems();
    result.erase(std::remove_if(result.begin(), result.end(), [&keyword](const FoodItem& item) {
        return item.getName().find(keyword) == std::string::npos;
    }), result.end());
    return result;
}

std::vector<FoodItem> InventoryManager::filterByCategory(const std::string& category) const {
    auto result = getItems();
    result.erase(std::remove_if(result.begin(), result.end(), [&category](const FoodItem& item) {
        return item.getCategory() != category;
    }), result.end());
    return result;
}

std::vector<FoodItem> InventoryManager::filterByLocation(const std::string& location) const {
    auto result = getItems();
    result.erase(std::remove_if(result.begin(), result.end(), [&location](const FoodItem& item) {
        return item.getLocation() != location;
    }), result.end());
    return result;
}

const std::vector<StockRecord>& InventoryManager::getRecords() const { return records; }

std::vector<StockRecord> InventoryManager::getRecordsByFoodId(int id) const {
    std::vector<StockRecord> result;
    for (const auto& record : records) {
        if (record.foodId == id) {
            result.push_back(record);
        }
    }
    return result;
}

bool InventoryManager::applyChange(FoodItem& item, StockChangeType type, double change,
                                   const std::string& memo, std::string& error) {
    if ((type == StockChangeType::WASTE || type == StockChangeType::ADJUST) && !input_rules::validText(memo)) {
        return fail(error, "폐기 또는 정정 사유를 입력해 주세요.");
    }
    if (change == 0) {
        error.clear();
        return true;
    }
    const auto today = Date::today();
    if (today < item.getReceivedDate()) {
        return fail(error, "PC의 날짜가 입고일보다 이릅니다.");
    }
    if (type == StockChangeType::CONSUME && item.getExpiryDate() < today) {
        return fail(error, "유통기한이 지난 식자재는 소진 처리할 수 없습니다.");
    }
    const auto after = input_rules::quantityTicks(item.getQuantity()) + input_rules::quantityTicks(change);
    if (after < 0) {
        return fail(error, "처리 수량이 현재 재고를 초과합니다.");
    }
    if (nextRecordId == std::numeric_limits<int>::max()) {
        return fail(error, "재고 이력 ID의 상한에 도달했습니다.");
    }
    const auto afterQuantity = input_rules::fromTicks(after);
    records.push_back({nextRecordId, item.getId(), item.getName(), item.getCategory(), item.getUnit(),
                       type, change, item.getQuantity(), afterQuantity, today, memo});
    item.setQuantity(afterQuantity);
    ++nextRecordId;
    error.clear();
    return true;
}

bool InventoryManager::validateQuantity(double quantity, const std::string& unit, bool allowZero,
                                        std::string& error) const {
    if (!input_rules::validQuantity(quantity, unit, allowZero)) {
        return fail(error, "수량과 단위를 확인해 주세요. 개·팩·병은 정수, kg·L는 소수 셋째 자리까지 입력할 수 있습니다.");
    }
    error.clear();
    return true;
}
