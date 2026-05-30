#include "cppdb/query_parser.hpp"

#include "cppdb/exceptions.hpp"
#include "cppdb/value.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace cppdb {

// 本文件私有的字符串解析工具函数
namespace {

// 去除首尾空白
std::string trim(std::string_view text) {
    const auto begin = std::find_if_not(text.begin(), text.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto end = std::find_if_not(text.rbegin(), text.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (begin >= end) {
        return {};
    }
    return std::string(begin, end);
}

// 转大写（用于不区分大小写匹配 SQL 关键字）
std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return text;
}

// 按逗号分割列表，但忽略引号内的逗号
// 例如：1, 'a,b', 3 会分成 3 段，而不是 4 段
std::vector<std::string> split_list(std::string_view text) {
    std::vector<std::string> parts;
    std::string current;
    bool in_single_quote = false;  // 是否在单引号字符串内

    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '\'') {
            current.push_back(ch);
            // SQL 转义：两个连续单引号表示一个单引号字符
            if (in_single_quote && i + 1 < text.size() && text[i + 1] == '\'') {
                current.push_back('\'');
                ++i;
                continue;
            }
            in_single_quote = !in_single_quote;
            continue;
        }

        if (!in_single_quote && ch == ',') {
            parts.push_back(trim(current));
            current.clear();
            continue;
        }

        current.push_back(ch);
    }

    if (!current.empty()) {
        parts.push_back(trim(current));
    }
    return parts;
}

// 去掉 SQL 字符串字面量的引号，并处理 '' 转义
std::string unquote(std::string text) {
    text = trim(text);
    if (text.size() >= 2 && text.front() == '\'' && text.back() == '\'') {
        text = text.substr(1, text.size() - 2);
    }

    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\'' && i + 1 < text.size() && text[i + 1] == '\'') {
            result.push_back('\'');
            ++i;
            continue;
        }
        result.push_back(text[i]);
    }
    return result;
}

// 提取 keyword 之后的内容
std::string extract_between(std::string_view sql, std::string_view keyword) {
    const auto pos = upper(std::string(sql)).find(upper(std::string(keyword)));
    if (pos == std::string::npos) {
        return {};
    }
    return std::string(sql.substr(pos + keyword.size()));
}

// 解析比较运算符
CompareOp parse_compare_op(std::string_view text) {
    const auto normalized = trim(text);
    if (normalized == "=") return CompareOp::Eq;
    if (normalized == "!=" || normalized == "<>") return CompareOp::Ne;
    if (normalized == "<") return CompareOp::Lt;
    if (normalized == "<=") return CompareOp::Le;
    if (normalized == ">") return CompareOp::Gt;
    if (normalized == ">=") return CompareOp::Ge;
    throw QueryError("Unsupported comparison operator: " + std::string(text));
}

// 解析 SQL 字面量：NULL、字符串、布尔、浮点、整数
Value parse_literal(std::string_view text) {
    const auto trimmed = trim(text);
    if (trimmed.empty() || upper(trimmed) == "NULL") {
        return ValueFactory::make_null();
    }
    if (trimmed.size() >= 2 && trimmed.front() == '\'' && trimmed.back() == '\'') {
        return ValueFactory::make_string(unquote(std::string(trimmed)));
    }
    if (upper(trimmed) == "TRUE") return ValueFactory::make_bool(true);
    if (upper(trimmed) == "FALSE") return ValueFactory::make_bool(false);

    if (trimmed.find('.') != std::string::npos) {
        double value{};
        std::stringstream ss(trimmed);
        ss >> value;
        if (!ss.fail()) {
            return ValueFactory::make_double(value);
        }
    }

    std::int64_t value{};
    std::stringstream ss(trimmed);
    ss >> value;
    if (!ss.fail()) {
        return ValueFactory::make_int(value);
    }

    throw QueryError("Invalid literal: " + std::string(text));
}

