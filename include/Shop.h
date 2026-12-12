#pragma once

#include "InventoryManager.h"

class Shop {
public:
    Shop(int id, const std::string& name);
    int getId() const;
    const std::string& getName() const;
    bool rename(const std::string& name, std::string& error);
    bool setExpiryWarningDays(int days, std::string& error);
    const ShopSettings& getSettings() const;
    InventoryManager& getInventory();
    const InventoryManager& getInventory() const;

private:
    friend class JsonStorage;
    int id;
    std::string name;
    ShopSettings settings;
    InventoryManager inventory;
};
