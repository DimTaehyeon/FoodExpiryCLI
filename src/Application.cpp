#include "Application.h"
#include "InputRules.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace {
struct EndOfInput {};

struct TerminalSize {
    int columns = 80;
    int rows = 24;
};

TerminalSize terminalSize() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        return {info.srWindow.Right - info.srWindow.Left + 1, info.srWindow.Bottom - info.srWindow.Top + 1};
    }
#else
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col && size.ws_row) {
        return {size.ws_col, size.ws_row};
    }
#endif
    return {};
}

constexpr std::string_view categories[] = {
    "채소", "과일", "육류", "수산물", "유제품", "가공식품", "조미료", "기타"
};

class ConsoleOutput {
public:
    ConsoleOutput() {
#ifdef _WIN32
        if (!GetConsoleMode(output, &originalMode)) {
            return;
        }
        originalCodePage = GetConsoleOutputCP();
        SetConsoleOutputCP(CP_UTF8);
        ansi = SetConsoleMode(output, originalMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
        DWORD inputMode = 0;
        fullScreen = ansi && GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &inputMode);
        color = ansi && GetEnvironmentVariableW(L"NO_COLOR", nullptr, 0) == 0;
#else
        const auto* term = std::getenv("TERM");
        const bool ansi = isatty(STDOUT_FILENO) && term && std::string_view(term) != "dumb";
        fullScreen = ansi && isatty(STDIN_FILENO);
        color = ansi && !std::getenv("NO_COLOR");
#endif
    }

    ~ConsoleOutput() {
        leaveScreen();
        std::cout.flush();
        std::cerr.flush();
#ifdef _WIN32
        if (ansi) {
            SetConsoleMode(output, originalMode);
        }
        if (originalCodePage != 0) {
            SetConsoleOutputCP(originalCodePage);
        }
#endif
    }

    bool enterScreen() {
        if (fullScreen) {
            std::cout << "\x1b[?1049h" << std::flush;
            active = true;
        }
        return active;
    }

    void leaveScreen() {
        if (active) {
            std::cout << "\x1b[?1049l" << std::flush;
            active = false;
        }
    }

    bool hasColor() const { return color; }

private:
#ifdef _WIN32
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD originalMode = 0;
    UINT originalCodePage = 0;
    bool ansi = false;
#endif
    bool color = false;
    bool fullScreen = false;
    bool active = false;
};

std::string readLine() {
#ifdef _WIN32
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(input, &mode)) {
        std::wstring line;
        wchar_t buffer[256];
        DWORD count = 0;
        do {
            if (!ReadConsoleW(input, buffer, 256, &count, nullptr) || count == 0 || buffer[0] == L'\x1a') {
                throw EndOfInput{};
            }
            line.append(buffer, count);
        } while (line.back() != L'\n');
        const auto length = static_cast<int>(line.size());
        const auto bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, line.data(), length,
                                               nullptr, 0, nullptr, nullptr);
        if (bytes == 0) {
            return "\x01";
        }
        std::string utf8(bytes, '\0');
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, line.data(), length,
                            utf8.data(), bytes, nullptr, nullptr);
        return utf8;
    }
#endif
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw EndOfInput{};
    }
    return line;
}

constexpr std::string_view digits = "0123456789";

std::optional<int> parseInt(std::string_view text, int min, int max) {
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec == std::errc{} && result.ptr == text.data() + text.size() && min <= value && value <= max) {
        return value;
    }
    return {};
}

std::string formatQuantity(double quantity) {
    std::ostringstream formatted;
    formatted.imbue(std::locale::classic());
    formatted << std::fixed << std::setprecision(3) << quantity;
    auto value = formatted.str();
    value.erase(value.find_last_not_of('0') + 1);
    if (value.back() == '.') {
        value.pop_back();
    }
    return value;
}

std::string formatPercent(double percent) {
    std::ostringstream formatted;
    formatted.imbue(std::locale::classic());
    formatted << std::fixed << std::setprecision(1) << percent << '%';
    return formatted.str();
}

std::string_view stockLabel(StockChangeType type) {
    switch (type) {
    case StockChangeType::INBOUND: return "입고";
    case StockChangeType::CONSUME: return "소진";
    case StockChangeType::WASTE: return "폐기";
    case StockChangeType::ADJUST: return "정정";
    }
    return {};
}

std::size_t nextCellWidth(std::string_view text, std::size_t& index) {
    if (text.substr(index, 2) == "\x1b[") {
        const auto end = text.find('m', index + 2);
        if (end != std::string_view::npos) {
            index = end + 1;
            return 0;
        }
    }
    const unsigned code = input_rules::readUtf8CodePoint(text, index);
    if ((code >= 0x0300 && code <= 0x036f) || code == 0x200d || code == 0xfe0f) {
        return 0;
    }
    const bool wide = (code >= 0x1100 && code <= 0x115f) || (code >= 0x2e80 && code <= 0xa4cf) ||
                      (code >= 0xac00 && code <= 0xd7a3) || (code >= 0xf900 && code <= 0xfaff) ||
                      (code >= 0xff01 && code <= 0xff60) || (code >= 0x1f300 && code <= 0x1faff) ||
                      (code >= 0x20000 && code <= 0x3fffd);
    return wide ? 2 : 1;
}

std::size_t displayWidth(std::string_view text) {
    std::size_t width = 0;
    for (std::size_t index = 0; index < text.size();) {
        width += nextCellWidth(text, index);
    }
    return width;
}

struct PanelSize {
    std::size_t margin;
    std::size_t padding;
    std::size_t contentWidth;
};

