#include "cppdb/table.hpp"

#include "cppdb/exceptions.hpp"

#include <algorithm>    // std::remove, std::all_of
#include <sstream>
#include <unordered_set>  // 哈希集合，用于检测重复列名

namespace cppdb {

namespace {

// 把 Value 转成字符串作为哈希索引的键
std::string index_key_from_value(const Value& value) {
    return value_to_string(value);
}

}  // namespace

// ===================== Schema 实现 =====================

// 构造 schema 时检查列名非空且不重复
Schema::Schema(std::vector<ColumnDef> columns) : columns_(std::move(columns)) {
    std::unordered_set<std::string> seen;
    for (const auto& column : columns_) {
        if (column.name.empty()) {
            throw SchemaError("Column name cannot be empty");
        }
        // insert 返回 pair<iterator, bool>，.second 为 false 表示已存在
        if (!seen.insert(column.name).second) {
            throw SchemaError("Duplicate column name: " + column.name);
        }
    }
}

// 按列名线性查找索引（列数少时足够；大表可用 map 优化）
std::optional<std::size_t> Schema::index_of(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (columns_[i].name == name) {
            return i;
        }
    }
    return std::nullopt;
}

const ColumnDef& Schema::at(std::size_t index) const {
    if (index >= columns_.size()) {
        throw SchemaError("Column index out of range");
    }
    return columns_[index];
}

bool Schema::has_column(std::string_view name) const noexcept {
    return index_of(name).has_value();
}

// 校验行：列数匹配 + NOT NULL 约束
void Schema::validate_row(const std::vector<Value>& values) const {
    if (values.size() != columns_.size()) {
        throw SchemaError("Row column count mismatch");
    }

    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (!columns_[i].nullable && is_null(values[i])) {
            throw SchemaError("Column '" + columns_[i].name + "' cannot be NULL");
        }
    }
}

// 类型强制转换：如 int 自动提升为 double
std::vector<Value> Schema::coerce_row(std::vector<Value> values) const {
    if (values.size() != columns_.size()) {
        throw SchemaError("Row column count mismatch");
    }

    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (is_null(values[i])) {
            continue;  // NULL 不做类型转换
        }

        const auto expected = columns_[i].type;
        const auto actual = value_type(values[i]);
        if (expected == actual) {
            continue;  // 类型已匹配
        }

        // 允许 int -> double 的隐式拓宽
        if (expected == ColumnType::Double && actual == ColumnType::Int) {
            const auto integer = std::get<std::int64_t>(values[i]);
            values[i] = ValueFactory::make_double(static_cast<double>(integer));
            continue;
        }

        throw SchemaError("Type mismatch for column '" + columns_[i].name + "'");
    }

    validate_row(values);
    return values;
}

// ===================== Row 实现 =====================

// 构造 Row 时通过 coerce_row 完成类型转换和校验
Row::Row(Schema schema, std::vector<Value> values)
    : schema_(std::move(schema)), values_(schema_.coerce_row(std::move(values))) {}

const Value& Row::at(std::size_t index) const {
    return values_.at(index);  // 越界抛 std::out_of_range
}

std::optional<Value> Row::get(std::string_view column) const noexcept {
    const auto index = schema_.index_of(column);
    if (!index) {
        return std::nullopt;
    }
    return values_[*index];
}

void Row::set(std::size_t index, Value value) {
    values_.at(index) = std::move(value);
    schema_.validate_row(values_);  // 修改后重新校验
}

void Row::set(std::string_view column, Value value) {
    const auto index = schema_.index_of(column);
    if (!index) {
        throw SchemaError("Unknown column: " + std::string(column));
    }
    set(*index, std::move(value));
}

// ===================== HashIndex 实现 =====================

HashIndex::HashIndex(std::size_t column_index) : column_index_(column_index) {}

