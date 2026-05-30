#pragma once

#include "cppdb/predicate.hpp"
#include "cppdb/table.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cppdb {

// Database 类：管理多张表，是应用层的顶层数据容器
class Database {
public:
    Database() = default;

    void create_table(std::string name, Schema schema);
    void drop_table(std::string_view name);

    [[nodiscard]] bool has_table(std::string_view name) const noexcept;
    // 非常量版本：允许修改表
    [[nodiscard]] Table& table(std::string_view name);
    // 常量版本：只读访问，常量对象只能调用此版本
    [[nodiscard]] const Table& table(std::string_view name) const;

    [[nodiscard]] std::vector<std::string> table_names() const;

    // 以下方法是对 Table 方法的便捷封装，按表名转发调用
    void insert(std::string_view table_name, std::vector<Value> values);
    [[nodiscard]] QueryResult select(
        std::string_view table_name,
        const std::vector<std::string>& columns,
        const std::vector<Predicate>& where = {}) const;

    [[nodiscard]] std::size_t update(
        std::string_view table_name,
        const std::vector<std::pair<std::string, Value>>& assignments,
        const std::vector<Predicate>& where);

    [[nodiscard]] std::size_t remove(
        std::string_view table_name,
        const std::vector<Predicate>& where);

    void create_index(std::string_view table_name, std::string_view column_name);

private:
    // 表名 -> 表对象；unique_ptr 自动管理 Table 的生命周期
    std::unordered_map<std::string, std::unique_ptr<Table>> tables_;
};

}  // namespace cppdb
