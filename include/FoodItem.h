#pragma once

#include "Date.h"

class FoodItem {
public:
    FoodItem(int id, const std::string& name, const std::string& category,
             double quantity, const std::string& unit, const Date& receivedDate,
             const Date& expiryDate, const std::string& location, bool archived = false);

    int getId() const;
    const std::string& getName() const;
    const std::string& getCategory() const;
    double getQuantity() const;
    const std::string& getUnit() const;
    const Date& getReceivedDate() const;
    const Date& getExpiryDate() const;
    const std::string& getLocation() const;
    bool isArchived() const;
    bool hasStock() const;

private:
    friend class InventoryManager;
    void setQuantity(double quantity);
    void updateInfo(const std::string& name, const std::string& category,
                    const Date& expiryDate, const std::string& location);
    void setArchived(bool archived);

    int id;
    std::string name;
    std::string category;
    double quantity;
    std::string unit;
    Date receivedDate;
    Date expiryDate;
    std::string location;
    bool archived;
};