// 清空后逐行重建
void HashIndex::rebuild(const std::vector<std::vector<Value>>& rows) {
    buckets_.clear();
    for (std::size_t row_id = 0; row_id < rows.size(); ++row_id) {
        on_insert(row_id, rows[row_id]);
    }
}

void HashIndex::on_insert(std::size_t row_id, const std::vector<Value>& row) {
    const auto key = index_key_from_value(row[column_index_]);
    buckets_[key].push_back(row_id);  // 同一键可对应多行（非唯一索引）
}

void HashIndex::on_delete(std::size_t row_id, const std::vector<Value>& row) {
    const auto key = index_key_from_value(row[column_index_]);
    auto it = buckets_.find(key);
    if (it == buckets_.end()) {
        return;
    }

    auto& bucket = it->second;
    // erase-remove 惯用法：先移到末尾再删除
    bucket.erase(std::remove(bucket.begin(), bucket.end(), row_id), bucket.end());
    if (bucket.empty()) {
        buckets_.erase(it);  // 空桶清理掉
    }
}

std::vector<std::size_t> HashIndex::lookup(const Value& key) const {
    const auto it = buckets_.find(index_key_from_value(key));
    if (it == buckets_.end()) {
        return {};
    }
    return it->second;
}

// ===================== Table 实现 =====================

Table::Table(Schema schema) : schema_(std::move(schema)) {}

// 检查主键列的值是否与已有行冲突
void Table::validate_primary_key(const std::vector<Value>& values,
                                 std::optional<std::size_t> skip_row) const {
    for (std::size_t i = 0; i < schema_.column_count(); ++i) {
        if (!schema_.at(i).primary_key) {
            continue;
        }

        for (std::size_t row_id = 0; row_id < rows_.size(); ++row_id) {
            if (skip_row && *skip_row == row_id) {
                continue;  // UPDATE 时跳过正在更新的那一行
            }
            if (compare_values(rows_[row_id][i], values[i]) == 0) {
                throw SchemaError("Primary key violation on column '" + schema_.at(i).name + "'");
            }
        }
    }
}

void Table::insert(Row row) {
    if (row.schema().column_count() != schema_.column_count()) {
        throw SchemaError("Schema mismatch on insert");
    }
    insert(row.values());
}

void Table::insert(std::vector<Value> values) {
    values = schema_.coerce_row(std::move(values));  // 类型转换 + 校验
    validate_primary_key(values, std::nullopt);

    const auto row_id = rows_.size();  // 新行的行号
    rows_.push_back(std::move(values));

    // 更新所有已建索引
    for (const auto& [column_name, index] : indexes_) {
        (void)column_name;
        index->on_insert(row_id, rows_.back());
    }
}

QueryResult Table::select(const std::vector<std::string>& columns,
                          const std::vector<Predicate>& where) const {
    QueryResult result;

    std::vector<std::size_t> projection;  // 要输出的列索引
    if (columns.empty() || (columns.size() == 1 && columns[0] == "*")) {
        // SELECT * ：投影所有列
        for (std::size_t i = 0; i < schema_.column_count(); ++i) {
            projection.push_back(i);
            result.column_names.push_back(schema_.at(i).name);
        }
    } else {
        for (const auto& column : columns) {
            const auto index = schema_.index_of(column);
            if (!index) {
                throw QueryError("Unknown column in SELECT: " + column);
            }
            projection.push_back(*index);
            result.column_names.push_back(column);
        }
    }

    const auto filter = make_filter(where);  // 把谓词列表变成可调用过滤器
    for (std::size_t row_id = 0; row_id < rows_.size(); ++row_id) {
        const Row row(schema_, rows_[row_id]);
        if (!filter(row)) {
            continue;  // 不满足 WHERE 条件，跳过
        }

        std::vector<Value> projected;
        projected.reserve(projection.size());
        for (const auto index : projection) {
            projected.push_back(rows_[row_id][index]);
        }
        result.rows.push_back(std::move(projected));
    }

    return result;
}

