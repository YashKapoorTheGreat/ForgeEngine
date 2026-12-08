#include "forge/scripting/ScriptHost.hpp"
#include "forge/core/Math.hpp"

#ifdef _WIN32
#define FORGE_MOD_EXPORT extern "C" __declspec(dllexport)
#else
#define FORGE_MOD_EXPORT extern "C"
#endif

namespace {
class SampleGameModule final : public forge::scripting::IGameModule {
public:
    void OnLoad(forge::ecs::Registry& /*registry*/) override {}
    void OnUpdate(float dt, forge::ecs::Registry& registry) override {
        for (auto [e, tr] : registry.View<forge::math::Transform>().each()) {
            tr.position.x += 10.0f * dt;
        }
    }
    void OnUnload() override {}
};
} // namespace

FORGE_MOD_EXPORT forge::scripting::IGameModule* ForgeCreateGameModule() {
    return new SampleGameModule();
}

FORGE_MOD_EXPORT void ForgeDestroyGameModule(forge::scripting::IGameModule* mod) {
    delete mod;
}
