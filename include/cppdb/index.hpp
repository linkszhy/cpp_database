#pragma once

#include "cppdb/value.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>  // 哈希表，平均 O(1) 查找
#include <vector>

namespace cppdb {

// 基于哈希表的简易索引：列值 -> 行号列表
// 演示 unordered_map 在数据库索引场景中的基本用法
class HashIndex {
public:
    // column_index：要索引的列在行中的下标
    explicit HashIndex(std::size_t column_index);

    // 全量重建索引（删除行后常用）
    void rebuild(const std::vector<std::vector<Value>>& rows);
    // 插入一行时增量更新索引
    void on_insert(std::size_t row_id, const std::vector<Value>& row);
    // 删除/更新一行时从索引中移除旧映射
    void on_delete(std::size_t row_id, const std::vector<Value>& row);

    // 按 key 查找匹配的行号列表
    [[nodiscard]] std::vector<std::size_t> lookup(const Value& key) const;

private:
    std::size_t column_index_{0};  // 被索引列的下标
    // 哈希桶：键是值的字符串形式，值是拥有该键的所有行号
    std::unordered_map<std::string, std::vector<std::size_t>> buckets_;
};

}  // namespace cppdb
