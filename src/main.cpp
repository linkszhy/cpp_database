#include "cppdb/database.hpp"
#include "cppdb/exceptions.hpp"
#include "cppdb/query_parser.hpp"
#include "cppdb/storage.hpp"

#include <filesystem>
#include <iostream>
#include <string>

// 匿名命名空间：本文件私有的辅助函数
namespace {

// 打印程序启动横幅和使用说明
void print_banner() {
    std::cout << "========================================\n";
    std::cout << "  cpp_database - 现代 C++ 学习型数据库\n";
    std::cout << "========================================\n";
    std::cout << "输入 SQL 语句，以分号结尾。特殊命令:\n";
    std::cout << "  .tables   列出所有表\n";
    std::cout << "  .save     保存到磁盘\n";
    std::cout << "  .load     从磁盘加载\n";
    std::cout << "  .demo     加载示例数据\n";
    std::cout << "  .help     显示帮助\n";
    std::cout << "  .quit     退出\n";
    std::cout << "----------------------------------------\n";
}

// 打印 SQL 示例
void print_help() {
    std::cout <<
        "示例 SQL:\n"
        "  CREATE TABLE users (id INT PRIMARY KEY, name STRING NOT NULL, age INT);\n"
        "  INSERT INTO users VALUES (1, 'Alice', 25);\n"
        "  SELECT * FROM users WHERE age >= 18;\n"
        "  UPDATE users SET age = 26 WHERE name = 'Alice';\n"
        "  CREATE INDEX idx ON users.id;\n"
        "  DELETE FROM users WHERE id = 1;\n"
        "  DESCRIBE users;\n";
}

// 执行一组预置 SQL，用于快速体验
void load_demo(cppdb::QueryParser& parser) {
    const char* statements[] = {
        "CREATE TABLE users (id INT PRIMARY KEY, name STRING NOT NULL, age INT, active BOOL);",
        "CREATE TABLE orders (id INT PRIMARY KEY, user_id INT, amount DOUBLE);",
        "INSERT INTO users VALUES (1, 'Alice', 25, true);",
        "INSERT INTO users VALUES (2, 'Bob', 17, false);",
        "INSERT INTO users VALUES (3, 'Carol', 30, true);",
        "INSERT INTO orders VALUES (100, 1, 199.5);",
        "INSERT INTO orders VALUES (101, 3, 42.0);",
        "CREATE INDEX idx ON users.id;",
    };

    for (const auto* sql : statements) {
        try {
            std::cout << parser.execute(sql) << '\n';
        } catch (const cppdb::DatabaseError& ex) {
            std::cout << "Skipped: " << ex.what() << '\n';  // 重复执行 demo 时跳过错误
        }
    }
}

}  // namespace

int main() {
    using namespace cppdb;  // 简化代码，省去 cppdb:: 前缀

    // 数据库文件保存在当前工作目录
    const auto data_path = std::filesystem::current_path() / "database.cppdb";
    Database database;              // 内存中的数据库
    Storage storage(data_path);     // 持久化层
    QueryParser parser(database);   // parser 持有 database 的引用

    storage.load(database);  // 启动时尝试从磁盘恢复
    print_banner();

    std::string line;       // 当前读入的一行
    std::string statement;  // 累积的多行 SQL（直到遇到分号）

    // REPL 主循环：Read-Eval-Print Loop
    while (true) {
        std::cout << (statement.empty() ? "cppdb> " : "   -> ");  // 多行续行提示符
        if (!std::getline(std::cin, line)) {
            break;  // EOF（Ctrl+D / 管道结束）
        }

        // 处理以 '.' 开头的元命令（非 SQL）
        if (statement.empty()) {
            const auto trimmed = line;
            if (trimmed == ".quit" || trimmed == ".exit") {
                break;
            }
            if (trimmed == ".help") {
                print_help();
                continue;
            }
            if (trimmed == ".tables") {
                std::cout << parser.execute("SHOW TABLES") << '\n';
                continue;
            }
            if (trimmed == ".save") {
                storage.save(database);
                std::cout << "Saved to " << storage.path() << '\n';
                continue;
            }
            if (trimmed == ".load") {
                database = Database{};  // 赋值清空内存数据库（parser 的引用仍有效）
                storage.load(database);
                std::cout << "Loaded from " << storage.path() << '\n';
                continue;
            }
            if (trimmed == ".demo") {
                load_demo(parser);
                continue;
            }
        }

        // 累积多行输入
        if (!line.empty()) {
            if (!statement.empty()) {
                statement.push_back(' ');  // 行间加空格
            }
            statement += line;
        }

        if (statement.empty()) {
            continue;
        }

        // 等到分号才执行（支持多行 SQL）
        if (statement.back() != ';') {
            continue;
        }

        statement.pop_back();  // 去掉结尾分号
        try {
            const auto result = parser.execute(statement);
            if (!result.empty()) {
                std::cout << result << '\n';
            }
        } catch (const DatabaseError& ex) {
            std::cerr << "Error: " << ex.what() << '\n';
        } catch (const std::exception& ex) {
            std::cerr << "Error: " << ex.what() << '\n';  // 兜底捕获其他标准异常
        }

        statement.clear();
    }

    std::cout << "Bye.\n";
    return 0;
}
