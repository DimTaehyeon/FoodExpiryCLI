#include "JsonValue.h"
#include "InputRules.h"

#include <charconv>
#include <stdexcept>

namespace storage_json {
namespace {
using Array = Value::Array;
using Object = Value::Object;

bool digit(char ch) { return ch >= '0' && ch <= '9'; }

void appendUtf8(std::string& output, unsigned value) {
    if (value < 0x80) {
        output.push_back(static_cast<char>(value));
        return;
    }
    const int bytes = value < 0x800 ? 2 : (value < 0x10000 ? 3 : 4);
    constexpr unsigned prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
    output.push_back(static_cast<char>(prefix[bytes] | (value >> (6 * (bytes - 1)))));
    for (int byte = bytes - 2; byte >= 0; --byte) {
        output.push_back(static_cast<char>(0x80 | ((value >> (6 * byte)) & 0x3f)));
    }
}

class Parser {
public:
    explicit Parser(std::string_view text) : text(text) {
        if (text.substr(0, 3) == "\xef\xbb\xbf") {
            position = 3;
        }
    }

    Value parseDocument() {
        auto value = parseValue(0);
        skipWhitespace();
        if (position != text.size()) {
            fail();
        }
        return value;
    }

private:
    [[noreturn]] void fail() const {
        throw std::runtime_error("JSON 형식 오류 (바이트 위치 " + std::to_string(position + 1) + ").");
    }

    char peek() const { return position < text.size() ? text[position] : '\0'; }

    bool take(char ch) {
        if (peek() == ch) {
            ++position;
            return true;
        }
        return false;
    }

    void expect(char ch) {
        if (!take(ch)) {
            fail();
        }
    }

    void readLiteral(std::string_view literal) {
        if (text.substr(position, literal.size()) != literal) {
            fail();
        }
        position += literal.size();
    }

    void skipWhitespace() {
        while (std::string_view(" \t\n\r").find(peek()) != std::string_view::npos) {
            ++position;
        }
    }

    Value parseValue(int depth) {
        if (depth > 64) {
            fail();
        }
        skipWhitespace();
        switch (peek()) {
        case '{': return parseObject(depth);
        case '[': return parseArray(depth);
        case '"': return parseString();
        case 't': readLiteral("true"); return true;
        case 'f': readLiteral("false"); return false;
        case 'n': readLiteral("null"); return nullptr;
        default: return parseNumber();
        }
    }

    Object parseObject(int depth) {
        expect('{');
        Object object;
        skipWhitespace();
        if (take('}')) {
            return object;
        }
        do {
            skipWhitespace();
            auto key = parseString();
            skipWhitespace();
            expect(':');
            if (!object.emplace(std::move(key), parseValue(depth + 1)).second) {
                fail();
            }
            skipWhitespace();
        } while (take(','));
        expect('}');
        return object;
    }

    Array parseArray(int depth) {
        expect('[');
        Array array;
        skipWhitespace();
        if (take(']')) {
            return array;
        }
        do {
            array.push_back(parseValue(depth + 1));
            skipWhitespace();
        } while (take(','));
        expect(']');
        return array;
    }

    unsigned readHexCodeUnit() {
        unsigned code = 0;
        for (int index = 0; index < 4; ++index) {
            const char ch = peek();
            code <<= 4;
            if (digit(ch)) {
                code |= ch - '0';
            } else if (ch >= 'a' && ch <= 'f') {
                code |= ch - 'a' + 10;
            } else if (ch >= 'A' && ch <= 'F') {
                code |= ch - 'A' + 10;
            } else {
                fail();
            }
            ++position;
        }
        return code;
    }

    unsigned readUnicodeEscape() {
        const auto first = readHexCodeUnit();
        if (first >= 0xd800 && first <= 0xdbff) {
            expect('\\');
            expect('u');
            const auto second = readHexCodeUnit();
            if (second < 0xdc00 || second > 0xdfff) {
                fail();
            }
            return 0x10000 + ((first - 0xd800) << 10) + (second - 0xdc00);
        }
        if (first >= 0xdc00 && first <= 0xdfff) {
            fail();
        }
        return first;
    }