// 解析 WHERE 子句为谓词列表
std::vector<Predicate> parse_where(std::string_view sql) {
    const auto upper_sql = upper(std::string(sql));
    const auto where_pos = upper_sql.find(" WHERE ");
    if (where_pos == std::string::npos) {
        return {};  // 无 WHERE
    }

    auto condition = trim(sql.substr(where_pos + 7));  // 7 = strlen(" WHERE ")
    const auto order_pos = upper(condition).find(" ORDER BY ");
    if (order_pos != std::string::npos) {
        condition = trim(condition.substr(0, order_pos));
    }

    std::vector<Predicate> predicates;
    for (const auto& clause : split_list(condition)) {
        std::string column;
        std::string op_token;
        std::string literal;

        // 按优先级匹配运算符（先匹配 >= 再匹配 >，避免歧义）
        if (const auto ne = clause.find("!="); ne != std::string::npos) {
            column = trim(clause.substr(0, ne));
            op_token = "!=";
            literal = trim(clause.substr(ne + 2));
        } else if (const auto ne2 = clause.find("<>"); ne2 != std::string::npos) {
            column = trim(clause.substr(0, ne2));
            op_token = "<>";
            literal = trim(clause.substr(ne2 + 2));
        } else if (const auto le = clause.find("<="); le != std::string::npos) {
            column = trim(clause.substr(0, le));
            op_token = "<=";
            literal = trim(clause.substr(le + 2));
        } else if (const auto ge = clause.find(">="); ge != std::string::npos) {
            column = trim(clause.substr(0, ge));
            op_token = ">=";
            literal = trim(clause.substr(ge + 2));
        } else if (const auto lt = clause.find('<'); lt != std::string::npos) {
            column = trim(clause.substr(0, lt));
            op_token = "<";
            literal = trim(clause.substr(lt + 1));
        } else if (const auto gt = clause.find('>'); gt != std::string::npos) {
            column = trim(clause.substr(0, gt));
            op_token = ">";
            literal = trim(clause.substr(gt + 1));
        } else if (const auto eq = clause.find('='); eq != std::string::npos) {
            column = trim(clause.substr(0, eq));
            op_token = "=";
            literal = trim(clause.substr(eq + 1));
        } else {
            throw QueryError("Invalid WHERE clause: " + clause);
        }

        // C++20 指定初始化：按成员名赋值
        predicates.push_back(Predicate{
            .column = column,
            .op = parse_compare_op(op_token),
            .value = parse_literal(literal),
        });
    }

    return predicates;
}

// 把查询结果格式化为对齐的表格文本
std::string format_query_result(const QueryResult& result) {
    if (result.rows.empty()) {
        return "(0 rows)";
    }

    // 计算每列最大宽度，用于对齐
    std::vector<std::size_t> widths(result.column_names.size(), 0);
    for (std::size_t i = 0; i < result.column_names.size(); ++i) {
        widths[i] = std::max(widths[i], result.column_names[i].size());
    }

    for (const auto& row : result.rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            widths[i] = std::max(widths[i], value_to_string(row[i]).size());
        }
    }

    std::ostringstream oss;
    // 打印表头
    for (std::size_t i = 0; i < result.column_names.size(); ++i) {
        if (i != 0) oss << " | ";
        oss << result.column_names[i];
        const auto padding = widths[i] - result.column_names[i].size();
        oss << std::string(padding, ' ');
    }
    oss << '\n';

    // 打印数据行
    for (const auto& row : result.rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i != 0) oss << " | ";
            const auto text = value_to_string(row[i]);
            oss << text;
            const auto padding = widths[i] - text.size();
            oss << std::string(padding, ' ');
        }
        oss << '\n';
    }

    oss << '(' << result.rows.size() << " rows)";
    return oss.str();
}

// 按空白分割 token（用于列定义：id INT PRIMARY KEY）
std::vector<std::string> split_tokens(std::string_view text) {
    std::vector<std::string> parts;
    std::string current;

    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch)) != 0) {
            if (!current.empty()) {
                parts.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(ch);
    }

    if (!current.empty()) {
        parts.push_back(current);
    }
    return parts;
}

// 去掉末尾的 ; ) 和空白
std::string strip_trailing_sql_tokens(std::string text) {
    while (!text.empty()) {
        const char ch = text.back();
        if (ch == ';' || ch == ')' || std::isspace(static_cast<unsigned char>(ch)) != 0) {
            text.pop_back();
            continue;
        }
        break;
    }
    return text;
}

// 解析列定义，如 "id INT PRIMARY KEY"
ColumnDef parse_column_definition(std::string_view text) {
    auto parts = split_tokens(text);
    if (parts.empty()) {
        throw QueryError("Invalid column definition");
    }

    ColumnDef column;
    column.name = parts.front();
    if (parts.size() < 2) {
        throw QueryError("Column type required for: " + column.name);
    }

    column.type = parse_column_type(parts[1]);
    for (std::size_t i = 2; i < parts.size(); ++i) {
        const auto flag = upper(parts[i]);
        if (flag == "NOT") {
            if (i + 1 < parts.size() && upper(parts[i + 1]) == "NULL") {
                column.nullable = false;
                ++i;
            }
        } else if (flag == "NULL") {
            column.nullable = true;
        } else if (flag == "PRIMARY") {
            column.primary_key = true;
            column.nullable = false;
            if (i + 1 < parts.size() && upper(parts[i + 1]) == "KEY") {
                ++i;
            }
        } else if (flag == "KEY" && i > 2 && upper(parts[i - 1]) == "PRIMARY") {
            continue;
        }
    }

    return column;
}