PanelSize panelSize(int columns) {
    const std::size_t margin = columns >= 76 ? 2 : 0;
    const std::size_t padding = columns >= 64 ? 2 : 1;
    const auto width = static_cast<std::size_t>(std::clamp(columns - static_cast<int>(margin) - 1, 6, 96));
    return {margin, padding, width - 2 * padding - 2};
}

std::size_t screenWidth() {
    return panelSize(terminalSize().columns).contentWidth;
}

std::vector<std::string_view> panelLines(std::string_view text, std::size_t maxWidth) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const auto line = text.substr(0, newline);
        std::size_t start = 0;
        std::size_t width = 0;
        for (std::size_t index = 0; index < line.size();) {
            const auto cell = index;
            const auto columns = nextCellWidth(line, index);
            if (width && width + columns > maxWidth) {
                lines.push_back(line.substr(start, cell - start));
                start = cell;
                width = 0;
            }
            width += columns;
        }
        lines.push_back(line.substr(start));
        text.remove_prefix(newline == std::string_view::npos ? line.size() : newline + 1);
    }
    return lines;
}

std::string fitLine(std::string_view text, std::size_t width) {
    if (displayWidth(text) <= width) {
        return std::string(text);
    }
    constexpr std::string_view ellipsis = "...";
    if (width <= ellipsis.size()) {
        return std::string(ellipsis.substr(0, width));
    }
    const auto lines = panelLines(text, width - ellipsis.size());
    return std::string(lines.front()) + std::string(ellipsis);
}

constexpr std::size_t fieldLabelWidth = 12;
constexpr std::size_t fieldValueColumn = fieldLabelWidth + 4;

void writeField(std::ostream& output, std::string_view marker, std::string_view name, std::string_view value) {
    const auto width = displayWidth(name);
    output << marker << name << std::string(width < fieldLabelWidth ? fieldLabelWidth - width : 0, ' ')
           << "  " << value << '\n';
}

using MenuChoice = std::pair<int, std::string>;

std::string menuGrid(const std::vector<MenuChoice>& choices, std::size_t maxColumns,
                     std::string_view back = {}) {
    std::size_t numberWidth = 1;
    for (const auto& choice : choices) {
        numberWidth = std::max(numberWidth, std::to_string(choice.first).size());
    }
    const auto cell = [numberWidth](int number, std::string_view label) {
        const auto key = std::to_string(number);
        return std::string(numberWidth - key.size(), ' ') + key + ". " + std::string(label);
    };

    std::vector<std::string> cells;
    std::size_t cellWidth = 0;
    for (const auto& choice : choices) {
        cells.push_back(cell(choice.first, choice.second));
        cellWidth = std::max(cellWidth, displayWidth(cells.back()));
    }
    const std::size_t indent = screenWidth() < 56 ? 1 : 2;
    const std::size_t gap = indent + 2;
    const auto columns = std::clamp((screenWidth() + gap - indent) / (cellWidth + gap),
                                    std::size_t{1}, maxColumns);
    std::string output;
    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (index % columns == 0) {
            output.append(indent, ' ');
        }
        output += cells[index];
        if ((index + 1) % columns == 0 || index + 1 == cells.size()) {
            output += '\n';
        } else {
            output.append(cellWidth - displayWidth(cells[index]) + gap, ' ');
        }
    }
    if (!back.empty()) {
        output += '\n' + std::string(indent, ' ') + cell(0, back) + '\n';
    }
    return output;
}

using Row = std::vector<std::string>;

void printTable(std::ostream& output, const Row& headers, const std::vector<Row>& rows,
                const std::vector<std::string>& lastColumn = {}, std::size_t maxWidth = 0) {
    std::vector<std::size_t> widths;
    for (const auto& header : headers) {
        widths.push_back(displayWidth(header));
    }
    for (const auto& row : rows) {
        for (std::size_t column = 0; column < row.size(); ++column) {
            widths[column] = std::max(widths[column], displayWidth(row[column]));
        }
    }
    const std::size_t padding = maxWidth ? 1 : 2;
    const std::string margin(padding, ' ');
    const auto separator = margin + '|' + margin;
    std::size_t totalWidth = (widths.size() - 1) * separator.size();
    for (const auto width : widths) {
        totalWidth += width;
    }
    if (maxWidth && totalWidth > maxWidth) {
        for (std::size_t index = 0; index < rows.size(); ++index) {
            const auto& row = rows[index];
            std::size_t lineWidth = 0;
            for (std::size_t column = 0; column < row.size(); ++column) {
                const auto fieldWidth = displayWidth(headers[column]) + 2 + displayWidth(row[column]);
                if (lineWidth && lineWidth + 3 + fieldWidth > maxWidth) {
                    output << '\n';
                    lineWidth = 0;
                }
                if (lineWidth) {
                    output << "   ";
                    lineWidth += 3;
                }
                output << headers[column] << ": "
                       << (column + 1 == row.size() && !lastColumn.empty() ? lastColumn[index] : row[column]);
                lineWidth += fieldWidth;
            }
            output << "\n\n";
        }
        return;
    }
    const auto printRow = [&](const Row& row, std::string_view lastCell) {
        for (std::size_t column = 0; column + 1 < row.size(); ++column) {
            output << row[column] << std::string(widths[column] - displayWidth(row[column]), ' ') << separator;
        }
        output << lastCell << '\n';
    };
    printRow(headers, headers.back());
    const std::string dashes(padding, '-');
    for (std::size_t column = 0; column < widths.size(); ++column) {
        output << std::string(widths[column], '-') << (column + 1 == widths.size() ? "\n" : dashes + '+' + dashes);
    }
    for (std::size_t index = 0; index < rows.size(); ++index) {
        printRow(rows[index], lastColumn.empty() ? rows[index].back() : lastColumn[index]);
    }
}
}

