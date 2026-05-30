#pragma once

#include "cppdb/schema.hpp"
#include "cppdb/value.hpp"

#include <optional>
#include <string_view>
#include <vector>

namespace cppdb {

// Row 表示表中的一行，绑定 schema 与对应的值
class Row {
public:
    Row() = default;
    // 构造时自动做类型转换和校验（通过 schema_.coerce_row）
    Row(Schema schema, std::vector<Value> values);

    [[nodiscard]] const Schema& schema() const noexcept { return schema_; }
    [[nodiscard]] const std::vector<Value>& values() const noexcept { return values_; }

    // 按下标访问，越界抛异常
    [[nodiscard]] const Value& at(std::size_t index) const;
    // 按列名访问，列不存在返回 nullopt（不抛异常）
    [[nodiscard]] std::optional<Value> get(std::string_view column) const noexcept;

    // 修改某一列的值，修改后重新校验整行
    void set(std::size_t index, Value value);
    void set(std::string_view column, Value value);

private:
    Schema schema_;                  // 行所遵循的表结构
    std::vector<Value> values_;      // 各列的实际值
};

}  // namespace cppdb
