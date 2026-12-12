#pragma once

#include "Shop.h"

#include <utility>

class JsonStorage {
public:
    explicit JsonStorage(const std::string& directory = "data");
    bool initialize(std::string& error) const;
    std::vector<std::pair<int, std::string>> listShops(std::string& error) const;
    std::optional<Shop> createShop(const std::string& name, std::string& error) const;
    std::optional<Shop> loadShop(int id, std::string& error) const;
    bool saveShop(const Shop& shop, std::string& error) const;

private:
    std::vector<int> shopIds() const;
    std::string getFilePath(int id) const;
    std::optional<int> allocateShopId(std::string& error) const;
    std::string serialize(const Shop& shop) const;
    std::optional<Shop> deserialize(const std::string& text, std::string& error) const;

    std::string dataDirectory;
};