int Application::run() {
    ConsoleOutput console;
    useColor = console.hasColor();
    std::string error;
    if (!storage.initialize(error)) {
        std::cerr << "프로그램을 시작할 수 없습니다. " << error << '\n';
        return 1;
    }
    useScreen = console.enterScreen();
    try {
        while (running) {
            if (currentShop) {
                showShopMenu();
            } else {
                showStartMenu();
            }
        }
    } catch (const EndOfInput&) {
        console.leaveScreen();
        useScreen = false;
        std::cout << "\n입력이 종료되었습니다.\n";
        if (hasUnsavedChanges && !saveCurrentShop()) {
            std::cerr << "미저장 변경사항이 남은 상태로 종료합니다.\n";
            return 1;
        }
    }
    return 0;
}

void Application::beginScreen(const std::string& title) {
    screenTitle = title;
    screenBody.str({});
    screenBody.clear();
    formFields.clear();
    printedBodySize = 0;
}

void Application::renderScreen(std::string_view prompt, std::string_view error, std::string_view extra) {
    const auto body = screenBody.str();
    if (!useScreen) {
        std::cout << std::string_view(body).substr(printedBodySize) << extra;
        printedBodySize = body.size();
        if (!error.empty()) {
            std::cout << error << '\n';
        }
        std::cout << prompt << std::flush;
        return;
    }

    const auto viewport = terminalSize();
    const auto panel = panelSize(viewport.columns);
    std::ostringstream context;
    context << screenTitle;
    if (currentShop) {
        context << "  /  " << currentShop->getName() << " (#" << currentShop->getId() << ')';
    }
    std::ostringstream contents;
    bool firstPending = true;
    for (const auto& field : formFields) {
        const bool active = firstPending && field.second.empty();
        const auto value = field.second.empty() ? std::string_view("-") : std::string_view(field.second);
        if (panel.contentWidth > fieldValueColumn) {
            writeField(contents, active ? "> " : "  ", field.first, fitLine(value, panel.contentWidth - fieldValueColumn));
        } else {
            contents << (active ? "> " : "  ") << field.first << ' ' << value << '\n';
        }
        if (active) {
            firstPending = false;
        }
    }
    contents << body << extra;

    const auto titleText = "식자재 유통기한 관리\n" + fitLine(context.str(), panel.contentWidth);
    const auto contentText = contents.str();
    const auto feedback = notice.empty() ? std::string(error) :
                          notice + (error.empty() ? std::string{} : '\n' + std::string(error));
    const auto headings = panelLines(titleText, panel.contentWidth);
    auto contentLines = panelLines(contentText, panel.contentWidth);
    auto feedbackLines = panelLines(feedback, panel.contentWidth);
    const auto inputLines = panelLines(prompt, panel.contentWidth - std::min<std::size_t>(12, panel.contentWidth / 3));

    // 엔터 키 입력 시 발생하는 줄바꿈을 위해 터미널 한 줄 확보
    const auto available = static_cast<std::size_t>(std::max(8, viewport.rows - 1));
    const auto feedbackLimit = std::max<std::size_t>(1, (available > headings.size() + inputLines.size() + 5 ?
                               available - headings.size() - inputLines.size() - 5 : 1) / 2);
    if (feedbackLines.size() > feedbackLimit) {
        feedbackLines.erase(feedbackLines.begin(), feedbackLines.end() - feedbackLimit);
    }
    const auto fixedRows = 3 + headings.size() + feedbackLines.size() + inputLines.size();
    const bool spacious = fixedRows + contentLines.size() + 4 <= available;
    const std::size_t paddingRows = spacious ? 4 : 0;
    const auto bodyLimit = available > fixedRows + paddingRows ? available - fixedRows - paddingRows : 0;
    if (contentLines.size() > bodyLimit) {
        contentLines.resize(bodyLimit);
        if (!contentLines.empty()) {
            constexpr std::string_view more = "창 높이를 늘려 주세요.";
            contentLines.back() = displayWidth(more) <= panel.contentWidth ? more : "...";
        }
    }

    const auto minimumHeight = std::min(available, std::clamp(available * 3 / 4, std::size_t{16}, std::size_t{24}));
    const auto frameHeight = fixedRows + contentLines.size() + paddingRows;
    const std::string margin(panel.margin, ' ');
    const std::string padding(panel.padding, ' ');
    std::string border;
    for (std::size_t column = 0; column < panel.contentWidth + 2 * panel.padding; ++column) {
        border += "─";
    }
    std::ostringstream frame;
    frame << "\x1b[H\x1b[2J";
    std::size_t row = 1;
    const auto rule = [&](std::string_view left, std::string_view right) {
        frame << margin << left << border << right << '\n';
        ++row;
    };
    const auto line = [&](std::string_view text = {}) {
        const auto width = displayWidth(text);
        frame << margin << "│" << padding << text
              << std::string(width < panel.contentWidth ? panel.contentWidth - width : 0, ' ')
              << padding << "│\n";
        ++row;
    };

    rule("┌", "┐");
    if (spacious) {
        line();
    }
    for (const auto heading : headings) {
        line(heading);
    }
    rule("├", "┤");
    if (spacious) {
        line();
    }
    for (const auto content : contentLines) {
        line(content);
    }
    if (spacious) {
        line();
    }
    for (std::size_t height = frameHeight; height < minimumHeight; ++height) {
        line();
    }
    for (const auto message : feedbackLines) {
        line(message);
    }
    for (const auto input : inputLines) {
        line(input);
    }
    const auto inputRow = row - 1;
    if (spacious) {
        line();
    }
    rule("└", "┘");
    if (!inputLines.empty()) {
        const auto inputColumn = panel.margin + panel.padding + 2 + displayWidth(inputLines.back());
        frame << "\x1b[" << inputRow << ';' << inputColumn << 'H';
    }
    std::cout << frame.str() << std::flush;
}

