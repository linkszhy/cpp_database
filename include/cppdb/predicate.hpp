#pragma once

#include "cppdb/row.hpp"
#include "cppdb/types.hpp"
#include "cppdb/value.hpp"

#include <functional>  // std::function 类型擦除的可调用对象包装器
#include <optional>
#include <string>
#include <vector>

namespace cppdb {

// WHERE 子句中的一个条件，例如 age >= 18
struct Predicate {
    std::string column;           // 列名
    CompareOp op{CompareOp::Eq};  // 比较运算符，默认为等于
    Value value;                  // 比较目标值
};

// 对单行数据评估一个谓词是否成立
[[nodiscard]] bool evaluate_predicate(const Row& row, const Predicate& predicate);

// RowFilter 是"行过滤器"的类型别名
// 可持有普通函数、lambda、函数对象等（多态）
using RowFilter = std::function<bool(const Row&)>;

// 将多个谓词组合成一个过滤器（AND 关系）
[[nodiscard]] RowFilter make_filter(const std::vector<Predicate>& predicates);

}  // namespace cppdb
