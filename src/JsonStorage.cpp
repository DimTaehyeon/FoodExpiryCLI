#include "JsonStorage.h"
#include "InputRules.h"
#include "JsonValue.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
namespace fs = std::filesystem;
using storage_json::Value;
constexpr int schemaVersion = 1;

const Value::Array& readArray(const Value& value, std::string_view key) {
    if (const auto* array = std::get_if<Value::Array>(&value.at(key).data)) {
        return *array;
    }
    throw std::runtime_error("배열 필드를 확인해 주세요: " + std::string(key));
}

int readInt(const Value& value, std::string_view key, int min = 1, int max = INT_MAX) {
    const auto* integer = std::get_if<std::int64_t>(&value.at(key).data);
    if (integer && *integer >= min && *integer <= max) {
        return static_cast<int>(*integer);
    }
    throw std::runtime_error("정수 필드를 확인해 주세요: " + std::string(key));
}

bool readBool(const Value& value, std::string_view key) {
    if (const auto* result = std::get_if<bool>(&value.at(key).data)) {
        return *result;
    }
    throw std::runtime_error("참·거짓 필드를 확인해 주세요: " + std::string(key));
}

const std::string& readText(const Value& value, std::string_view key, bool allowEmpty = false) {
    const auto* result = std::get_if<std::string>(&value.at(key).data);
    if (result && ((allowEmpty && result->empty()) || input_rules::validText(*result))) {
        return *result;
    }
    throw std::runtime_error("문자열 필드를 확인해 주세요: " + std::string(key));
}

double readNumber(const Value& value, std::string_view key) {
    const auto& data = value.at(key).data;
    if (const auto* real = std::get_if<double>(&data)) {
        return *real;
    }
    if (const auto* integer = std::get_if<std::int64_t>(&data)) {
        return static_cast<double>(*integer);
    }
    throw std::runtime_error("숫자 필드를 확인해 주세요: " + std::string(key));
}

Date readDate(const Value& value, std::string_view key) {
    if (const auto date = Date::parse(readText(value, key))) {
        return *date;
    }
    throw std::runtime_error("날짜 필드를 확인해 주세요: " + std::string(key));
}

std::string changeName(StockChangeType type) {
    switch (type) {
    case StockChangeType::INBOUND: return "INBOUND";
    case StockChangeType::CONSUME: return "CONSUME";
    case StockChangeType::WASTE: return "WASTE";
    case StockChangeType::ADJUST: return "ADJUST";
    }
    throw std::runtime_error("알 수 없는 재고 변동 종류입니다.");
}

StockChangeType readChange(const std::string& name) {
    for (auto type : {StockChangeType::INBOUND, StockChangeType::CONSUME,
                      StockChangeType::WASTE, StockChangeType::ADJUST}) {
        if (changeName(type) == name) {
            return type;
        }
    }
    throw std::runtime_error("알 수 없는 재고 변동 종류입니다: " + name);
}

FoodItem readFood(const Value& value) {
    return {readInt(value, "id"), readText(value, "name"), readText(value, "category"),
            readNumber(value, "quantity"), readText(value, "unit"), readDate(value, "receivedDate"),
            readDate(value, "expiryDate"), readText(value, "location"), readBool(value, "archived")};
}

StockRecord readRecord(const Value& value) {
    return {readInt(value, "id"), readInt(value, "foodId"), readText(value, "foodName"),
            readText(value, "category"), readText(value, "unit"), readChange(readText(value, "type")),
            readNumber(value, "quantityChange"), readNumber(value, "beforeQuantity"),
            readNumber(value, "afterQuantity"), readDate(value, "date"), readText(value, "memo", true)};
}

void checkRecord(const StockRecord& record, const FoodItem& item, const double* previous) {
    using input_rules::quantityTicks;
    using input_rules::validQuantity;
    const auto& unit = record.unit;
    const auto type = record.type;
    const auto change = record.quantityChange;
    const bool inbound = type == StockChangeType::INBOUND;
    const bool outgoing = type == StockChangeType::CONSUME || type == StockChangeType::WASTE;
    const bool requiresReason = type == StockChangeType::WASTE || type == StockChangeType::ADJUST;
    if (unit != item.getUnit() || !validQuantity(record.beforeQuantity, unit, true) ||
        !validQuantity(record.afterQuantity, unit, true) || !validQuantity(std::abs(change), unit, false) ||
        (inbound && (previous || record.beforeQuantity != 0 || change <= 0 || !(record.date == item.getReceivedDate()))) ||
        (!inbound && (!previous || record.beforeQuantity != *previous || record.date < item.getReceivedDate())) ||
        (outgoing && change >= 0) || (requiresReason && !input_rules::validText(record.memo)) ||
        quantityTicks(record.beforeQuantity) + quantityTicks(change) != quantityTicks(record.afterQuantity)) {
        throw std::runtime_error("재고 이력이 일치하지 않습니다. 이력 ID: " + std::to_string(record.id));
    }
}