void Application::notify(const std::string& message) {
    if (!useScreen) {
        std::cout << message << '\n';
        return;
    }
    if (!notice.empty()) {
        notice += '\n';
    }
    notice += message;
}

void Application::addField(std::string_view name, std::string_view value) {
    if (!useScreen) {
        return;
    }
    for (auto& field : formFields) {
        if (field.first == name) {
            field.second = value;
            return;
        }
    }
    writeField(screenBody, "  ", name, value);
}

std::vector<std::string> Application::makePages(std::string_view content) const {
    if (!useScreen) {
        return {std::string(content)};
    }
    const auto viewport = terminalSize();
    const auto columns = panelSize(viewport.columns).contentWidth;
    const auto rowsPerPage = static_cast<std::size_t>(std::max(2, viewport.rows - 13));
    std::vector<std::string> pages(1);
    std::size_t usedRows = 0;
    while (!content.empty()) {
        const auto end = content.find('\n');
        const auto line = content.substr(0, end);
        const auto lineRows = std::max<std::size_t>(1, panelLines(line, columns).size());
        if (usedRows && usedRows + lineRows > rowsPerPage) {
            pages.emplace_back();
            usedRows = 0;
        }
        pages.back().append(line);
        pages.back() += '\n';
        usedRows += lineRows;
        content.remove_prefix(end == std::string_view::npos ? line.size() : end + 1);
    }
    return pages;
}

std::string Application::readPaged(const std::string& prompt, const std::vector<std::string>& pages,
                                   std::size_t& page, bool allowEmpty, std::string error) {
    while (true) {
        const auto& content = pages[page];
        if (pages.size() == 1) {
            return readText(prompt, allowEmpty, error, content);
        }
        const auto extra = content + "\n페이지 " + std::to_string(page + 1) + " / " +
                           std::to_string(pages.size()) + "  [P: 이전 페이지 / N: 다음 페이지]\n";
        const auto answer = readText(prompt, allowEmpty, error, extra);
        if (answer == "n" || answer == "N") {
            if (page + 1 < pages.size()) {
                ++page;
                error.clear();
            } else {
                error = "마지막 페이지입니다.";
            }
        } else if (answer == "p" || answer == "P") {
            if (page > 0) {
                --page;
                error.clear();
            } else {
                error = "첫 페이지입니다.";
            }
        } else {
            return answer;
        }
    }
}

void Application::showResult() {
    if (!useScreen) {
        renderScreen();
        return;
    }
    const auto pages = makePages(screenBody.str());
    screenBody.str({});
    screenBody.clear();
    std::size_t page = 0;
    std::string error;
    while (!readPaged("Enter: 돌아가기 ", pages, page, true, error).empty()) {
        error = "Enter를 누르면 메뉴로 돌아갑니다.";
    }
}

void Application::showStartMenu() {
    beginScreen("시작 메뉴");
    if (!useScreen) {
        screenBody << "\n=== 식자재 유통기한 관리 ===\n";
    }
    screenBody << menuGrid({{1, "신규 업장 등록"}, {2, "기존 업장 선택"}}, 1, "종료");
    switch (readInt("선택: ", 0, 2)) {
    case 1: createShop(); break;
    case 2: selectShop(); break;
    case 0: running = false; break;
    }
}

void Application::createShop() {
    beginScreen("신규 업장 등록");
    const auto name = readText("업장 이름 (Enter: 취소): ", true);
    if (name.empty()) {
        return;
    }
    std::string error;
    currentShop = storage.createShop(name, error);
    if (currentShop) {
        notify("업장을 등록하고 저장했습니다. 업장 ID: " + std::to_string(currentShop->getId()));
    } else {
        notify("업장 등록 실패. " + error);
    }
}

void Application::selectShop() {
    beginScreen("기존 업장 선택");
    std::string error;
    const auto shops = storage.listShops(error);
    if (shops.empty()) {
        if (!error.empty()) {
            notify(error);
        }
        notify("선택할 수 있는 업장이 없습니다.");
        return;
    }
    std::ostringstream list;
    if (!error.empty()) {
        list << error << "\n\n";
    }
    for (const auto& shop : shops) {
        list << "  " << std::setw(static_cast<int>(std::to_string(shops.back().first).size()))
             << shop.first << ". " << shop.second << '\n';
    }
    const auto pages = makePages(list.str());
    std::size_t page = 0;
    std::string inputError;
    while (true) {
        const auto text = readPaged("업장 ID (0: 이전): ", pages, page, false, inputError);
        const auto id = parseInt(text, 0, INT_MAX);
        if (id && *id == 0) {
            return;
        }
        const auto match = std::find_if(shops.begin(), shops.end(), [&id](const auto& shop) {
            return id && shop.first == *id;
        });
        if (match == shops.end()) {
            inputError = "목록에 있는 업장 ID를 입력해 주세요.";
            continue;
        }
        currentShop = storage.loadShop(*id, error);
        if (!currentShop) {
            notify("업장 불러오기 실패. " + error);
        }
        return;
    }
}

