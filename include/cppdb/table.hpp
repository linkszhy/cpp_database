#pragma once

#include "cppdb/index.hpp"
#include "cppdb/predicate.hpp"
#include "cppdb/row.hpp"
#include "cppdb/schema.hpp"

#include <memory>        // std::unique_ptr 独占所有权智能指针
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cppdb {

// SELECT 查询的返回结果
struct QueryResult {
    std::vector<std::string> column_names;   // 结果集的列名
    std::vector<std::vector<Value>> rows;   // 结果集的行数据
};

// Table 类：一张表，负责 CRUD 和索引管理
class Table {
public:
    explicit Table(Schema schema);

    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    void set_name(std::string name) { name_ = std::move(name); }  // 移动赋值，避免拷贝

    [[nodiscard]] const Schema& schema() const noexcept { return schema_; }
    [[nodiscard]] std::size_t row_count() const noexcept { return rows_.size(); }

    // 两种插入方式：Row 对象 或 原始值向量
    void insert(Row row);
    void insert(std::vector<Value> values);

    // 查询：指定列和 WHERE 条件，默认 where 为空表示不过滤
    [[nodiscard]] QueryResult select(
        const std::vector<std::string>& columns,
        const std::vector<Predicate>& where = {}) const;

    // 更新：assignments 是要修改的列和新值，where 是过滤条件
    [[nodiscard]] std::size_t update(
        const std::vector<std::pair<std::string, Value>>& assignments,
        const std::vector<Predicate>& where);

    // 删除满足条件的行，返回删除行数
    [[nodiscard]] std::size_t remove(const std::vector<Predicate>& where);

    // 在指定列上创建哈希索引
    void create_index(std::string_view column_name);
    [[nodiscard]] bool has_index(std::string_view column_name) const noexcept;

    // 暴露原始行数据，供 Storage 序列化使用
    [[nodiscard]] const std::vector<std::vector<Value>>& raw_rows() const noexcept {
        return rows_;
    }

    // 从磁盘加载时批量导入行
    void load_rows(std::vector<std::vector<Value>> rows);

private:
    std::string name_;                                              // 表名
    Schema schema_;                                                 // 表结构
    std::vector<std::vector<Value>> rows_;                          // 所有行数据
    // 列名 -> 索引对象；unique_ptr 表示 Table 独占索引的所有权
    std::unordered_map<std::string, std::unique_ptr<HashIndex>> indexes_;

    // 主键唯一性检查；skip_row 用于 UPDATE 时跳过当前行
    void validate_primary_key(const std::vector<Value>& values, std::optional<std::size_t> skip_row) const;
    void update_indexes_after_erase(std::size_t erased_row_id);
};

}  // namespace cppdb
