#pragma once

#include "cppdb/types.hpp"

#include <cstdint>
#include <functional>
#include <optional>     // C++17 可选值，表示"可能有也可能没有"
#include <ostream>      // 输出流，用于 operator<<
#include <string>
#include <string_view>
#include <variant>      // C++17 类型安全的联合体

namespace cppdb {

// Value 是数据库"单元格"的类型
// std::variant 可在运行时持有多种类型之一（类型安全）
// std::monostate 是空类型，用来表示 SQL 的 NULL
using Value = std::variant<std::monostate, std::int64_t, double, std::string, bool>;

// 工厂类：集中创建各种类型的 Value，语义更清晰
class ValueFactory {
public:
    // noexcept 表示这些简单构造不会抛异常
    [[nodiscard]] static Value make_null() noexcept { return std::monostate{}; }
    [[nodiscard]] static Value make_int(std::int64_t v) { return v; }       // 隐式构造 variant
    [[nodiscard]] static Value make_double(double v) { return v; }
    [[nodiscard]] static Value make_string(std::string v) { return v; }     // 按值传递后由 variant 接管
    [[nodiscard]] static Value make_bool(bool v) { return v; }

    // 根据列类型，把字符串字面量（如 "25"、"'Alice'"）解析为 Value
    [[nodiscard]] static Value from_string(ColumnType type, std::string_view text);
};

// 判断值是否为 NULL
[[nodiscard]] bool is_null(const Value& value) noexcept;
// 推断 Value 当前持有的逻辑类型
[[nodiscard]] ColumnType value_type(const Value& value);

// 将 Value 格式化为可显示的字符串
[[nodiscard]] std::string value_to_string(const Value& value);
// 重载 << 运算符，支持 std::cout << value
std::ostream& operator<<(std::ostream& os, const Value& value);

// 模板函数：尝试以类型 T 读取 Value
// 类型不匹配时返回 std::nullopt，而不是抛 std::bad_variant_access
template <typename T>
[[nodiscard]] std::optional<T> get_as(const Value& value) {
    // std::get_if 返回指针，失败时返回 nullptr
    if (const auto* held = std::get_if<T>(&value)) {
        return *held;  // 解引用得到实际值，装入 optional
    }
    return std::nullopt;  // 类型不匹配
}

// 比较两个 Value
// 返回 std::optional<int>：-1 小于，0 相等，1 大于，nullopt 表示无法比较（如 NULL）
[[nodiscard]] std::optional<int> compare_values(const Value& lhs, const Value& rhs);

}  // namespace cppdb