void Application::showShopMenu() {
    beginScreen("업장 관리");
    showDashboard();
    screenBody << menuGrid({{1, "재고 목록"}, {2, "식자재 상세·이력"}, {3, "식자재 검색"},
                            {4, "입고 등록"}, {5, "소진"}, {6, "폐기"},
                            {7, "수량 정정"}, {8, "정보 수정"}, {9, "보관 처리"},
                            {10, "주간·월간 통계"}, {11, "업장 설정"}}, 3, "시작 메뉴");
    switch (readInt("선택: ", 0, 11)) {
    case 1: showInventory(); break;
    case 2: showFoodDetail(); break;
    case 3: searchFood(); break;
    case 4: registerFood(); break;
    case 5: changeStock(StockChangeType::CONSUME); break;
    case 6: changeStock(StockChangeType::WASTE); break;
    case 7: changeStock(StockChangeType::ADJUST); break;
    case 8: editFood(); break;
    case 9: archiveFood(); break;
    case 10: showStatistics(); break;
    case 11: changeSettings(); break;
    case 0: leaveCurrentShop(); break;
    }
}

void Application::showDashboard() {
    const auto today = Date::today();
    const int warning = currentShop->getSettings().expiryWarningDays;
    int stocked = 0;
    int expired = 0;
    int expiresToday = 0;
    int expiringSoon = 0;
    for (const auto& item : currentShop->getInventory().getItems()) {
        if (!item.hasStock()) {
            continue;
        }
        ++stocked;
        switch (expiryChecker.classify(item, today, warning)) {
        case ExpiryStatus::EXPIRED: ++expired; break;
        case ExpiryStatus::EXPIRES_TODAY: ++expiresToday; break;
        case ExpiryStatus::EXPIRING_SOON: ++expiringSoon; break;
        case ExpiryStatus::NORMAL: break;
        }
    }
    if (useScreen) {
        screenBody << "  기준일 " << today.toString() << '\n';
    } else {
        screenBody << "\n=== " << currentShop->getName() << " (#" << currentShop->getId() << ") | "
                   << today.toString() << " ===\n";
    }
    const std::string counts[] = {
        "재고 " + std::to_string(stocked) + "건",
        statusLabel(ExpiryStatus::EXPIRED) + ' ' + std::to_string(expired) + "건",
        statusLabel(ExpiryStatus::EXPIRES_TODAY) + ' ' + std::to_string(expiresToday) + "건",
        statusLabel(ExpiryStatus::EXPIRING_SOON) + '(' + std::to_string(warning) +
            "일 이내) " + std::to_string(expiringSoon) + "건"
    };
    const auto available = screenWidth();
    std::size_t used = 2;
    screenBody << "  ";
    for (const auto& count : counts) {
        const auto width = displayWidth(count);
        if (used > 2 && useScreen && used + 3 + width > available) {
            screenBody << "\n  ";
            used = 2;
        }
        if (used > 2) {
            screenBody << " | ";
            used += 3;
        }
        screenBody << count;
        used += width;
    }
    screenBody << '\n';
    if (hasUnsavedChanges) {
        screenBody << "  미저장 변경사항이 있습니다.\n";
    }
    screenBody << '\n';
}

void Application::showInventory() {
    beginScreen("재고 목록");
    screenBody << menuGrid({{1, "기본 목록"}, {2, "보관 항목 포함"}}, 2, "이전");
    const int choice = readInt("선택: ", 0, 2);
    if (choice != 0) {
        beginScreen(choice == 2 ? "재고 목록 · 보관 항목 포함" : "재고 목록");
        printFoodList(screenBody, currentShop->getInventory().getItems(choice == 2));
        showResult();
    }
}

void Application::showFoodDetail() {
    beginScreen("식자재 상세·이력");
    const auto* item = selectFood(true);
    if (!item) {
        return;
    }
    printFoodList(screenBody, {*item});
    screenBody << "입고일: " << item->getReceivedDate().toString() << "\n\n[재고 변동 이력]\n";
    std::vector<Row> rows;
    for (const auto& record : currentShop->getInventory().getRecordsByFoodId(item->getId())) {
        rows.push_back({record.date.toString(), std::string(stockLabel(record.type)),
                        record.foodName, record.category,
                        (record.quantityChange > 0 ? "+" : "") + formatQuantity(record.quantityChange),
                        formatQuantity(record.beforeQuantity), formatQuantity(record.afterQuantity),
                        record.memo.empty() ? "-" : record.memo});
    }
    printTable(screenBody, {"처리일", "종류", "당시 품목명", "당시 분류", "변동", "이전", "이후", "사유"},
               rows, {}, useScreen ? screenWidth() : 0);
    showResult();
}

void Application::registerFood() {
    beginScreen("입고 등록");
    if (useScreen) {
        formFields = {{"품목명", {}}, {"분류", {}}, {"단위", {}}, {"입고 수량", {}},
                      {"입고일", {}}, {"유통기한", {}}, {"보관 위치", {}}};
    }
    const auto name = readText("품목명 (Enter: 취소): ", true);
    if (name.empty()) {
        return;
    }
    addField("품목명", name);
    const auto category = readCategory();
    addField("분류", category);
    const auto unit = readUnit();
    addField("단위", unit);
    const auto quantity = readQuantity("입고 수량", unit, false);
    addField("입고 수량", formatQuantity(quantity) + ' ' + unit);
    const auto today = Date::today();
    constexpr auto receivedPrompt = "입고일 (YYYYMMDD 또는 YYYY-MM-DD, Enter: 오늘): ";
    auto received = readDate(receivedPrompt, today);
    while (today < received) {
        received = readDate(receivedPrompt, today, "입고일은 오늘과 같거나 이전이어야 합니다.");
    }
    addField("입고일", received.toString());
    constexpr auto expiryPrompt = "유통기한 (YYYYMMDD 또는 YYYY-MM-DD): ";
    auto expiry = readDate(expiryPrompt);
    while (expiry < received) {
        expiry = readDate(expiryPrompt, {}, "유통기한은 입고일과 같거나 이후여야 합니다.");
    }
    addField("유통기한", expiry.toString());
    const auto location = readText("보관 위치: ");
    std::string error;
    const int id = currentShop->getInventory().registerFood(name, category, quantity, unit,
                                                           received, expiry, location, error);
    finishChange(id > 0, error, "입고 등록 완료. 식자재 ID: " + std::to_string(id));
}

