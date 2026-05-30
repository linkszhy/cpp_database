#pragma once

#include <cstdint>      // 固定宽度整数类型 std::uint8_t
#include <string>       // std::string
#include <string_view>  // C++17 非拥有型字符串视图，避免拷贝

namespace cppdb {

// enum class：强类型枚举，不能隐式转换为整数，比传统 enum 更安全
// : std::uint8_t 指定底层类型为 1 字节，节省内存
enum class ColumnType : std::uint8_t {
    Int,     // 整数列
    Double,  // 浮点数列
    String,  // 字符串列
    Bool,    // 布尔列
};

// [[nodiscard]]：调用者不应忽略返回值，否则编译器警告
// constexpr：编译期可求值，用于常量表达式
// noexcept：承诺不抛异常，有助于编译器优化
// 将 ColumnType 转换为可读的 SQL 类型名
[[nodiscard]] constexpr std::string_view to_string(ColumnType type) noexcept {
    switch (type) {
        case ColumnType::Int: return "INT";
        case ColumnType::Double: return "DOUBLE";
        case ColumnType::String: return "STRING";
        case ColumnType::Bool: return "BOOL";
    }
    return "UNKNOWN";  // 防御性默认值（理论上不会到达）
}

// 从字符串（如 "INT"）解析为 ColumnType，实现在 value.cpp
[[nodiscard]] ColumnType parse_column_type(std::string_view text);

// WHERE 子句中的比较运算符
enum class CompareOp : std::uint8_t {
    Eq,  // 等于 =
    Ne,  // 不等于 != 或 <>
    Lt,  // 小于 <
    Le,  // 小于等于 <=
    Gt,  // 大于 >
    Ge,  // 大于等于 >=
};

// 将比较运算符转换为符号字符串
[[nodiscard]] constexpr std::string_view to_string(CompareOp op) noexcept {
    switch (op) {
        case CompareOp::Eq: return "=";
        case CompareOp::Ne: return "!=";
        case CompareOp::Lt: return "<";
        case CompareOp::Le: return "<=";
        case CompareOp::Gt: return ">";
        case CompareOp::Ge: return ">=";
    }
    return "?";
}

}  // namespace cppdb
