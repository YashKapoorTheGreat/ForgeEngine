#pragma once

#include <entt/entt.hpp>

namespace forge::ecs {

using Entity = entt::entity;
inline constexpr Entity kNullEntity = entt::null;

/// @brief Thin engine wrapper over EnTT's sparse-set registry.
class Registry {
public:
    Entity Create() { return m_registry.create(); }

    void Destroy(Entity entity) {
        if (m_registry.valid(entity)) {
            m_registry.destroy(entity);
        }
    }

    [[nodiscard]] bool Valid(Entity entity) const { return m_registry.valid(entity); }

    template <typename T, typename... Args>
    T& Emplace(Entity entity, Args&&... args) {
        return m_registry.emplace<T>(entity, std::forward<Args>(args)...);
    }

    template <typename T>
    void Remove(Entity entity) {
        m_registry.remove<T>(entity);
    }

    template <typename T>
    [[nodiscard]] bool Has(Entity entity) const {
        return m_registry.all_of<T>(entity);
    }

    template <typename T>
    [[nodiscard]] T& Get(Entity entity) {
        return m_registry.get<T>(entity);
    }

    template <typename T>
    [[nodiscard]] const T& Get(Entity entity) const {
        return m_registry.get<T>(entity);
    }

    template <typename... Components>
    auto View() {
        return m_registry.view<Components...>();
    }

    template <typename... Components>
    auto View() const {
        return m_registry.view<Components...>();
    }

    void Clear() { m_registry.clear(); }

    [[nodiscard]] entt::registry& Raw() { return m_registry; }
    [[nodiscard]] const entt::registry& Raw() const { return m_registry; }

private:
    entt::registry m_registry;
};

} // namespace forge::ecs