    std::string parseString() {
        expect('"');
        std::string output;
        while (position < text.size()) {
            const auto ch = static_cast<unsigned char>(text[position++]);
            if (ch == '"') {
                if (!input_rules::validUtf8(output)) {
                    fail();
                }
                return output;
            }
            if (ch < 0x20) {
                fail();
            }
            if (ch != '\\') {
                output.push_back(static_cast<char>(ch));
                continue;
            }
            if (position == text.size()) {
                fail();
            }
            switch (text[position++]) {
            case '"': output.push_back('"'); break;
            case '\\': output.push_back('\\'); break;
            case '/': output.push_back('/'); break;
            case 'b': output.push_back('\b'); break;
            case 'f': output.push_back('\f'); break;
            case 'n': output.push_back('\n'); break;
            case 'r': output.push_back('\r'); break;
            case 't': output.push_back('\t'); break;
            case 'u': appendUtf8(output, readUnicodeEscape()); break;
            default: fail();
            }
        }
        fail();
    }

    void readDigits() {
        if (!digit(peek())) {
            fail();
        }
        while (digit(peek())) {
            ++position;
        }
    }

    Value parseNumber() {
        const auto start = position;
        take('-');
        if (!take('0')) {
            readDigits();
        }
        const bool fractional = take('.');
        if (fractional) {
            readDigits();
        }
        const bool exponential = take('e') || take('E');
        if (exponential) {
            if (!take('+')) {
                take('-');
            }
            readDigits();
        }
        const auto* first = text.data() + start;
        const auto* last = text.data() + position;
        if (!fractional && !exponential) {
            std::int64_t integer = 0;
            const auto result = std::from_chars(first, last, integer);
            if (result.ec == std::errc{} && result.ptr == last) {
                return integer;
            }
        }
        double real = 0;
        const auto result = std::from_chars(first, last, real);
        if (result.ec != std::errc{} || result.ptr != last || !std::isfinite(real)) {
            fail();
        }
        return real;
    }

    std::string_view text;
    std::size_t position = 0;
};

void writeString(std::string& output, const std::string& value) {
    constexpr char hex[] = "0123456789abcdef";
    output += '"';
    for (const unsigned char ch : value) {
        if (ch == '"' || ch == '\\') {
            output += '\\';
        } else if (ch < 0x20) {
            output += "\\u00";
            output += hex[ch >> 4];
            output += hex[ch & 15];
            continue;
        }
        output += static_cast<char>(ch);
    }
    output += '"';
}

void writeValue(std::string& output, const Value& value, int depth);

void writeIndent(std::string& output, int depth) {
    output += '\n';
    output.append(2 * depth, ' ');
}

void writeValue(std::string& output, const Value& value, int depth) {
    if (const auto* object = std::get_if<Object>(&value.data)) {
        output += '{';
        std::string_view separator;
        for (const auto& entry : *object) {
            output += separator;
            writeIndent(output, depth + 1);
            writeString(output, entry.first);
            output += ": ";
            writeValue(output, entry.second, depth + 1);
            separator = ",";
        }
        if (!object->empty()) {
            writeIndent(output, depth);
        }
        output += '}';
    } else if (const auto* array = std::get_if<Array>(&value.data)) {
        output += '[';
        std::string_view separator;
        for (const auto& entry : *array) {
            output += separator;
            writeIndent(output, depth + 1);
            writeValue(output, entry, depth + 1);
            separator = ",";
        }
        if (!array->empty()) {
            writeIndent(output, depth);
        }
        output += ']';
    } else if (const auto* text = std::get_if<std::string>(&value.data)) {
        writeString(output, *text);
    } else if (const auto* integer = std::get_if<std::int64_t>(&value.data)) {
        output += std::to_string(*integer);
    } else if (const auto* real = std::get_if<double>(&value.data)) {
        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), *real);
        if (result.ec != std::errc{} || !std::isfinite(*real)) {
            throw std::runtime_error("JSON에 저장할 수 없는 숫자입니다.");
        }
        output.append(buffer, result.ptr);
    } else if (const auto* flag = std::get_if<bool>(&value.data)) {
        output += *flag ? "true" : "false";
    } else {
        output += "null";
    }
}
}

const Value& Value::at(std::string_view key) const {
    if (const auto* object = std::get_if<Object>(&data)) {
        const auto found = object->find(key);
        if (found != object->end()) {
            return found->second;
        }
    }
    throw std::runtime_error("JSON 필드를 찾을 수 없습니다: " + std::string(key));
}

Value parse(std::string_view text) { return Parser(text).parseDocument(); }

std::string stringify(const Value& value) {
    std::string output;
    writeValue(output, value, 0);
    output += '\n';
    return output;
}
}
