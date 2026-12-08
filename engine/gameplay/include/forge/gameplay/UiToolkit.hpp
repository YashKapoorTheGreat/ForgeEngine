#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/GameSettings.hpp"
#include "forge/gameplay/InputMapping.hpp"
#include "forge/platform/Input.hpp"
#include "forge/render/Renderer.hpp"

#include <string>
#include <vector>

namespace forge::gameplay {

struct UiRect {
    float x{0.0f};
    float y{0.0f};
    float w{100.0f};
    float h{40.0f};

    [[nodiscard]] bool Contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct UiInputContext {
    float winW{1280.0f};
    float winH{720.0f};
    float logicalW{1280.0f};
    float logicalH{720.0f};

    [[nodiscard]] forge::math::Vec2 MousePos(const forge::platform::InputState& input) const;
    [[nodiscard]] forge::math::Vec2 TouchPos(const forge::platform::TouchPoint& tp) const;
    [[nodiscard]] bool CheckJustPressed(const UiRect& r,
                                        const forge::platform::InputState& input) const;
    [[nodiscard]] bool CheckHold(const UiRect& r, const forge::platform::InputState& input) const;
};

struct UiTheme {
    forge::math::Vec4 panelBg{0.045f, 0.055f, 0.085f, 0.94f};
    forge::math::Vec4 cardBg{0.085f, 0.11f, 0.155f, 0.94f};
    forge::math::Vec4 border{0.26f, 0.72f, 0.92f, 0.92f};
    forge::math::Vec4 accent{0.24f, 0.80f, 0.96f, 1.0f};
    forge::math::Vec4 accentGreen{0.34f, 0.86f, 0.50f, 1.0f};
    forge::math::Vec4 text{0.96f, 0.97f, 0.99f, 1.0f};
    forge::math::Vec4 textMuted{0.72f, 0.78f, 0.86f, 1.0f};
};

struct SettingsMenuState {
    std::string activeRebindAction;
    std::vector<std::string> orderedActions{
        "MoveForward", "MoveBack", "MoveLeft", "MoveRight", "Jump", "Sprint", "Primary", "Secondary"};
};

struct SettingsMenuResult {
    bool backPressed{false};
    bool resetPressed{false};
    bool changed{false};
};

/// @brief Shared immediate-mode 2D UI toolkit for HUDs, Settings menus, and virtual controls.
class UiToolkit {
public:
    static void DrawPanel(forge::render::SpriteBatch2D& batch,
                          const UiRect& rect,
                          const forge::math::Vec4& color);

    static void DrawPanelCard(forge::render::SpriteBatch2D& batch,
                              const UiRect& rect,
                              const forge::math::Vec4& bgColor,
                              const forge::math::Vec4& borderColor,
                              float borderThickness = 2.0f);

    static void DrawProgressBar(forge::render::SpriteBatch2D& batch,
                                const UiRect& rect,
                                float fraction,
                                const forge::math::Vec4& bgColor,
                                const forge::math::Vec4& fillColor);

    static bool DrawButton(forge::render::SpriteBatch2D& batch,
                           const UiRect& rect,
                           const forge::platform::InputState& input,
                           const forge::math::Vec4& normalColor,
                           const forge::math::Vec4& hoverColor);

    static bool DrawTextButton(forge::render::SpriteBatch2D& batch,
                               const forge::assets::FontAtlasData& font,
                               forge::rhi::ITexture* fontTex,
                               const UiInputContext& uiCtx,
                               const forge::platform::InputState& input,
                               const UiRect& rect,
                               const std::string& label,
                               float textScale = 0.78f,
                               const UiTheme& theme = {});

    static bool DrawSlider(forge::render::SpriteBatch2D& batch,
                           const forge::assets::FontAtlasData& font,
                           forge::rhi::ITexture* fontTex,
                           const UiInputContext& uiCtx,
                           const forge::platform::InputState& input,
                           const UiRect& rect,
                           const std::string& label,
                           float minVal,
                           float maxVal,
                           float& inOutVal,
                           const std::string& suffix = "",
                           const UiTheme& theme = {});

    static bool DrawToggle(forge::render::SpriteBatch2D& batch,
                           const forge::assets::FontAtlasData& font,
                           forge::rhi::ITexture* fontTex,
                           const UiInputContext& uiCtx,
                           const forge::platform::InputState& input,
                           const UiRect& rect,
                           const std::string& label,
                           bool& inOutVal,
                           const UiTheme& theme = {});

    static bool DrawStepper(forge::render::SpriteBatch2D& batch,
                            const forge::assets::FontAtlasData& font,
                            forge::rhi::ITexture* fontTex,
                            const UiInputContext& uiCtx,
                            const forge::platform::InputState& input,
                            const UiRect& rect,
                            const std::string& label,
                            const std::string& valueLabel,
                            int& inOutIndex,
                            int itemCount,
                            const UiTheme& theme = {});

    /// @brief Draws full interactive in-game Settings menu (Sensitivity, FOV, Keybinds, Quality, Brightness).
    static SettingsMenuResult DrawSettingsMenu(forge::render::SpriteBatch2D& batch,
                                               const forge::assets::FontAtlasData& font,
                                               forge::rhi::ITexture* fontTex,
                                               const UiInputContext& uiCtx,
                                               const forge::platform::InputState& input,
                                               GameSettings& settings,
                                               SettingsMenuState& menuState,
                                               const UiTheme& theme = {});

    /// @brief Renders visual feedback for the multi-touch virtual thumbstick.
    static void DrawVirtualStickOverlay(forge::render::SpriteBatch2D& batch,
                                        float logicalW,
                                        float logicalH,
                                        const VirtualStickVisualState& stick,
                                        float radiusNorm);
};

} // namespace forge::gameplay
