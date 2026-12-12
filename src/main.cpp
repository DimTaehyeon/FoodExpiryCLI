#include "Application.h"

#include <exception>
#include <iostream>

int main() {
    try {
        Application app;
        return app.run();
    } catch (const std::exception& error) {
        std::cerr << "프로그램 실행 오류: " << error.what() << '\n';
        return 1;
    }
}