void Application::changeStock(StockChangeType type) {
    beginScreen(std::string(stockLabel(type)));
    const auto* item = selectFood();
    if (!item) {
        return;
    }
    const bool adjustment = type == StockChangeType::ADJUST;
    screenBody << item->getName() << " | 현재 재고 " << formatQuantity(item->getQuantity())
               << ' ' << item->getUnit() << '\n';
    const auto quantity = readQuantity(adjustment ? "실제 재고 수량" : "처리 수량", item->getUnit(), adjustment);
    std::string reason;
    if (type == StockChangeType::WASTE || adjustment) {
        addField(adjustment ? "실제 재고" : "폐기 수량", formatQuantity(quantity) + ' ' + item->getUnit());
        reason = readText("사유 (Enter: 취소): ", true);
        if (reason.empty()) {
            return;
        }
    }
    auto& inventory = currentShop->getInventory();
    const auto recordCount = inventory.getRecords().size();
    std::string error;
    bool success = false;
    switch (type) {
    case StockChangeType::CONSUME: success = inventory.consume(item->getId(), quantity, error); break;
    case StockChangeType::WASTE: success = inventory.discard(item->getId(), quantity, reason, error); break;
    case StockChangeType::ADJUST: success = inventory.adjustQuantity(item->getId(), quantity, reason, error); break;
    case StockChangeType::INBOUND: return;
    }
    if (success && inventory.getRecords().size() == recordCount) {
        notify("실제 재고와 등록 수량이 같습니다.");
        return;
    }
    finishChange(success, error, std::string(stockLabel(type)) + " 처리 완료. 남은 재고: " +
                  formatQuantity(item->getQuantity()) + ' ' + item->getUnit());
}

void Application::editFood() {
    beginScreen("정보 수정");
    const auto* item = selectFood();
    if (!item) {
        return;
    }
    screenBody << "현재 정보: " << item->getName() << " / " << item->getCategory() << " / "
               << item->getExpiryDate().toString() << " / " << item->getLocation() << "\n\n";
    auto name = readText("품목명 (Enter: 유지): ", true);
    addField("품목명", name.empty() ? item->getName() : name);
    auto category = readCategory(true);
    addField("분류", category.empty() ? item->getCategory() : category);
    constexpr auto expiryPrompt = "유통기한 (YYYYMMDD 또는 YYYY-MM-DD, Enter: 유지): ";
    auto expiry = readDate(expiryPrompt, item->getExpiryDate());
    while (expiry < item->getReceivedDate()) {
        expiry = readDate(expiryPrompt, item->getExpiryDate(), "유통기한은 입고일과 같거나 이후여야 합니다.");
    }
    addField("유통기한", expiry.toString());
    auto location = readText("보관 위치 (Enter: 유지): ", true);
    std::string error;
    const bool success = currentShop->getInventory().updateFood(item->getId(),
        name.empty() ? item->getName() : name, category.empty() ? item->getCategory() : category,
        expiry, location.empty() ? item->getLocation() : location, error);
    finishChange(success, error, "식자재 정보를 수정했습니다.");
}

void Application::archiveFood() {
    beginScreen("보관 처리");
    const auto* item = selectFood();
    if (!item || !confirm("'" + item->getName() + "'을(를) 보관 처리할까요? 기본 재고 목록에서 숨겨집니다.")) {
        return;
    }
    std::string error;
    const bool success = currentShop->getInventory().archiveFood(item->getId(), error);
    finishChange(success, error, "보관 처리했습니다. 상세·이력 메뉴에서 기록을 확인할 수 있습니다.");
}

void Application::searchFood() {
    beginScreen("식자재 검색");
    const auto& inventory = currentShop->getInventory();
    const auto options = menuGrid({{1, "품목명"}, {2, "분류"}, {3, "보관 위치"}}, 3, "이전");
    const auto choice = readInt("선택: ", 0, 3, options);
    if (choice == 0) {
        return;
    }
    std::string keyword;
    std::vector<FoodItem> results;
    switch (choice) {
    case 1:
        keyword = readText("품목명 검색어: ");
        results = inventory.searchByName(keyword);
        break;
    case 2:
        keyword = readCategory();
        results = inventory.filterByCategory(keyword);
        break;
    case 3:
        keyword = readText("보관 위치: ");
        results = inventory.filterByLocation(keyword);
        break;
    }
    beginScreen("식자재 검색 결과");
    addField("검색어", keyword);
    printFoodList(screenBody, std::move(results));
    showResult();
}

