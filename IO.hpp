#pragma once

#include <cerrno>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

class FILE_IO
{
public:
    static std::string read(const std::filesystem::path& path) // 从文件读取原始字节
    {
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::filesystem::filesystem_error("open for reading", path, std::make_error_code(std::io_errc::stream));
        std::string contents;
        char buffer[8192];
        while (file.read(buffer, sizeof(buffer)))contents.append(buffer, sizeof(buffer));
        if (file.bad() || !file.eof()) throw std::filesystem::filesystem_error("read", path, std::make_error_code(std::io_errc::stream));
        contents.append(buffer, static_cast<std::size_t>(file.gcount()));
        std::cerr<<"READ"<<" "<<path<<" DONE"<<std::endl;
        return contents;
    }

    static void write(const std::filesystem::path& path, std::string_view contents) // 将原始字节写入文件
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file) throw std::filesystem::filesystem_error("open for writing", path, std::make_error_code(std::io_errc::stream));
        if (!contents.empty()) file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        file.close();
        if (!file) throw std::filesystem::filesystem_error("write", path, std::make_error_code(std::io_errc::stream));
        std::cerr<<"WRITE"<<" "<<path<<" DONE"<<std::endl;
    }

    static bool create_if_missing(const std::filesystem::path& path,std::string_view default_contents) // 判断文件是否存在，如果不存在则创建并写入默认内容
    {
#ifdef _WIN32
        std::FILE* file = _wfopen(path.c_str(), L"wbx");
#else
        std::FILE* file = std::fopen(path.c_str(), "wbx");
#endif
        if (!file)
        {
            const int error = errno;
            if (error == EEXIST) return false;
            throw std::filesystem::filesystem_error("create", path, std::error_code(error, std::generic_category()));
        }
        const bool written = default_contents.empty() || std::fwrite(default_contents.data(), 1, default_contents.size(), file) == default_contents.size();
        const bool closed = std::fclose(file) == 0;
        if (!written || !closed)
        {
            std::error_code cleanup_error;
            std::filesystem::remove(path, cleanup_error);
            throw std::filesystem::filesystem_error("write defaults", path, std::make_error_code(std::io_errc::stream));
        }
        return true;
    }
};
