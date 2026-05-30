#pragma once

#include "cppdb/database.hpp"

#include <string>
#include <string_view>

namespace cppdb {

// SQL 解析器：把字符串 SQL 翻译成对 Database 的方法调用
class QueryParser {
public:
    // 持有 Database 的引用（非拥有），生命周期由调用方保证
    explicit QueryParser(Database& database);

    // 执行一条 SQL，返回人类可读的执行结果字符串
    [[nodiscard]] std::string execute(std::string_view sql);

private:
    Database& database_;  // 引用成员：QueryParser 不拥有 Database

    // 各 SQL 语句类型的处理函数（分派到具体 handler）
    [[nodiscard]] std::string handle_create_table(std::string_view sql);
    [[nodiscard]] std::string handle_drop_table(std::string_view sql);
    [[nodiscard]] std::string handle_insert(std::string_view sql);
    [[nodiscard]] std::string handle_select(std::string_view sql);
    [[nodiscard]] std::string handle_update(std::string_view sql);
    [[nodiscard]] std::string handle_delete(std::string_view sql);
    [[nodiscard]] std::string handle_create_index(std::string_view sql);
    [[nodiscard]] std::string handle_show_tables();
    [[nodiscard]] std::string handle_describe(std::string_view sql);
};

}  // namespace cppdb
