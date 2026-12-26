#include "kadoka/tetris/runtime/config_file.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace kadoka::tetris::runtime {

std::string read_text_file(const std::string& path) {
    const std::filesystem::path target(path);

    // ディレクトリは開けても読めないため、先に拒否して文言を明確にする
    std::error_code ec;
    if (std::filesystem::is_directory(target, ec)) {
        throw std::runtime_error("config path is a directory: " + path);
    }

    std::ifstream input(target, std::ios::binary);
    if (!input) {
        throw std::runtime_error("failed to open file: " + path);
    }

    // 全内容をバッファへ流し込む
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) {
        throw std::runtime_error("failed to read file: " + path);
    }
    return buffer.str();
}

std::string ensure_config_file(const std::string& path, const std::string& default_text) {
    const std::filesystem::path target(path);

    // 既存ファイルは書き換えず、その内容を返す
    std::error_code ec;
    const bool exists = std::filesystem::exists(target, ec);
    if (ec) {
        throw std::runtime_error("failed to check config file: " + path + ": " + ec.message());
    }
    if (exists) {
        return read_text_file(path);
    }

    // 親ディレクトリが無ければ作る
    const std::filesystem::path parent = target.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            throw std::runtime_error("failed to create config directory: " + parent.string() + ": " + ec.message());
        }
    }

    // 途中で壊れないよう一時ファイルへ書いてから置き換える
    std::filesystem::path temp = target;
    temp += ".tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        if (!output) {
            throw std::runtime_error("failed to open temporary config file: " + temp.string());
        }
        output << default_text;
        output.close();
        if (output.fail()) {
            std::filesystem::remove(temp, ec);
            throw std::runtime_error("failed to write config file: " + path);
        }
    }

    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::error_code remove_ec;
        std::filesystem::remove(temp, remove_ec);
        throw std::runtime_error("failed to replace config file: " + path + ": " + ec.message());
    }
    return default_text;
}

}  // namespace kadoka::tetris::runtime
