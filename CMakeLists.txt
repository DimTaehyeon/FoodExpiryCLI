cmake_minimum_required(VERSION 3.16)
project(FoodExpiryCLI LANGUAGES CXX)

add_executable(food_expiry
    src/main.cpp
    src/Application.cpp
    src/Date.cpp
    src/ExpiryChecker.cpp
    src/FoodItem.cpp
    src/InventoryManager.cpp
    src/JsonStorage.cpp
    src/JsonValue.cpp
    src/Shop.cpp
    src/StatisticsManager.cpp
)
target_include_directories(food_expiry PRIVATE include)
set_target_properties(food_expiry PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
if(MSVC)
    target_compile_options(food_expiry PRIVATE /utf-8 /W4)
    set_property(TARGET food_expiry PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(food_expiry PRIVATE -Wall -Wextra -Wpedantic)
endif()
