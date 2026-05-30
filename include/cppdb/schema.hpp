#pragma once

#include "cppdb/types.hpp"
#include "cppdb/value.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cppdb {

// 单列的定义（元数据）
struct ColumnDef {
    std::string name;              // 列名
    ColumnType type{};             // 列类型，{} 表示默认初始化
    bool nullable{true};           // 是否允许 NULL，默认允许
    bool primary_key{false};       // 是否为主键，默认否
};

// 表结构：管理所有列的定义，并负责校验行数据
class Schema {
public:
    Schema() = default;  // 默认构造：Rule of Zero 风格
    // explicit 防止 vector 隐式转换为 Schema
    explicit Schema(std::vector<ColumnDef> columns);

    // noexcept 成员函数承诺不抛异常
    [[nodiscard]] std::size_t column_count() const noexcept { return columns_.size(); }
    [[nodiscard]] const std::vector<ColumnDef>& columns() const noexcept { return columns_; }

    // 按列名查找列索引，找不到返回 nullopt
    [[nodiscard]] std::optional<std::size_t> index_of(std::string_view name) const noexcept;
    // 按索引访问列定义，越界抛 SchemaError
    [[nodiscard]] const ColumnDef& at(std::size_t index) const;
    // 判断列是否存在
    [[nodiscard]] bool has_column(std::string_view name) const noexcept;

    // 校验一行数据是否符合 schema 约束（列数、NOT NULL 等）
    void validate_row(const std::vector<Value>& values) const;
    // 类型转换 + 校验，返回规范化后的行数据
    [[nodiscard]] std::vector<Value> coerce_row(std::vector<Value> values) const;

private:
    std::vector<ColumnDef> columns_;  // 所有列的定义，顺序即存储顺序
};

}  // namespace cppdb