// 提取 SELECT 和 FROM 之间的列列表
std::string columns_before_from(std::string_view sql) {
    const auto upper_sql = upper(std::string(sql));
    const auto select_pos = upper_sql.find("SELECT");
    const auto from_pos = upper_sql.find(" FROM ");
    if (select_pos == std::string::npos || from_pos == std::string::npos || from_pos <= select_pos) {
        throw QueryError("SELECT requires FROM clause");
    }
    // 注意：必须返回 std::string，不能返回 string_view 指向临时对象（悬垂引用）
    return trim(sql.substr(select_pos + 6, from_pos - (select_pos + 6)));
}

// 提取 FROM 之后的表名（截止到 WHERE / ORDER BY）
std::string table_after_from(std::string_view sql) {
    const auto from_pos = upper(std::string(sql)).find(" FROM ");
    if (from_pos == std::string::npos) {
        throw QueryError("SELECT requires FROM clause");
    }

    const auto rest = trim(sql.substr(from_pos + 6));
    const auto upper_rest = upper(std::string(rest));
    const auto where_pos = upper_rest.find(" WHERE ");
    const auto order_pos = upper_rest.find(" ORDER BY ");
    const auto end_pos = std::min(
        where_pos == std::string::npos ? rest.size() : where_pos,
        order_pos == std::string::npos ? rest.size() : order_pos);
    return trim(rest.substr(0, end_pos));
}

}  // namespace

// ===================== QueryParser 成员实现 =====================

QueryParser::QueryParser(Database& database) : database_(database) {}

// SQL 执行入口：识别关键字并分派到对应 handler
std::string QueryParser::execute(std::string_view sql) {
    const auto trimmed = trim(sql);
    if (trimmed.empty()) {
        return {};
    }

    const auto keyword = upper(trimmed.substr(0, trimmed.find(' ')));
    if (keyword == "CREATE") {
        if (upper(trimmed).find("CREATE INDEX") == 0) {
            return handle_create_index(trimmed);
        }
        return handle_create_table(trimmed);
    }
    if (keyword == "DROP") return handle_drop_table(trimmed);
    if (keyword == "INSERT") return handle_insert(trimmed);
    if (keyword == "SELECT") return handle_select(trimmed);
    if (keyword == "UPDATE") return handle_update(trimmed);
    if (keyword == "DELETE") return handle_delete(trimmed);
    if (keyword == "SHOW") return handle_show_tables();
    if (keyword == "DESCRIBE" || keyword == "DESC") return handle_describe(trimmed);

    throw QueryError("Unsupported SQL statement");
}

std::string QueryParser::handle_create_table(std::string_view sql) {
    const auto open = sql.find('(');
    const auto close = sql.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close <= open) {
        throw QueryError("Invalid CREATE TABLE syntax");
    }

    const auto header = trim(sql.substr(0, open));
    const auto table_name = trim(extract_between(header, "TABLE"));
    if (table_name.empty()) {
        throw QueryError("Table name required");
    }

    std::vector<ColumnDef> columns;
    for (const auto& item : split_list(sql.substr(open + 1, close - open - 1))) {
        columns.push_back(parse_column_definition(item));
    }

    database_.create_table(table_name, Schema(std::move(columns)));
    return "Table created: " + table_name;
}

std::string QueryParser::handle_drop_table(std::string_view sql) {
    const auto table_name = trim(extract_between(sql, "TABLE"));
    if (table_name.empty()) {
        throw QueryError("Table name required");
    }
    database_.drop_table(table_name);
    return "Table dropped: " + table_name;
}

