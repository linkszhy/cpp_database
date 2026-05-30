#pragma once

#include "cppdb/database.hpp"

#include <filesystem>  // C++17 文件系统库：路径操作、文件存在性检查
#include <string>

namespace cppdb {

// Storage 类：负责数据库的磁盘持久化（二进制格式）
// RAII：构造时记录路径，save/load 时自动打开和关闭文件流
class Storage {
public:
    explicit Storage(std::filesystem::path path);

    void save(const Database& database) const;  // 序列化到磁盘
    void load(Database& database) const;        // 从磁盘反序列化

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;  // 数据库文件路径
};

}  // namespace cppdb