void Application::showStatistics() {
    beginScreen("주간·월간 통계");
    const auto options = menuGrid({{1, "주간 통계"}, {2, "월간 통계"}}, 2, "이전");
    const int choice = readInt("선택: ", 0, 2, options);
    if (choice == 0) {
        return;
    }
    const auto today = Date::today();
    const auto& inventory = currentShop->getInventory();
    if (choice == 1) {
        beginScreen("주간 통계");
        const auto date = readDate("기준일 (YYYYMMDD 또는 YYYY-MM-DD, Enter: 오늘): ", today);
        const auto monday = date.startOfWeek();
        screenBody << monday.toString() << " ~ " << monday.addDays(6).toString() << '\n';
        printStatistics(screenBody, statisticsManager.calculateWeekly(inventory, date));
    } else {
        beginScreen("월간 통계");
        const int year = readInt("연도: ", 1900, 9999);
        addField("연도", std::to_string(year));
        const int month = readInt("월: ", 1, 12);
        const Date first(year, month, 1);
        screenBody << first.toString() << " ~ " << first.endOfMonth().toString() << '\n';
        printStatistics(screenBody, statisticsManager.calculateMonthly(inventory, year, month));
    }
    showResult();
}

void Application::changeSettings() {
    beginScreen("업장 설정");
    const auto current = std::to_string(currentShop->getSettings().expiryWarningDays) + "일";
    const auto options = menuGrid({{1, "업장명 변경"}, {2, "임박 기준 변경 (현재 " + current + ')'}}, 2, "이전");
    std::string error;
    switch (readInt("선택: ", 0, 2, options)) {
    case 1: {
        beginScreen("업장명 변경");
        const auto name = readText("새 업장 이름 (Enter: 취소): ", true);
        if (!name.empty()) {
            const bool success = currentShop->rename(name, error);
            finishChange(success, error, "업장명을 변경했습니다.");
        }
        break;
    }
    case 2: {
        beginScreen("임박 기준 변경");
        addField("현재 기준", current);
        const int days = readInt("임박 기준일 (0~365): ", 0, 365);
        const bool success = currentShop->setExpiryWarningDays(days, error);
        finishChange(success, error, "임박 기준을 변경했습니다.");
        break;
    }
    case 0: break;
    }
}

void Application::finishChange(bool success, const std::string& error, const std::string& message) {
    if (!success) {
        notify("처리 실패. " + error);
        return;
    }
    notify(message);
    hasUnsavedChanges = true;
    if (!saveCurrentShop()) {
        resolveUnsavedChanges();
    }
}

bool Application::saveCurrentShop() {
    std::string error;
    if (!storage.saveShop(*currentShop, error)) {
        notify("자동 저장 실패. " + error);
        return false;
    }
    hasUnsavedChanges = false;
    notify("저장했습니다.");
    return true;
}

void Application::resolveUnsavedChanges() {
    beginScreen("미저장 변경사항");
    const auto options = menuGrid({{1, "저장 재시도"}, {2, "작업 계속"},
                                   {3, "변경사항을 버리고 시작 메뉴로"}}, 1);
    while (hasUnsavedChanges) {
        const int choice = readInt("선택: ", 1, 3, options);
        if (choice == 1) {
            saveCurrentShop();
        } else if (choice == 2) {
            return;
        } else if (confirm("마지막 저장 이후 변경한 내용을 버릴까요?")) {
            hasUnsavedChanges = false;
            currentShop.reset();
            return;
        }
    }
}

bool Application::leaveCurrentShop() {
    if (hasUnsavedChanges) {
        resolveUnsavedChanges();
    }
    if (hasUnsavedChanges) {
        return false;
    }
    currentShop.reset();
    return true;
}

void Application::printFoodList(std::ostream& output, std::vector<FoodItem> items) const {
    if (items.empty()) {
        output << "표시할 식자재가 없습니다.\n";
        return;
    }
    std::sort(items.begin(), items.end(), [](const FoodItem& left, const FoodItem& right) {
        if (left.hasStock() != right.hasStock()) {
            return left.hasStock();
        }
        if (left.getExpiryDate() == right.getExpiryDate()) {
            return left.getId() < right.getId();
        }
        return left.getExpiryDate() < right.getExpiryDate();
    });
    const auto today = Date::today();
    const auto warning = currentShop->getSettings().expiryWarningDays;
    std::vector<Row> rows;
    std::vector<std::string> labels;
    for (const auto& item : items) {
        const auto status = expiryChecker.classify(item, today, warning);
        const std::string label = item.isArchived() ? "보관됨" : "재고 없음";
        rows.push_back({std::to_string(item.getId()), item.getName(), item.getCategory(),
                        formatQuantity(item.getQuantity()) + ' ' + item.getUnit(), item.getLocation(),
                        item.getExpiryDate().toString(), item.hasStock() ? expiryChecker.getLabel(status) : label});
        labels.push_back(item.hasStock() ? statusLabel(status) : label);
    }
    printTable(output, {"ID", "품목명", "분류", "수량", "보관 위치", "유통기한", "상태"},
               rows, labels, useScreen ? screenWidth() : 0);
}

void Application::printStatistics(std::ostream& output, const std::vector<StatisticsResult>& results) const {
    if (results.empty()) {
        output << "선택한 기간에 재고 변동 이력이 없습니다.\n";
        return;
    }
    output << "[출고 기준 소진율·폐기율]\n";
    std::vector<Row> rows;
    for (const auto& result : results) {
        const auto unit = ' ' + result.unit;
        const auto consumption = result.consumptionRate ? makeBar(*result.consumptionRate) : "처리 내역 없음";
        const auto waste = result.wasteRate ? makeBar(*result.wasteRate) : "처리 내역 없음";
        rows.push_back({std::to_string(result.foodId), result.foodName,
                        formatQuantity(result.inboundQuantity) + unit, formatQuantity(result.consumedQuantity) + unit,
                        formatQuantity(result.wastedQuantity) + unit, consumption, waste});
    }
    printTable(output, {"ID", "품목명", "입고", "소진", "폐기", "소진율", "폐기율"},
               rows, {}, useScreen ? screenWidth() : 0);
}

