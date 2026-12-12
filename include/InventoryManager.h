#pragma once

#include "FoodItem.h"
#include "Types.h"

#include <map>
#include <vector>

class InventoryManager {
public:
    InventoryManager() = default;
    int registerFood(const std::string& name, const std::string& category,
                     double quantity, const std::string& unit, const Date& receivedDate,
                     const Date& expiryDate, const std::string& location, std::string& error);
    const FoodItem* findFood(int id) const;
    bool consume(int id, double quantity, std::string& error);
    bool discard(int id, double quantity, const std::string& reason, std::string& error);
    bool adjustQuantity(int id, double actualQuantity, const std::string& reason, std::string& error);
    bool updateFood(int id, const std::string& name, const std::string& category,
                    const Date& expiryDate, const std::string& location, std::string& error);
    bool archiveFood(int id, std::string& error);
    std::vector<FoodItem> getItems(bool includeArchived = false) const;
    std::vector<FoodItem> searchByName(const std::string& keyword) const;
    std::vector<FoodItem> filterByCategory(const std::string& category) const;
    std::vector<FoodItem> filterByLocation(const std::string& location) const;
    const std::vector<StockRecord>& getRecords() const;
    std::vector<StockRecord> getRecordsByFoodId(int id) const;

private:
    friend class JsonStorage;
    FoodItem* findActiveFood(int id, std::string& error);
    bool applyChange(FoodItem& item, StockChangeType type, double change,
                     const std::string& memo, std::string& error);
    bool validateQuantity(double quantity, const std::string& unit, bool allowZero,
                          std::string& error) const;

    std::map<int, FoodItem> items;
    std::vector<StockRecord> records;
    int nextFoodId = 1;
    int nextRecordId = 1;
};
