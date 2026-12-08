#include "forge/platform/FileSystem.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include <fstream>

namespace forge::platform {

std::filesystem::path FileSystem::GetExecutableDir() {
    const char* base = SDL_GetBasePath();
    if (base != nullptr) {
        return std::filesystem::path(base);
    }
    return std::filesystem::current_path();
}

std::filesystem::path FileSystem::GetUserDataDir(const std::string& org, const std::string& app) {
    char* pref = SDL_GetPrefPath(org.c_str(), app.c_str());
    if (pref != nullptr) {
        std::filesystem::path result(pref);
        SDL_free(pref);
        return result;
    }
    return std::filesystem::current_path();
}

bool FileSystem::Exists(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

std::optional<std::vector<std::uint8_t>> FileSystem::ReadBinaryFile(
    const std::filesystem::path& path) {
    const std::string pathStr = path.string();
    SDL_IOStream* io = SDL_IOFromFile(pathStr.c_str(), "rb");
    if (io == nullptr) {
        return std::nullopt;
    }

    const Sint64 size = SDL_GetIOSize(io);
    if (size < 0) {
        SDL_CloseIO(io);
        return std::nullopt;
    }

    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(size));
    if (size > 0) {
        const std::size_t readBytes = SDL_ReadIO(io, buffer.data(), buffer.size());
        if (readBytes != buffer.size()) {
            SDL_CloseIO(io);
            return std::nullopt;
        }
    }

    SDL_CloseIO(io);
    return buffer;
}

std::optional<std::string> FileSystem::ReadTextFile(const std::filesystem::path& path) {
    auto bytes = ReadBinaryFile(path);
    if (!bytes.has_value()) {
        return std::nullopt;
    }
    return std::string(bytes->begin(), bytes->end());
}

bool FileSystem::WriteBinaryFile(const std::filesystem::path& path,
                                 const std::vector<std::uint8_t>& data) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }
    if (!data.empty()) {
        file.write(reinterpret_cast<const char*>(data.data()),
                   static_cast<std::streamsize>(data.size()));
    }
    return file.good();
}

bool FileSystem::WriteTextFile(const std::filesystem::path& path, const std::string& text) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}

} // namespace forge::platform