std::string Application::makeBar(double percent, int width) const {
    const auto count = static_cast<int>(std::lround(percent * width / 100));
    return '[' + std::string(count, '#') + std::string(width - count, '.') + "] " + formatPercent(percent);
}

std::string Application::statusLabel(ExpiryStatus status) const {
    const auto label = expiryChecker.getLabel(status);
    if (!useColor) {
        return label;
    }
    switch (status) {
    case ExpiryStatus::EXPIRED: return "\x1b[91m" + label + "\x1b[0m";
    case ExpiryStatus::EXPIRES_TODAY: return "\x1b[38;5;208m" + label + "\x1b[0m";
    case ExpiryStatus::EXPIRING_SOON: return "\x1b[93m" + label + "\x1b[0m";
    case ExpiryStatus::NORMAL: return label;
    }
    return label;
}

const FoodItem* Application::selectFood(bool includeArchived) {
    const auto& inventory = currentShop->getInventory();
    auto items = inventory.getItems(includeArchived);
    if (items.empty()) {
        notify("표시할 식자재가 없습니다.");
        return nullptr;
    }
    std::ostringstream list;
    printFoodList(list, std::move(items));
    const auto pages = makePages(list.str());
    std::size_t page = 0;
    std::string error;
    while (true) {
        const auto text = readPaged("식자재 ID (0: 이전): ", pages, page, false, error);
        const auto id = parseInt(text, 0, INT_MAX);
        if (id && *id == 0) {
            return nullptr;
        }
        const auto* item = id ? inventory.findFood(*id) : nullptr;
        if (item && (includeArchived || !item->isArchived())) {
            return item;
        }
        error = "목록에 있는 식자재 ID를 입력해 주세요.";
    }
}

int Application::readInt(const std::string& prompt, int min, int max, std::string_view options) {
    std::string error;
    while (true) {
        if (const auto value = parseInt(readText(prompt, false, error, options), min, max)) {
            return *value;
        }
        error = std::to_string(min) + '~' + std::to_string(max) + " 사이의 정수를 입력해 주세요.";
    }
}

double Application::readQuantity(const std::string& prompt, const std::string& unit, bool allowZero) {
    const auto places = input_rules::decimalPlaces(unit);
    std::string error;
    while (true) {
        const auto text = readText(prompt + " (" + unit + "): ", false, error);
        const auto separator = text.find_first_not_of(digits);
        const bool whole = separator == std::string::npos;
        const bool decimal = places > 0 && separator != 0 && !whole && text[separator] == '.' &&
                             text.size() > separator + 1 && text.size() - separator - 1 <= static_cast<std::size_t>(places) &&
                             text.find_first_not_of(digits, separator + 1) == std::string::npos;
        if (whole || decimal) {
            std::istringstream valueStream(text);
            valueStream.imbue(std::locale::classic());
            double value = 0;
            if ((valueStream >> value) && input_rules::validQuantity(value, unit, allowZero)) {
                return value;
            }
        }
        error = std::string("수량은 ") + (allowZero ? "0 이상" : "0 초과") + " 1조 이하여야 합니다. " +
                (places == 0 ? "정수로 입력해 주세요." : "소수 셋째 자리까지 입력해 주세요.");
    }
}

std::string Application::readText(const std::string& prompt, bool allowEmpty,
                                  std::string error, std::string_view extra) {
    while (true) {
        renderScreen(prompt, error, extra);
        auto text = input_rules::trim(readLine());
        notice.clear();
        if ((allowEmpty && text.empty()) || input_rules::validText(text)) {
            return text;
        }
        error = "빈 문자열 또는 올바르지 않은 문자가 있습니다. 다시 입력해 주세요.";
    }
}

Date Application::readDate(const std::string& prompt, std::optional<Date> defaultValue, std::string error) {
    while (true) {
        auto text = readText(prompt, defaultValue.has_value(), error);
        if (text.empty() && defaultValue) {
            return *defaultValue;
        }
        if (text.size() == 8 && text.find_first_not_of(digits) == std::string::npos) {
            text.insert(6, "-");
            text.insert(4, "-");
        }
        if (const auto date = Date::parse(text)) {
            return *date;
        }
        error = "1900~9999년 사이의 실제 날짜를 YYYYMMDD 또는 YYYY-MM-DD 형식으로 입력해 주세요.";
    }
}

std::string Application::readUnit() {
    std::vector<MenuChoice> choices;
    int number = 1;
    for (const auto unit : input_rules::units) {
        choices.emplace_back(number++, std::string(unit));
    }
    return std::string(input_rules::units[readInt("단위: ", 1, 5, '\n' + menuGrid(choices, 5)) - 1]);
}

std::string Application::readCategory(bool retainCurrent) {
    std::vector<MenuChoice> choices;
    int number = 1;
    for (const auto category : categories) {
        choices.emplace_back(number++, std::string(category));
    }
    const auto options = '\n' + menuGrid(choices, 4, retainCurrent ? "유지" : "");
    const int choice = readInt("분류: ", retainCurrent ? 0 : 1, 8, options);
    return choice == 0 ? std::string{} : std::string(categories[choice - 1]);
}

bool Application::confirm(const std::string& message) {
    const auto options = message + "\n\n" + menuGrid({{1, "확인"}, {0, "취소"}}, 2);
    return readInt("선택: ", 0, 1, options) == 1;
}
