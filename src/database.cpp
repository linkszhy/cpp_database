#include "cppdb/database.hpp"

#include "cppdb/exceptions.hpp"

#include <algorithm>  // std::sort

namespace cppdb {

// 创建新表：表名唯一，schema 定义列结构
void Database::create_table(std::string name, Schema schema) {
    if (tables_.find(name) != tables_.end()) {  // 检查表名是否已存在
        throw SchemaError("Table already exists: " + name);
    }

    // make_unique 在堆上创建 Table，返回 unique_ptr（独占所有权）
    auto table = std::make_unique<Table>(std::move(schema));
    table->set_name(name);
    // emplace 原地构造 map 元素，避免临时对象
    tables_.emplace(std::move(name), std::move(table));
}

// 删除表
void Database::drop_table(std::string_view name) {
    // erase 返回删除的元素个数，0 表示不存在
    if (!tables_.erase(std::string(name))) {
        throw SchemaError("Table does not exist: " + std::string(name));
    }
}

// 检查表是否存在（noexcept：查找失败也不抛异常）
bool Database::has_table(std::string_view name) const noexcept {
    return tables_.find(std::string(name)) != tables_.end();
}

// 非常量访问：返回可修改的 Table 引用
Table& Database::table(std::string_view name) {
    const auto it = tables_.find(std::string(name));
    if (it == tables_.end()) {
        throw SchemaError("Table does not exist: " + std::string(name));
    }
    return *it->second;  // 解引用 unique_ptr 得到 Table&
}

// 常量访问：用于 const Database 对象
const Table& Database::table(std::string_view name) const {
    const auto it = tables_.find(std::string(name));
    if (it == tables_.end()) {
        throw SchemaError("Table does not exist: " + std::string(name));
    }
    return *it->second;
}

// 获取所有表名，按字母序排序
std::vector<std::string> Database::table_names() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());  // 预分配，避免多次扩容
    // 结构化绑定：拆解 pair<const string, unique_ptr<Table>>
    for (const auto& [name, table] : tables_) {
        (void)table;  // 显式标记未使用，消除编译器警告
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

// 以下方法都是"按表名转发"到对应 Table 的便捷接口

void Database::insert(std::string_view table_name, std::vector<Value> values) {
    table(table_name).insert(std::move(values));  // move 避免拷贝整行数据
}

QueryResult Database::select(std::string_view table_name,
                             const std::vector<std::string>& columns,
                             const std::vector<Predicate>& where) const {
    return table(table_name).select(columns, where);
}

std::size_t Database::update(std::string_view table_name,
                             const std::vector<std::pair<std::string, Value>>& assignments,
                             const std::vector<Predicate>& where) {
    return table(table_name).update(assignments, where);
}

std::size_t Database::remove(std::string_view table_name, const std::vector<Predicate>& where) {
    return table(table_name).remove(where);
}

void Database::create_index(std::string_view table_name, std::string_view column_name) {
    table(table_name).create_index(column_name);
}

}  // namespace cppdb
