#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "graphboard/core/Types.hpp"

namespace graphboard {

class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;

    JsonValue() : data_(nullptr) {}
    JsonValue(std::nullptr_t) : data_(nullptr) {}
    JsonValue(bool b) : data_(b) {}
    JsonValue(int i) : data_(static_cast<double>(i)) {}
    JsonValue(std::int64_t i) : data_(static_cast<double>(i)) {}
    JsonValue(std::uint64_t i) : data_(static_cast<double>(i)) {}
    JsonValue(double d) : data_(d) {}
    JsonValue(std::string s) : data_(std::move(s)) {}
    JsonValue(const char* s) : data_(std::string(s)) {}
    JsonValue(Array a) : data_(std::move(a)) {}
    JsonValue(Object o) : data_(std::move(o)) {}

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data_); }
    bool isBool() const { return std::holds_alternative<bool>(data_); }
    bool isNumber() const { return std::holds_alternative<double>(data_); }
    bool isString() const { return std::holds_alternative<std::string>(data_); }
    bool isArray() const { return std::holds_alternative<Array>(data_); }
    bool isObject() const { return std::holds_alternative<Object>(data_); }

    bool asBool(bool def = false) const { return isBool() ? std::get<bool>(data_) : def; }
    double asNumber(double def = 0.0) const { return isNumber() ? std::get<double>(data_) : def; }
    std::int64_t asInt(std::int64_t def = 0) const {
        return isNumber() ? static_cast<std::int64_t>(std::get<double>(data_)) : def;
    }
    const std::string& asString() const {
        static const std::string kEmpty;
        return isString() ? std::get<std::string>(data_) : kEmpty;
    }
    const Array& asArray() const {
        static const Array kEmpty;
        return isArray() ? std::get<Array>(data_) : kEmpty;
    }
    const Object& asObject() const {
        static const Object kEmpty;
        return isObject() ? std::get<Object>(data_) : kEmpty;
    }

    const JsonValue* get(const std::string& key) const {
        if (!isObject()) return nullptr;
        const auto& obj = std::get<Object>(data_);
        auto it = obj.find(key);
        return it != obj.end() ? &it->second : nullptr;
    }

    std::string dump(bool pretty = true, int indent = 0) const;
    static Result<JsonValue> parse(const std::string& text);

private:
    Storage data_;
};

} // namespace graphboard
