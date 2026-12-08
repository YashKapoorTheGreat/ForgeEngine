#include "forge/scripting/ScriptHost.hpp"

#include "forge/core/Log.hpp"

#include <sol/sol.hpp>

namespace forge::scripting {

HotReloadHost::HotReloadHost(std::filesystem::path modulePath)
    : m_modulePath(std::move(modulePath)) {}

HotReloadHost::~HotReloadHost() {
    Unload();
}

bool HotReloadHost::Load(forge::ecs::Registry& registry) {
    Unload();
    std::error_code ec;
    if (!std::filesystem::exists(m_modulePath, ec)) {
        return false;
    }
    m_lastWriteTime = std::filesystem::last_write_time(m_modulePath, ec);

    // Shadow-copy so the compiler can overwrite the original DLL while loaded
    const auto shadowPath =
        m_modulePath.parent_path() /
        (m_modulePath.stem().string() + "_hot_" + std::to_string(m_reloadCount) +
         m_modulePath.extension().string());
    std::filesystem::copy_file(m_modulePath, shadowPath,
                               std::filesystem::copy_options::overwrite_existing, ec);

    forge::platform::DynamicLibrary lib(ec ? m_modulePath : shadowPath);
    if (!lib.IsLoaded()) {
        return false;
    }

    auto createFn = lib.GetSymbol<CreateGameModuleFn>("ForgeCreateGameModule");
    auto destroyFn = lib.GetSymbol<DestroyGameModuleFn>("ForgeDestroyGameModule");
    if (createFn == nullptr || destroyFn == nullptr) {
        return false;
    }

    IGameModule* mod = createFn();
    if (mod == nullptr) {
        return false;
    }

    m_library = std::move(lib);
    m_module = mod;
    m_destroyFn = destroyFn;
    m_module->OnLoad(registry);
    return true;
}

bool HotReloadHost::CheckAndReload(forge::ecs::Registry& registry) {
    std::error_code ec;
    if (!std::filesystem::exists(m_modulePath, ec)) {
        return false;
    }
    const auto ts = std::filesystem::last_write_time(m_modulePath, ec);
    if (ec || ts == m_lastWriteTime) {
        return false;
    }
    ++m_reloadCount;
    return Load(registry);
}

void HotReloadHost::Update(float dt, forge::ecs::Registry& registry) {
    if (m_module != nullptr) {
        m_module->OnUpdate(dt, registry);
    }
}

void HotReloadHost::Unload() {
    if (m_module != nullptr) {
        m_module->OnUnload();
        if (m_destroyFn != nullptr) {
            m_destroyFn(m_module);
        }
        m_module = nullptr;
        m_destroyFn = nullptr;
    }
    m_library = forge::platform::DynamicLibrary{};
}

struct LuaScriptEngine::Impl {
    sol::state lua;
};

LuaScriptEngine::LuaScriptEngine() : m_impl(std::make_unique<Impl>()) {
    m_impl->lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
    m_impl->lua.set_function("forge_log", [](const std::string& msg) {
        FORGE_LOG_INFO("[Lua] {}", msg);
    });
}

LuaScriptEngine::~LuaScriptEngine() = default;

bool LuaScriptEngine::ExecuteString(const std::string& script) {
    const auto res = m_impl->lua.safe_script(script, sol::script_pass_on_error);
    return res.valid();
}

bool LuaScriptEngine::ExecuteFile(const std::filesystem::path& path) {
    const auto res = m_impl->lua.safe_script_file(path.string(), sol::script_pass_on_error);
    return res.valid();
}

bool LuaScriptEngine::HasGlobalFunction(const std::string& name) const {
    sol::object obj = m_impl->lua[name];
    return obj.is<sol::protected_function>();
}

bool LuaScriptEngine::CallGlobalFloat(const std::string& name, float arg) {
    sol::protected_function fn = m_impl->lua[name];
    if (!fn.valid()) {
        return false;
    }
    const auto res = fn(arg);
    return res.valid();
}

} // namespace forge::scripting
