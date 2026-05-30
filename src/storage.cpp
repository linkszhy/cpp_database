#include "cppdb/storage.hpp"

#include "cppdb/exceptions.hpp"
#include "cppdb/value.hpp"

#include <fstream>   // 文件流读写
#include <sstream>

namespace cppdb {

namespace {

// 文件魔数：用于识别文件格式，防止误读其他文件
constexpr char kMagic[] = "CPPDB001";

// 把一个 Value 序列化写入二进制流
// 格式：1 字节类型索引 + 类型相关数据
void write_value(std::ostream& os, const Value& value) {
    const auto type = static_cast<std::uint8_t>(value.index());  // variant 当前类型索引
    os.write(reinterpret_cast<const char*>(&type), sizeof(type));

    std::visit(
        [&](const auto& held) {
            using T = std::decay_t<decltype(held)>;
            if constexpr (std::is_same_v<T, std::monostate>) {
                return;  // NULL 无额外数据
            } else if constexpr (std::is_same_v<T, std::string>) {
                const auto size = static_cast<std::uint32_t>(held.size());
                os.write(reinterpret_cast<const char*>(&size), sizeof(size));
                os.write(held.data(), static_cast<std::streamsize>(held.size()));
            } else {
                // 数值/布尔类型直接写原始字节
                os.write(reinterpret_cast<const char*>(&held), sizeof(held));
            }
        },
        value);
}

// 从二进制流反序列化一个 Value
Value read_value(std::istream& is) {
    std::uint8_t type{};
    is.read(reinterpret_cast<char*>(&type), sizeof(type));
    if (!is) {
        throw StorageError("Unexpected end of file while reading value");
    }

    switch (type) {
        case 0:
            return ValueFactory::make_null();
        case 1: {
            std::int64_t value{};
            is.read(reinterpret_cast<char*>(&value), sizeof(value));
            return ValueFactory::make_int(value);
        }
        case 2: {
            double value{};
            is.read(reinterpret_cast<char*>(&value), sizeof(value));
            return ValueFactory::make_double(value);
        }
        case 3: {
            std::uint32_t size{};
            is.read(reinterpret_cast<char*>(&size), sizeof(size));
            std::string text(size, '\0');
            is.read(text.data(), static_cast<std::streamsize>(size));
            return ValueFactory::make_string(std::move(text));
        }
        case 4: {
            bool value{};
            is.read(reinterpret_cast<char*>(&value), sizeof(value));
            return ValueFactory::make_bool(value);
        }
        default:
            throw StorageError("Unknown value type in storage file");
    }
}

// 写字符串：4 字节长度 + 原始字节
void write_string(std::ostream& os, const std::string& text) {
    const auto size = static_cast<std::uint32_t>(text.size());
    os.write(reinterpret_cast<const char*>(&size), sizeof(size));
    os.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string read_string(std::istream& is) {
    std::uint32_t size{};
    is.read(reinterpret_cast<char*>(&size), sizeof(size));
    std::string text(size, '\0');
    is.read(text.data(), static_cast<std::streamsize>(size));
    return text;
}

ColumnType read_column_type(std::istream& is) {
    std::uint8_t value{};
    is.read(reinterpret_cast<char*>(&value), sizeof(value));
    return static_cast<ColumnType>(value);
}

}  // namespace

Storage::Storage(std::filesystem::path path) : path_(std::move(path)) {}

void Storage::save(const Database& database) const {
    // binary | trunc：二进制模式，存在则截断重写
    std::ofstream os(path_, std::ios::binary | std::ios::trunc);
    if (!os) {
        throw StorageError("Cannot open file for writing: " + path_.string());
    }

    os.write(kMagic, sizeof(kMagic) - 1);  // 写入魔数（不含 '\0'）

    const auto table_names = database.table_names();
    const auto table_count = static_cast<std::uint32_t>(table_names.size());
    os.write(reinterpret_cast<const char*>(&table_count), sizeof(table_count));

    for (const auto& table_name : table_names) {
        const auto& table = database.table(table_name);
        write_string(os, table_name);

        const auto& schema = table.schema();
        const auto column_count = static_cast<std::uint32_t>(schema.column_count());
        os.write(reinterpret_cast<const char*>(&column_count), sizeof(column_count));

        for (const auto& column : schema.columns()) {
            write_string(os, column.name);
            const auto type = static_cast<std::uint8_t>(column.type);
            os.write(reinterpret_cast<const char*>(&type), sizeof(type));
            const auto nullable = static_cast<std::uint8_t>(column.nullable ? 1 : 0);
            os.write(reinterpret_cast<const char*>(&nullable), sizeof(nullable));
            const auto primary = static_cast<std::uint8_t>(column.primary_key ? 1 : 0);
            os.write(reinterpret_cast<const char*>(&primary), sizeof(primary));
        }

        const auto& rows = table.raw_rows();
        const auto row_count = static_cast<std::uint32_t>(rows.size());
        os.write(reinterpret_cast<const char*>(&row_count), sizeof(row_count));

        for (const auto& row : rows) {
            for (const auto& value : row) {
                write_value(os, value);
            }
        }
    }

    if (!os) {
        throw StorageError("Failed while writing database file");
    }
}

void Storage::load(Database& database) const {
    if (!std::filesystem::exists(path_)) {
        return;  // 文件不存在时静默返回（首次运行）
    }

    std::ifstream is(path_, std::ios::binary);
    if (!is) {
        throw StorageError("Cannot open file for reading: " + path_.string());
    }

    char magic[8]{};
    is.read(magic, sizeof(kMagic) - 1);
    if (std::string(magic, sizeof(kMagic) - 1) != kMagic) {
        throw StorageError("Invalid database file format");
    }

    std::uint32_t table_count{};
    is.read(reinterpret_cast<char*>(&table_count), sizeof(table_count));

    for (std::uint32_t t = 0; t < table_count; ++t) {
        const auto table_name = read_string(is);

        std::uint32_t column_count{};
        is.read(reinterpret_cast<char*>(&column_count), sizeof(column_count));

        std::vector<ColumnDef> columns;
        columns.reserve(column_count);
        for (std::uint32_t c = 0; c < column_count; ++c) {
            ColumnDef column;
            column.name = read_string(is);
            column.type = read_column_type(is);

            std::uint8_t nullable{};
            is.read(reinterpret_cast<char*>(&nullable), sizeof(nullable));
            column.nullable = nullable != 0;

            std::uint8_t primary{};
            is.read(reinterpret_cast<char*>(&primary), sizeof(primary));
            column.primary_key = primary != 0;

            columns.push_back(std::move(column));
        }

        database.create_table(table_name, Schema(std::move(columns)));

        std::uint32_t row_count{};
        is.read(reinterpret_cast<char*>(&row_count), sizeof(row_count));

        std::vector<std::vector<Value>> rows;
        rows.reserve(row_count);
        const auto width = database.table(table_name).schema().column_count();

        for (std::uint32_t r = 0; r < row_count; ++r) {
            std::vector<Value> row;
            row.reserve(width);
            for (std::size_t c = 0; c < width; ++c) {
                row.push_back(read_value(is));
            }
            rows.push_back(std::move(row));
        }

        database.table(table_name).load_rows(std::move(rows));
    }
}

}  // namespace cppdb
