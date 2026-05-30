# 要求 CMake 最低版本 3.20
cmake_minimum_required(VERSION 3.20)
# 定义项目名、版本和使用的语言
project(cpp_database VERSION 1.0.0 LANGUAGES CXX)

# 启用 C++20 标准
set(CMAKE_CXX_STANDARD 20)
# 强制要求 C++20，不支持则报错
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 禁用编译器特有的扩展（如 gnu++20），保证可移植性
set(CMAKE_CXX_EXTENSIONS OFF)

# ==== UTF-8 新增：全局强制 UTF-8 编译选项 ====
if(MSVC)
    add_compile_options(/utf-8)
else()
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()
# ===============================================

# 编译为静态/动态库 cppdb，包含核心实现
add_library(cppdb
    src/table.cpp
    src/database.cpp
    src/query_parser.cpp
    src/storage.cpp
)

# 公开头文件目录，链接 cppdb 的目标自动获得 include 路径
target_include_directories(cppdb PUBLIC include)

# ==== UTF-8 新增：给库也加上（防止某些生成器不走全局） ====
if(MSVC)
    target_compile_options(cppdb PRIVATE /utf-8)
else()
    target_compile_options(cppdb PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()
# ==========================================================

# 按编译器启用较严格的警告选项
if(MSVC)
    target_compile_options(cppdb PRIVATE /W4 /permissive-)
else()
    target_compile_options(cppdb PRIVATE -Wall -Wextra -Wpedantic)
endif()

# 命令行可执行程序，只包含 main.cpp
add_executable(cppdb_cli src/main.cpp)
# 链接 cppdb 库
target_link_libraries(cppdb_cli PRIVATE cppdb)

# ==== UTF-8 新增：给可执行文件也加上 ====
if(MSVC)
    target_compile_options(cppdb_cli PRIVATE /utf-8)
else()
    target_compile_options(cppdb_cli PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()
# ==========================================