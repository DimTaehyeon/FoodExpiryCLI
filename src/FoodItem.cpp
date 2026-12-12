#include "FoodItem.h"
#include "InputRules.h"

#include <stdexcept>

FoodItem::FoodItem(int id, const std::string& name, const std::string& category,
                   double quantity, const std::string& unit, const Date& receivedDate,
                   const Date& expiryDate, const std::string& location, bool archived)
    : id(id), quantity(quantity), unit(unit), receivedDate(receivedDate),
      expiryDate(expiryDate), archived(archived) {
    if (id <= 0) {
        throw std::invalid_argument("식자재 ID가 올바르지 않습니다.");
    }
    if (!Date::isValid(receivedDate.getYear(), receivedDate.getMonth(), receivedDate.getDay())) {
        throw std::invalid_argument("입고일의 연도를 확인해 주세요.");
    }
    if (!input_rules::validQuantity(quantity, unit, true) || (archived && quantity != 0)) {
        throw std::invalid_argument("식자재의 단위 또는 수량이 올바르지 않습니다.");
    }
    updateInfo(name, category, expiryDate, location);
}

int FoodItem::getId() const { return id; }
const std::string& FoodItem::getName() const { return name; }
const std::string& FoodItem::getCategory() const { return category; }
double FoodItem::getQuantity() const { return quantity; }
const std::string& FoodItem::getUnit() const { return unit; }
const Date& FoodItem::getReceivedDate() const { return receivedDate; }
const Date& FoodItem::getExpiryDate() const { return expiryDate; }
const std::string& FoodItem::getLocation() const { return location; }
bool FoodItem::isArchived() const { return archived; }
bool FoodItem::hasStock() const { return quantity > 0; }

void FoodItem::setQuantity(double newQuantity) { quantity = newQuantity; }
void FoodItem::setArchived(bool value) { archived = value; }

void FoodItem::updateInfo(const std::string& newName, const std::string& newCategory,
                          const Date& newExpiryDate, const std::string& newLocation) {
    if (!Date::isValid(newExpiryDate.getYear(), newExpiryDate.getMonth(), newExpiryDate.getDay())) {
        throw std::invalid_argument("유통기한의 연도를 확인해 주세요.");
    }
    if (newExpiryDate < receivedDate) {
        throw std::invalid_argument("유통기한은 입고일과 같거나 이후여야 합니다.");
    }
    auto cleanName = input_rules::trim(newName);
    auto cleanCategory = input_rules::trim(newCategory);
    auto cleanLocation = input_rules::trim(newLocation);
    if (!input_rules::validText(cleanName) || !input_rules::validText(cleanCategory) ||
        !input_rules::validText(cleanLocation)) {
        throw std::invalid_argument("품목명, 분류, 보관 위치를 확인해 주세요.");
    }
    name.swap(cleanName);
    category.swap(cleanCategory);
    location.swap(cleanLocation);
    expiryDate = newExpiryDate;
}
