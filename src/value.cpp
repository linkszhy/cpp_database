#include "cppdb/value.hpp"

#include "cppdb/exceptions.hpp"

#include <algorithm>  // std::find_if_not, std::transform
#include <cctype>     // std::isspace, std::toupper
#include <cmath>
#include <sstream>    // std::stringstream 字符串流解析

namespace cppdb {

// 匿名命名空间：内部链接，仅供本文件使用
namespace {

// 去除字符串首尾空白，返回新字符串
std::string trim_copy(std::string_view text) {
    // 从前向后找第一个非空白字符
    const auto begin = std::find_if_not(text.begin(), text.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;  // unsigned char 避免 char 负值导致未定义行为
    });
    // 从后向前找第一个非空白字符（反向迭代器）
    const auto end = std::find_if_not(text.rbegin(), text.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();  // .base() 将反向迭代器转回正向迭代器
    if (begin >= end) {
        return {};  // 全是空白，返回空串
    }
    return std::string(begin, end);  // 用迭代器区间构造 string
}

// 将字符串全部转为大写
std::string upper_copy(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return text;
}

}  // namespace

// 把 "INT"、"double" 等文本解析为 ColumnType
ColumnType parse_column_type(std::string_view text) {
    const auto normalized = upper_copy(trim_copy(text));  // 去空白 + 大写后比较
    if (normalized == "INT") return ColumnType::Int;
    if (normalized == "DOUBLE" || normalized == "FLOAT") return ColumnType::Double;
    if (normalized == "STRING" || normalized == "TEXT") return ColumnType::String;
    if (normalized == "BOOL" || normalized == "BOOLEAN") return ColumnType::Bool;
    throw SchemaError("Unknown column type: " + std::string(text));
}

// 根据列类型，把字符串解析为对应 Value
Value ValueFactory::from_string(ColumnType type, std::string_view text) {
    const auto trimmed = trim_copy(text);
    // 空串或 "NULL" 都表示空值
    if (trimmed.empty() || upper_copy(trimmed) == "NULL") {
        return make_null();
    }

    switch (type) {
        case ColumnType::Int: {
            std::int64_t value{};           // {} 零初始化
            std::stringstream ss(trimmed);  // 用流解析数字
            ss >> value;
            if (ss.fail()) {  // 解析失败
                throw SchemaError("Invalid INT literal: " + std::string(text));
            }
            return make_int(value);
        }
        case ColumnType::Double: {
            double value{};
            std::stringstream ss(trimmed);
            ss >> value;
            if (ss.fail()) {
                throw SchemaError("Invalid DOUBLE literal: " + std::string(text));
            }
            return make_double(value);
        }
        case ColumnType::String:
            return make_string(trimmed);  // 字符串列直接存储
        case ColumnType::Bool: {
            const auto normalized = upper_copy(trimmed);
            if (normalized == "TRUE" || normalized == "1") return make_bool(true);
            if (normalized == "FALSE" || normalized == "0") return make_bool(false);
            throw SchemaError("Invalid BOOL literal: " + std::string(text));
        }
    }
    throw SchemaError("Unsupported column type");
}

// 用 std::holds_alternative 判断 variant 当前是否持有 monostate（NULL）
bool is_null(const Value& value) noexcept {
    return std::holds_alternative<std::monostate>(value);
}

// 根据 variant 中实际持有的类型，返回逻辑列类型
ColumnType value_type(const Value& value) {
    if (std::holds_alternative<std::monostate>(value)) return ColumnType::Int;  // NULL 无具体类型
    if (std::holds_alternative<std::int64_t>(value)) return ColumnType::Int;
    if (std::holds_alternative<double>(value)) return ColumnType::Double;
    if (std::holds_alternative<std::string>(value)) return ColumnType::String;
    return ColumnType::Bool;
}

// 用 std::visit 对 variant 中当前类型进行分发处理
std::string value_to_string(const Value& value) {
    return std::visit(
        [](const auto& held) -> std::string {
            using T = std::decay_t<decltype(held)>;  // 去掉引用/const，得到真实类型
            if constexpr (std::is_same_v<T, std::monostate>) {
                return "NULL";
            } else if constexpr (std::is_same_v<T, bool>) {
                return held ? "true" : "false";
            } else if constexpr (std::is_same_v<T, std::string>) {
                return held;
            } else {
                std::ostringstream oss;
                oss << held;  // 数值类型通过流输出
                return oss.str();
            }
        },
        value);
}

// 重载输出运算符，方便调试打印
std::ostream& operator<<(std::ostream& os, const Value& value) {
    os << value_to_string(value);
    return os;  // 返回 os 以支持链式输出
}

namespace {

// 尝试把 Value 转为 double，用于 int 与 double 的跨类型比较
std::optional<double> as_numeric(const Value& value) {
    if (const auto* integer = std::get_if<std::int64_t>(&value)) {
        return static_cast<double>(*integer);
    }
    if (const auto* real = std::get_if<double>(&value)) {
        return *real;
    }
    return std::nullopt;  // 非数值类型
}

}  // namespace

// 三路比较：lhs < rhs 返回 -1，相等返回 0，lhs > rhs 返回 1
std::optional<int> compare_values(const Value& lhs, const Value& rhs) {
    // NULL 与任何值比较都返回 nullopt（SQL 中 NULL 比较结果为 UNKNOWN）
    if (is_null(lhs) || is_null(rhs)) {
        return std::nullopt;
    }

    // 两值 variant 索引相同，说明持有相同类型
    if (lhs.index() == rhs.index()) {
        switch (lhs.index()) {
            case 0:  // monostate
                return std::nullopt;
            case 1: {  // int64_t
                const auto left = std::get<std::int64_t>(lhs);
                const auto right = std::get<std::int64_t>(rhs);
                if (left < right) return -1;
                if (left > right) return 1;
                return 0;
            }
            case 2: {  // double
                const auto left = std::get<double>(lhs);
                const auto right = std::get<double>(rhs);
                if (left < right) return -1;
                if (left > right) return 1;
                return 0;
            }
            case 3: {  // string
                const auto& left = std::get<std::string>(lhs);
                const auto& right = std::get<std::string>(rhs);
                if (left < right) return -1;
                if (left > right) return 1;
                return 0;
            }
            case 4: {  // bool
                const auto left = std::get<bool>(lhs);
                const auto right = std::get<bool>(rhs);
                if (left == right) return 0;
                return left ? 1 : -1;  // true > false
            }
            default:
                return std::nullopt;
        }
    }

    // 类型不同但都是数值时，提升到 double 比较
    const auto left_num = as_numeric(lhs);
    const auto right_num = as_numeric(rhs);
    if (left_num && right_num) {
        if (*left_num < *right_num) return -1;
        if (*left_num > *right_num) return 1;
        return 0;
    }

    return std::nullopt;  // 不同类型且无法提升，无法比较
}

}  // namespace cppdb
