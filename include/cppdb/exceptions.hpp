// 防止头文件被重复包含（Include Guard 的另一种现代写法）
#pragma once

// 引入标准异常基类 std::runtime_error
#include <stdexcept>
// 引入 std::string 用于存储错误信息
#include <string>

// 项目命名空间，避免与其他库的类名冲突
namespace cppdb {

// 数据库相关错误的基类，继承自 std::runtime_error
// 使用继承可以按错误类型分别 catch，便于分层处理
class DatabaseError : public std::runtime_error {
public:
    // explicit 防止隐式从 string 转换为 DatabaseError
    // std::move 转移字符串所有权，避免不必要的拷贝
    explicit DatabaseError(std::string message)
        : std::runtime_error(std::move(message)) {}
};

// 表结构/列定义相关错误（如列名重复、类型不匹配）
class SchemaError : public DatabaseError {
public:
    explicit SchemaError(std::string message)
        : DatabaseError(std::move(message)) {}
};

// SQL 解析或查询执行相关错误
class QueryError : public DatabaseError {
public:
    explicit QueryError(std::string message)
        : DatabaseError(std::move(message)) {}
};

// 磁盘读写、文件格式相关错误
class StorageError : public DatabaseError {
public:
    explicit StorageError(std::string message)
        : DatabaseError(std::move(message)) {}
};

}  // namespace cppdb