void replaceFile(const fs::path& temporary, const fs::path& destination) {
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        throw std::runtime_error("기존 파일을 교체할 수 없습니다 (Windows 오류 "
                                 + std::to_string(GetLastError()) + ").");
    }
#else
    fs::rename(temporary, destination);
#endif
}
}

JsonStorage::JsonStorage(const std::string& directory) : dataDirectory(directory) {}

bool JsonStorage::initialize(std::string& error) const {
    try {
        const auto directory = fs::u8path(dataDirectory);
        fs::create_directories(directory);
        if (!fs::is_directory(directory)) {
            throw std::runtime_error("저장 경로가 폴더가 아닙니다.");
        }
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = "저장 폴더를 준비할 수 없습니다. " + std::string(exception.what());
        return false;
    }
}

std::vector<std::pair<int, std::string>> JsonStorage::listShops(std::string& error) const {
    std::vector<std::pair<int, std::string>> result;
    error.clear();
    try {
        for (const int id : shopIds()) {
            std::string shopError;
            if (const auto shop = loadShop(id, shopError)) {
                result.emplace_back(id, shop->getName());
            } else {
                if (!error.empty()) {
                    error += '\n';
                }
                error += "업장 #" + std::to_string(id) + "의 파일을 읽을 수 없습니다. " + shopError;
            }
        }
    } catch (const std::exception& exception) {
        error = "업장 목록을 읽을 수 없습니다. " + std::string(exception.what());
    }
    return result;
}

std::optional<Shop> JsonStorage::createShop(const std::string& name, std::string& error) const {
    const auto id = allocateShopId(error);
    if (!id) {
        return std::nullopt;
    }
    try {
        Shop shop(*id, name);
        if (saveShop(shop, error)) {
            return shop;
        }
    } catch (const std::exception& exception) {
        error = exception.what();
    }
    return std::nullopt;
}

std::optional<Shop> JsonStorage::loadShop(int id, std::string& error) const {
    try {
        const auto path = fs::u8path(getFilePath(id));
        if (id <= 0 || !fs::is_regular_file(path)) {
            throw std::runtime_error("업장 데이터 파일이 없습니다.");
        }
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error("파일을 열 수 없습니다.");
        }
        std::ostringstream content;
        content << input.rdbuf();
        if (input.bad()) {
            throw std::runtime_error("파일을 끝까지 읽을 수 없습니다.");
        }
        auto shop = deserialize(content.str(), error);
        if (shop && shop->getId() != id) {
            throw std::runtime_error("파일 이름의 ID와 데이터의 업장 ID가 다릅니다.");
        }
        return shop;
    } catch (const std::exception& exception) {
        error = exception.what();
        return std::nullopt;
    }
}

bool JsonStorage::saveShop(const Shop& shop, std::string& error) const {
    const auto destination = fs::u8path(getFilePath(shop.getId()));
    auto temporary = destination;
    temporary += ".tmp";
    bool wroteTemporary = false;
    try {
        const auto content = serialize(shop);
        if (fs::is_symlink(fs::symlink_status(temporary))) {
            throw std::runtime_error("임시 저장 경로를 사용할 수 없습니다.");
        }
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            throw std::runtime_error("임시 파일을 열 수 없습니다.");
        }
        wroteTemporary = true;
        output << content;
        output.close();
        if (!output) {
            throw std::runtime_error("임시 파일 쓰기를 완료할 수 없습니다.");
        }
        replaceFile(temporary, destination);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        if (wroteTemporary) {
            std::error_code ignored;
            fs::remove(temporary, ignored);
        }
        error = exception.what();
        return false;
    }
}

