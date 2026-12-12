#include "Shop.h"
#include "InputRules.h"

#include <stdexcept>

Shop::Shop(int id, const std::string& name) : id(id) {
    if (id <= 0) {
        throw std::invalid_argument("업장 ID가 올바르지 않습니다.");
    }
    std::string error;
    if (!rename(name, error)) {
        throw std::invalid_argument(error);
    }
}

int Shop::getId() const { return id; }
const std::string& Shop::getName() const { return name; }
const ShopSettings& Shop::getSettings() const { return settings; }
InventoryManager& Shop::getInventory() { return inventory; }
const InventoryManager& Shop::getInventory() const { return inventory; }

bool Shop::rename(const std::string& newName, std::string& error) {
    auto text = input_rules::trim(newName);
    if (!input_rules::validText(text)) {
        error = "업장 이름을 확인해 주세요.";
        return false;
    }
    name.swap(text);
    error.clear();
    return true;
}

bool Shop::setExpiryWarningDays(int days, std::string& error) {
    if (days < 0 || days > 365) {
        error = "임박 기준은 0~365일이어야 합니다.";
        return false;
    }
    settings.expiryWarningDays = days;
    error.clear();
    return true;
}