std::size_t Table::update(const std::vector<std::pair<std::string, Value>>& assignments,
                          const std::vector<Predicate>& where) {
    const auto filter = make_filter(where);
    std::size_t affected = 0;

    for (std::size_t row_id = 0; row_id < rows_.size(); ++row_id) {
        Row row(schema_, rows_[row_id]);
        if (!filter(row)) {
            continue;
        }

        const auto old_row = rows_[row_id];  // 保存旧行，用于更新索引
        for (const auto& [column_name, value] : assignments) {
            row.set(column_name, value);
        }

        validate_primary_key(row.values(), row_id);
        rows_[row_id] = row.values();

        // 索引增量更新：先删旧映射，再加新映射
        for (auto& [column_name, index] : indexes_) {
            (void)column_name;
            index->on_delete(row_id, old_row);
            index->on_insert(row_id, rows_[row_id]);
        }

        ++affected;
    }

    return affected;
}

std::size_t Table::remove(const std::vector<Predicate>& where) {
    const auto filter = make_filter(where);
    std::vector<std::vector<Value>> kept;
    kept.reserve(rows_.size());

    for (std::size_t row_id = 0; row_id < rows_.size(); ++row_id) {
        const Row row(schema_, rows_[row_id]);
        if (!filter(row)) {
            kept.push_back(rows_[row_id]);  // 不满足删除条件，保留
        }
    }

    const auto removed = rows_.size() - kept.size();
    rows_ = std::move(kept);  // 移动赋值，原 rows_ 被清空

    // 删除后行号变化，简单起见全量重建索引
    for (auto& [column_name, index] : indexes_) {
        (void)column_name;
        index->rebuild(rows_);
    }

    return removed;
}

void Table::create_index(std::string_view column_name) {
    const auto index = schema_.index_of(column_name);
    if (!index) {
        throw SchemaError("Cannot index unknown column: " + std::string(column_name));
    }

    auto hash_index = std::make_unique<HashIndex>(*index);
    hash_index->rebuild(rows_);
    indexes_.emplace(std::string(column_name), std::move(hash_index));
}

bool Table::has_index(std::string_view column_name) const noexcept {
    return indexes_.find(std::string(column_name)) != indexes_.end();
}

void Table::load_rows(std::vector<std::vector<Value>> rows) {
    rows_.clear();
    for (auto& row : rows) {
        insert(std::move(row));  // 复用 insert 的校验逻辑
    }
}

void Table::update_indexes_after_erase(std::size_t erased_row_id) {
    for (auto& [column_name, index] : indexes_) {
        (void)column_name;
        index->rebuild(rows_);
    }
    (void)erased_row_id;
}

// ===================== Predicate 实现 =====================

bool evaluate_predicate(const Row& row, const Predicate& predicate) {
    const auto value = row.get(predicate.column);
    if (!value) {
        return false;  // 列不存在视为不匹配
    }

    const auto ordering = compare_values(*value, predicate.value);
    switch (predicate.op) {
        case CompareOp::Eq:
            return ordering && *ordering == 0;
        case CompareOp::Ne:
            return !ordering || *ordering != 0;  // 无法比较也视为不等
        case CompareOp::Lt:
            return ordering && *ordering < 0;
        case CompareOp::Le:
            return ordering && *ordering <= 0;
        case CompareOp::Gt:
            return ordering && *ordering > 0;
        case CompareOp::Ge:
            return ordering && *ordering >= 0;
    }
    return false;
}

RowFilter make_filter(const std::vector<Predicate>& predicates) {
    if (predicates.empty()) {
        return [](const Row&) { return true; };  // 无 WHERE 条件，全部通过
    }

    // lambda 按值捕获 predicates，返回组合过滤器
    return [predicates](const Row& row) {
        return std::all_of(predicates.begin(), predicates.end(), [&](const Predicate& predicate) {
            return evaluate_predicate(row, predicate);
        });
    };
}

}  // namespace cppdb
