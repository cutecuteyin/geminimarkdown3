#include "graphboard/core/Json.hpp"

#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace graphboard {

double Vec2::length() const {
    return std::sqrt(x * x + y * y);
}

namespace {

void escapeString(std::ostringstream& out, const std::string& s) {
    out << '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 0x20) {
                    out << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c) << std::dec;
                } else {
                    out << static_cast<char>(c);
                }
        }
    }
    out << '"';
}

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {}

    Result<JsonValue> parseRoot() {
        skipWs();
        auto val = parseValue();
        if (!val) return val;
        skipWs();
        if (pos_ != text_.size()) {
            return Result<JsonValue>::err("Unexpected trailing characters at position " + std::to_string(pos_));
        }
        return val;
    }

private:
    void skipWs() {
        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) {
            ++pos_;
        }
    }

    Result<JsonValue> parseValue() {
        skipWs();
        if (pos_ >= text_.size()) {
            return Result<JsonValue>::err("Unexpected end of JSON input");
        }
        char c = text_[pos_];
        if (c == 'n') return parseLiteral("null", JsonValue(nullptr));
        if (c == 't') return parseLiteral("true", JsonValue(true));
        if (c == 'f') return parseLiteral("false", JsonValue(false));
        if (c == '"') {
            auto s = parseString();
            if (!s) return Result<JsonValue>::err(s.error());
            return Result<JsonValue>::ok(JsonValue(std::move(s.value())));
        }
        if (c == '[') return parseArray();
        if (c == '{') return parseObject();
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
        return Result<JsonValue>::err(std::string("Unexpected character: ") + c);
    }

    Result<JsonValue> parseLiteral(const char* lit, JsonValue val) {
        std::size_t i = 0;
        while (lit[i] != '\0') {
            if (pos_ >= text_.size() || text_[pos_] != lit[i]) {
                return Result<JsonValue>::err(std::string("Expected literal: ") + lit);
            }
            ++pos_;
            ++i;
        }
        return Result<JsonValue>::ok(std::move(val));
    }

    Result<std::string> parseString() {
        if (text_[pos_] != '"') return Result<std::string>::err("Expected '\"'");
        ++pos_;
        std::string result;
        while (pos_ < text_.size()) {
            char c = text_[pos_++];
            if (c == '"') return Result<std::string>::ok(std::move(result));
            if (c == '\\') {
                if (pos_ >= text_.size()) return Result<std::string>::err("Unterminated escape sequence");
                char e = text_[pos_++];
                switch (e) {
                    case '"':  result.push_back('"'); break;
                    case '\\': result.push_back('\\'); break;
                    case '/':  result.push_back('/'); break;
                    case 'b':  result.push_back('\b'); break;
                    case 'f':  result.push_back('\f'); break;
                    case 'n':  result.push_back('\n'); break;
                    case 'r':  result.push_back('\r'); break;
                    case 't':  result.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > text_.size()) {
                            return Result<std::string>::err("Invalid \\u escape");
                        }
                        std::string hex = text_.substr(pos_, 4);
                        pos_ += 4;
                        unsigned int cp = 0;
                        std::istringstream iss(hex);
                        iss >> std::hex >> cp;
                        if (cp <= 0x7F) {
                            result.push_back(static_cast<char>(cp));
                        } else if (cp <= 0x7FF) {
                            result.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        } else {
                            result.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default:
                        return Result<std::string>::err(std::string("Invalid escape: \\") + e);
                }
            } else {
                result.push_back(c);
            }
        }
        return Result<std::string>::err("Unterminated string");
    }

    Result<JsonValue> parseNumber() {
        std::size_t start = pos_;
        if (text_[pos_] == '-') ++pos_;
        while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        const std::string numStr = text_.substr(start, pos_ - start);
        try {
            return Result<JsonValue>::ok(JsonValue(std::stod(numStr)));
        } catch (...) {
            return Result<JsonValue>::err("Invalid number: " + numStr);
        }
    }

    Result<JsonValue> parseArray() {
        ++pos_; // skip '['
        JsonValue::Array arr;
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return Result<JsonValue>::ok(JsonValue(std::move(arr)));
        }
        while (pos_ < text_.size()) {
            auto elem = parseValue();
            if (!elem) return elem;
            arr.push_back(std::move(elem.value()));
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == ']') {
                ++pos_;
                return Result<JsonValue>::ok(JsonValue(std::move(arr)));
            }
            return Result<JsonValue>::err("Expected ',' or ']' in array");
        }
        return Result<JsonValue>::err("Unterminated array");
    }

    Result<JsonValue> parseObject() {
        ++pos_; // skip '{'
        JsonValue::Object obj;
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return Result<JsonValue>::ok(JsonValue(std::move(obj)));
        }
        while (pos_ < text_.size()) {
            skipWs();
            if (pos_ >= text_.size() || text_[pos_] != '"') {
                return Result<JsonValue>::err("Expected string key in object");
            }
            auto key = parseString();
            if (!key) return Result<JsonValue>::err(key.error());
            skipWs();
            if (pos_ >= text_.size() || text_[pos_] != ':') {
                return Result<JsonValue>::err("Expected ':' after object key");
            }
            ++pos_;
            auto val = parseValue();
            if (!val) return val;
            obj[std::move(key.value())] = std::move(val.value());
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == '}') {
                ++pos_;
                return Result<JsonValue>::ok(JsonValue(std::move(obj)));
            }
            return Result<JsonValue>::err("Expected ',' or '}' in object");
        }
        return Result<JsonValue>::err("Unterminated object");
    }

    const std::string& text_;
    std::size_t pos_{0};
};

} // namespace

std::string JsonValue::dump(bool pretty, int indent) const {
    std::ostringstream out;
    const std::string pad(pretty ? indent * 2 : 0, ' ');
    const std::string innerPad(pretty ? (indent + 1) * 2 : 0, ' ');
    const std::string nl = pretty ? "\n" : "";

    if (isNull()) {
        out << "null";
    } else if (isBool()) {
        out << (std::get<bool>(data_) ? "true" : "false");
    } else if (isNumber()) {
        double v = std::get<double>(data_);
        if (std::isfinite(v) && std::floor(v) == v && std::abs(v) < 1e15) {
            out << static_cast<std::int64_t>(v);
        } else {
            out << std::setprecision(10) << v;
        }
    } else if (isString()) {
        escapeString(out, std::get<std::string>(data_));
    } else if (isArray()) {
        const auto& arr = std::get<Array>(data_);
        if (arr.empty()) {
            out << "[]";
        } else {
            out << "[" << nl;
            for (std::size_t i = 0; i < arr.size(); ++i) {
                out << innerPad << arr[i].dump(pretty, indent + 1);
                if (i + 1 < arr.size()) out << ",";
                out << nl;
            }
            out << pad << "]";
        }
    } else if (isObject()) {
        const auto& obj = std::get<Object>(data_);
        if (obj.empty()) {
            out << "{}";
        } else {
            out << "{" << nl;
            std::size_t i = 0;
            for (const auto& [k, v] : obj) {
                out << innerPad;
                escapeString(out, k);
                out << (pretty ? ": " : ":");
                out << v.dump(pretty, indent + 1);
                if (++i < obj.size()) out << ",";
                out << nl;
            }
            out << pad << "}";
        }
    }
    return out.str();
}

Result<JsonValue> JsonValue::parse(const std::string& text) {
    Parser p(text);
    return p.parseRoot();
}

} // namespace graphboard
