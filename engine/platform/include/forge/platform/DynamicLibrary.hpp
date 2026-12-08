#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace forge::platform {

/// @brief RAII wrapper for dynamically loaded shared libraries (.dll / .so / .dylib).
class DynamicLibrary {
public:
    DynamicLibrary();
    explicit DynamicLibrary(const std::filesystem::path& path);
    ~DynamicLibrary();

    DynamicLibrary(const DynamicLibrary&) = delete;
    DynamicLibrary& operator=(const DynamicLibrary&) = delete;
    DynamicLibrary(DynamicLibrary&& other) noexcept;
    DynamicLibrary& operator=(DynamicLibrary&& other) noexcept;

    [[nodiscard]] bool IsLoaded() const;

    template <typename Fn>
    [[nodiscard]] Fn GetSymbol(const std::string& name) const {
        return reinterpret_cast<Fn>(GetRawSymbol(name));
    }

private:
    [[nodiscard]] void* GetRawSymbol(const std::string& name) const;

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

/// @brief Installs OS-level unhandled exception/signal handler writing crash logs.
void InstallCrashHandler(const std::filesystem::path& crashLogDir);

} // namespace forge::platform