std::string QueryParser::handle_insert(std::string_view sql) {
    const auto into_pos = upper(std::string(sql)).find(" INTO ");
    const auto values_pos = upper(std::string(sql)).find(" VALUES ");
    if (into_pos == std::string::npos || values_pos == std::string::npos) {
        throw QueryError("Invalid INSERT syntax");
    }

    const auto table_name = trim(sql.substr(into_pos + 6, values_pos - (into_pos + 6)));
    auto values_part = strip_trailing_sql_tokens(trim(sql.substr(values_pos + 8)));
    if (!values_part.empty() && values_part.front() == '(') {
        values_part = trim(values_part.substr(1));
    }
    values_part = strip_trailing_sql_tokens(std::move(values_part));

    std::vector<Value> values;
    for (const auto& literal : split_list(values_part)) {
        values.push_back(parse_literal(literal));
    }

    database_.insert(table_name, std::move(values));
    return "1 row inserted";
}

std::string QueryParser::handle_select(std::string_view sql) {
    const auto columns_part = columns_before_from(sql);
    const auto table_name = strip_trailing_sql_tokens(table_after_from(sql));

    std::vector<std::string> columns;
    if (columns_part != "*") {
        columns = split_list(columns_part);
    } else {
        columns.push_back("*");
    }

    const auto result = database_.select(table_name, columns, parse_where(sql));
    return format_query_result(result);
}

std::string QueryParser::handle_update(std::string_view sql) {
    const auto set_pos = upper(std::string(sql)).find(" SET ");
    if (set_pos == std::string::npos) {
        throw QueryError("UPDATE requires SET clause");
    }

    const auto update_pos = upper(std::string(sql)).find("UPDATE");
    const auto table_name = trim(sql.substr(update_pos + 7, set_pos - (update_pos + 7)));
    const auto where_pos = upper(std::string(sql)).find(" WHERE ");
    const auto assignments_part = trim(sql.substr(
        set_pos + 5,
        where_pos == std::string::npos ? std::string::npos : where_pos - (set_pos + 5)));

    std::vector<std::pair<std::string, Value>> assignments;
    for (const auto& item : split_list(assignments_part)) {
        const auto eq = item.find('=');
        if (eq == std::string::npos) {
            throw QueryError("Invalid assignment: " + item);
        }
        assignments.emplace_back(trim(item.substr(0, eq)), parse_literal(trim(item.substr(eq + 1))));
    }

    const auto affected = database_.update(table_name, assignments, parse_where(sql));
    return std::to_string(affected) + " row(s) updated";
}

std::string QueryParser::handle_delete(std::string_view sql) {
    const auto from_pos = upper(std::string(sql)).find(" FROM ");
    if (from_pos == std::string::npos) {
        throw QueryError("DELETE requires FROM clause");
    }

    const auto table_name = trim(sql.substr(from_pos + 6));
    const auto affected = database_.remove(table_name, parse_where(sql));
    return std::to_string(affected) + " row(s) deleted";
}

std::string QueryParser::handle_create_index(std::string_view sql) {
    const auto on_pos = upper(std::string(sql)).find(" ON ");
    if (on_pos == std::string::npos) {
        throw QueryError("CREATE INDEX requires ON clause");
    }

    const auto index_name = trim(extract_between(sql, "INDEX"));
    const auto target = trim(sql.substr(on_pos + 4));
    const auto dot = target.find('.');
    if (dot == std::string::npos) {
        throw QueryError("Use CREATE INDEX idx ON table.column");
    }

    const auto table_name = trim(strip_trailing_sql_tokens(std::string(trim(target.substr(0, dot)))));
    const auto column_name = trim(strip_trailing_sql_tokens(std::string(trim(target.substr(dot + 1)))));
    (void)index_name;  // 当前实现未使用索引名

    database_.create_index(table_name, column_name);
    return "Index created on " + table_name + "." + column_name;
}

std::string QueryParser::handle_show_tables() {
    const auto names = database_.table_names();
    if (names.empty()) {
        return "(no tables)";
    }

    std::ostringstream oss;
    for (const auto& name : names) {
        oss << name << '\n';
    }
    return oss.str();
}

std::string QueryParser::handle_describe(std::string_view sql) {
    const auto upper_sql = upper(std::string(sql));
    const auto keyword = upper_sql.compare(0, 8, "DESCRIBE") == 0 ? std::string_view{"DESCRIBE"}
                                                                  : std::string_view{"DESC"};
    const auto keyword_pos = upper_sql.find(keyword);
    const auto table_name = trim(sql.substr(keyword_pos + keyword.size()));
    const auto& schema = database_.table(table_name).schema();

    std::ostringstream oss;
    for (const auto& column : schema.columns()) {
        oss << column.name << ' ' << to_string(column.type);
        if (column.primary_key) oss << " PRIMARY KEY";
        if (!column.nullable) oss << " NOT NULL";
        oss << '\n';
    }
    return oss.str();
}

}  // namespace cppdb
