#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/platform/DynamicLibrary.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace forge::scripting {

/// @brief Interface implemented by hot-reloadable C++ game DLLs/SOs.
class IGameModule {
public:
    virtual ~IGameModule() = default;
    virtual void OnLoad(forge::ecs::Registry& registry) = 0;
    virtual void OnUpdate(float dt, forge::ecs::Registry& registry) = 0;
    virtual void OnUnload() = 0;
};

using CreateGameModuleFn = IGameModule* (*)();
using DestroyGameModuleFn = void (*)(IGameModule*);

/// @brief Loads a C++ game module shared library and supports timestamp-based hot-reload.
class HotReloadHost {
public:
    explicit HotReloadHost(std::filesystem::path modulePath);
    ~HotReloadHost();

    bool Load(forge::ecs::Registry& registry);
    bool CheckAndReload(forge::ecs::Registry& registry);
    void Update(float dt, forge::ecs::Registry& registry);
    void Unload();

    [[nodiscard]] bool IsLoaded() const { return m_module != nullptr; }
    [[nodiscard]] std::uint32_t ReloadCount() const { return m_reloadCount; }

private:
    std::filesystem::path m_modulePath;
    std::filesystem::file_time_type m_lastWriteTime{};
    forge::platform::DynamicLibrary m_library;
    IGameModule* m_module{nullptr};
    DestroyGameModuleFn m_destroyFn{nullptr};
    std::uint32_t m_reloadCount{0};
};

/// @brief Embedded Lua 5.4 + sol2 scripting runtime.
class LuaScriptEngine {
public:
    LuaScriptEngine();
    ~LuaScriptEngine();

    bool ExecuteString(const std::string& script);
    bool ExecuteFile(const std::filesystem::path& path);

    [[nodiscard]] bool HasGlobalFunction(const std::string& name) const;
    bool CallGlobalFloat(const std::string& name, float arg);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace forge::scripting
