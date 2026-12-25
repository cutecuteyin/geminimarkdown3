#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace graphboard {

using EntityId = std::uint64_t;
inline constexpr EntityId kInvalidId = 0;

struct Vec2 {
    double x{0.0};
    double y{0.0};

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(double s) const { return {x * s, y * s}; }
    Vec2 operator/(double s) const { return s != 0.0 ? Vec2{x / s, y / s} : Vec2{0.0, 0.0}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    double lengthSq() const { return x * x + y * y; }
    double length() const;
};

struct Rect {
    double x{0.0};
    double y{0.0};
    double width{160.0};
    double height{80.0};

    bool contains(const Vec2& p) const {
        return p.x >= x && p.x <= x + width && p.y >= y && p.y <= y + height;
    }
    Vec2 center() const { return {x + width * 0.5, y + height * 0.5}; }
};

enum class NodeKind {
    Text,
    Note,
    Link,
    Group,
    Entity
};

inline std::string nodeKindToString(NodeKind k) {
    switch (k) {
        case NodeKind::Text:   return "text";
        case NodeKind::Note:   return "note";
        case NodeKind::Link:   return "link";
        case NodeKind::Group:  return "group";
        case NodeKind::Entity: return "entity";
    }
    return "text";
}

inline NodeKind nodeKindFromString(const std::string& s) {
    if (s == "note")   return NodeKind::Note;
    if (s == "link")   return NodeKind::Link;
    if (s == "group")  return NodeKind::Group;
    if (s == "entity") return NodeKind::Entity;
    return NodeKind::Text;
}

struct Node {
    EntityId id{kInvalidId};
    NodeKind kind{NodeKind::Text};
    std::string title;
    std::string content;        // Plain text or note body
    std::string url;            // Used by Link nodes
    std::string entityType;     // Used by Knowledge Graph entities
    std::vector<std::string> tags;
    std::vector<EntityId> children; // Used by Group nodes
    EntityId parentGroup{kInvalidId};

    Vec2 position{0.0, 0.0};
    Vec2 size{180.0, 80.0};
    std::string color{"#2563EB"};
    int zIndex{0};
    bool pinned{false};
    bool locked{false};
    std::unordered_map<std::string, std::string> metadata;

    Rect bounds() const {
        return Rect{position.x, position.y, size.x, size.y};
    }
};

struct Edge {
    EntityId id{kInvalidId};
    EntityId source{kInvalidId};
    EntityId target{kInvalidId};
    std::string relation{"related_to"}; // Knowledge graph relation label
    double weight{1.0};
    bool directed{true};
    std::string color{"#64748B"};
    std::unordered_map<std::string, std::string> metadata;
};

template <typename T>
class Result {
public:
    static Result ok(T val) {
        return Result(std::move(val), std::nullopt);
    }
    static Result err(std::string message) {
        return Result(std::nullopt, std::move(message));
    }

    bool hasValue() const noexcept { return value_.has_value(); }
    explicit operator bool() const noexcept { return hasValue(); }

    const T& value() const {
        if (!value_) throw std::logic_error("Result holds error: " + error_.value_or("unknown"));
        return *value_;
    }
    T& value() {
        if (!value_) throw std::logic_error("Result holds error: " + error_.value_or("unknown"));
        return *value_;
    }
    const std::string& error() const {
        static const std::string kEmpty;
        return error_ ? *error_ : kEmpty;
    }

private:
    Result(std::optional<T> v, std::optional<std::string> e)
        : value_(std::move(v)), error_(std::move(e)) {}

    std::optional<T> value_;
    std::optional<std::string> error_;
};

template <>
class Result<void> {
public:
    static Result ok() { return Result(std::nullopt); }
    static Result err(std::string message) { return Result(std::move(message)); }

    bool hasValue() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return hasValue(); }
    const std::string& error() const {
        static const std::string kEmpty;
        return error_ ? *error_ : kEmpty;
    }

private:
    explicit Result(std::optional<std::string> e) : error_(std::move(e)) {}
    std::optional<std::string> error_;
};

} // namespace graphboard
