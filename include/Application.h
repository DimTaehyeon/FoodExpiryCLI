#pragma once

#include "ExpiryChecker.h"
#include "JsonStorage.h"
#include "StatisticsManager.h"

#include <sstream>
#include <string_view>

class Application {
public:
    Application() = default;
    int run();

private:
    void showStartMenu();
    void createShop();
    void selectShop();
    void showShopMenu();
    void showDashboard();
    void showInventory();
    void showFoodDetail();
    void registerFood();
    void changeStock(StockChangeType type);
    void editFood();
    void archiveFood();
    void searchFood();
    void showStatistics();
    void changeSettings();

    void finishChange(bool success, const std::string& error, const std::string& message);
    bool saveCurrentShop();
    void resolveUnsavedChanges();
    bool leaveCurrentShop();

    void beginScreen(const std::string& title);
    void renderScreen(std::string_view prompt = {}, std::string_view error = {}, std::string_view extra = {});
    void notify(const std::string& message);
    void addField(std::string_view name, std::string_view value);
    void showResult();
    std::vector<std::string> makePages(std::string_view content) const;
    std::string readPaged(const std::string& prompt, const std::vector<std::string>& pages,
                          std::size_t& page, bool allowEmpty, std::string error = {});

    void printFoodList(std::ostream& output, std::vector<FoodItem> items) const;
    void printStatistics(std::ostream& output, const std::vector<StatisticsResult>& results) const;
    std::string makeBar(double percent, int width = 20) const;
    std::string statusLabel(ExpiryStatus status) const;
    const FoodItem* selectFood(bool includeArchived = false);
    int readInt(const std::string& prompt, int min, int max, std::string_view options = {});
    double readQuantity(const std::string& prompt, const std::string& unit, bool allowZero);
    std::string readText(const std::string& prompt, bool allowEmpty = false,
                         std::string error = {}, std::string_view extra = {});
    Date readDate(const std::string& prompt, std::optional<Date> defaultValue = {}, std::string error = {});
    std::string readUnit();
    std::string readCategory(bool retainCurrent = false);
    bool confirm(const std::string& message);

    JsonStorage storage;
    std::optional<Shop> currentShop;
    ExpiryChecker expiryChecker;
    StatisticsManager statisticsManager;
    bool running = true;
    bool hasUnsavedChanges = false;
    bool useColor = false;
    bool useScreen = false;
    std::string screenTitle;
    std::ostringstream screenBody;
    std::vector<std::pair<std::string_view, std::string>> formFields;
    std::string notice;
    std::size_t printedBodySize = 0;
};