std::vector<int> JsonStorage::shopIds() const {
    std::vector<int> ids;
    constexpr std::string_view prefix = "shop_";
    constexpr std::string_view suffix = ".json";
    for (const auto& entry : fs::directory_iterator(fs::u8path(dataDirectory))) {
        const auto name = entry.path().filename().u8string();
        if (name.size() <= prefix.size() + suffix.size() || name.compare(0, prefix.size(), prefix) != 0 ||
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
            continue;
        }
        int id = 0;
        const auto* start = name.data() + prefix.size();
        const auto* end = name.data() + name.size() - suffix.size();
        const auto result = std::from_chars(start, end, id);
        if (*start != '0' && result.ec == std::errc{} && result.ptr == end && id > 0) {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::string JsonStorage::getFilePath(int id) const {
    return (fs::u8path(dataDirectory) / ("shop_" + std::to_string(id) + ".json")).u8string();
}

std::optional<int> JsonStorage::allocateShopId(std::string& error) const {
    try {
        const auto ids = shopIds();
        const int highest = ids.empty() ? 0 : ids.back();
        if (highest >= INT_MAX - 1) {
            throw std::runtime_error("업장 ID의 상한에 도달했습니다.");
        }
        error.clear();
        return highest + 1;
    } catch (const std::exception& exception) {
        error = exception.what();
        return std::nullopt;
    }
}

std::string JsonStorage::serialize(const Shop& shop) const {
    const auto& inventory = shop.getInventory();
    Value::Array items;
    Value::Array records;
    for (const auto& entry : inventory.items) {
        const auto& item = entry.second;
        items.emplace_back(Value::Object{
            {"id", item.getId()}, {"name", item.getName()}, {"category", item.getCategory()},
            {"quantity", item.getQuantity()}, {"unit", item.getUnit()}, {"location", item.getLocation()},
            {"receivedDate", item.getReceivedDate().toString()}, {"expiryDate", item.getExpiryDate().toString()},
            {"archived", item.isArchived()}
        });
    }
    for (const auto& record : inventory.getRecords()) {
        records.emplace_back(Value::Object{
            {"id", record.id}, {"foodId", record.foodId}, {"foodName", record.foodName},
            {"category", record.category}, {"unit", record.unit}, {"type", changeName(record.type)},
            {"quantityChange", record.quantityChange}, {"beforeQuantity", record.beforeQuantity},
            {"afterQuantity", record.afterQuantity}, {"date", record.date.toString()}, {"memo", record.memo}
        });
    }
    return storage_json::stringify(Value::Object{
        {"schemaVersion", schemaVersion},
        {"shop", Value::Object{{"id", shop.getId()}, {"name", shop.getName()}}},
        {"settings", Value::Object{{"expiryWarningDays", shop.getSettings().expiryWarningDays}}},
        {"nextFoodId", inventory.nextFoodId}, {"nextRecordId", inventory.nextRecordId},
        {"items", std::move(items)}, {"records", std::move(records)}
    });
}

std::optional<Shop> JsonStorage::deserialize(const std::string& text, std::string& error) const {
    try {
        const auto data = storage_json::parse(text);
        if (readInt(data, "schemaVersion") != schemaVersion) {
            throw std::runtime_error("지원하지 않는 JSON 형식 버전입니다.");
        }
        const auto& shopInfo = data.at("shop");
        Shop shop(readInt(shopInfo, "id"), readText(shopInfo, "name"));
        shop.setExpiryWarningDays(readInt(data.at("settings"), "expiryWarningDays", 0, 365), error);
        auto& inventory = shop.getInventory();
        inventory.nextFoodId = readInt(data, "nextFoodId");
        inventory.nextRecordId = readInt(data, "nextRecordId");

        for (const auto& value : readArray(data, "items")) {
            auto item = readFood(value);
            const int id = item.getId();
            if (id >= inventory.nextFoodId || !inventory.items.emplace(id, std::move(item)).second) {
                throw std::runtime_error("식자재 ID가 중복되거나 다음 ID가 올바르지 않습니다.");
            }
        }
        for (const auto& value : readArray(data, "records")) {
            inventory.records.push_back(readRecord(value));
        }
        std::sort(inventory.records.begin(), inventory.records.end(),
                  [](const StockRecord& left, const StockRecord& right) { return left.id < right.id; });

        int previousId = 0;
        std::map<int, double> balances;
        for (const auto& record : inventory.records) {
            const auto* item = inventory.findFood(record.foodId);
            if (!item || record.id == previousId || record.id >= inventory.nextRecordId) {
                throw std::runtime_error("이력 ID, 다음 이력 ID 또는 식자재 참조가 올바르지 않습니다.");
            }
            const auto previous = balances.find(record.foodId);
            checkRecord(record, *item, previous == balances.end() ? nullptr : &previous->second);
            balances.insert_or_assign(record.foodId, record.afterQuantity);
            previousId = record.id;
        }
        for (const auto& entry : inventory.items) {
            const auto balance = balances.find(entry.first);
            if (balance == balances.end() || balance->second != entry.second.getQuantity()) {
                throw std::runtime_error("마지막 이력의 수량과 현재 재고가 다릅니다. 식자재 ID: "
                                         + std::to_string(entry.first));
            }
        }
        error.clear();
        return shop;
    } catch (const std::exception& exception) {
        error = exception.what();
        return std::nullopt;
    }
}
