#include "forge/gameplay/UiToolkit.hpp"

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

namespace {

bool WasTouchIdActive(const std::vector<forge::platform::TouchPoint>& prev, std::int64_t id) {
    for (const auto& tp : prev) {
        if (tp.id == id && tp.active) {
            return true;
        }
    }
    return false;
}

void DrawCenteredText(forge::render::SpriteBatch2D& b,
                      const forge::assets::FontAtlasData& font,
                      forge::rhi::ITexture* fontTex,
                      float cx,
                      float topY,
                      float scale,
                      const forge::math::Vec4& col,
                      const std::string& text) {
    const float w = forge::render::SpriteBatch2D::MeasureTextWidth(font, scale, text);
    b.DrawText(font, fontTex, cx - w * 0.5f, topY, scale, col, text);
}

std::string FormatIntValue(float val, const std::string& suffix) {
    return std::to_string(static_cast<int>(std::round(val))) + suffix;
}

} // namespace

forge::math::Vec2 UiInputContext::MousePos(const forge::platform::InputState& input) const {
    return {input.MouseX() * (logicalW / std::max(1.0f, winW)),
            input.MouseY() * (logicalH / std::max(1.0f, winH))};
}

forge::math::Vec2 UiInputContext::TouchPos(const forge::platform::TouchPoint& tp) const {
    if (tp.x >= 0.0f && tp.x <= 1.0f && tp.y >= 0.0f && tp.y <= 1.0f) {
        return {tp.x * logicalW, tp.y * logicalH};
    }
    return {tp.x * (logicalW / std::max(1.0f, winW)),
            tp.y * (logicalH / std::max(1.0f, winH))};
}

bool UiInputContext::CheckJustPressed(const UiRect& r,
                                      const forge::platform::InputState& input) const {
    const auto m = MousePos(input);
    if (input.IsMousePressed(forge::platform::MouseButton::Left) && r.Contains(m.x, m.y)) {
        return true;
    }
    for (const auto& tp : input.TouchPoints()) {
        if (!tp.active) continue;
        const auto p = TouchPos(tp);
        if (r.Contains(p.x, p.y) && !WasTouchIdActive(input.PreviousTouchPoints(), tp.id)) {
            return true;
        }
    }
    return false;
}

bool UiInputContext::CheckHold(const UiRect& r, const forge::platform::InputState& input) const {
    const auto m = MousePos(input);
    if (input.IsMouseDown(forge::platform::MouseButton::Left) && r.Contains(m.x, m.y)) {
        return true;
    }
    for (const auto& tp : input.TouchPoints()) {
        if (!tp.active) continue;
        const auto p = TouchPos(tp);
        if (r.Contains(p.x, p.y)) {
            return true;
        }
    }
    return false;
}

void UiToolkit::DrawPanel(forge::render::SpriteBatch2D& batch,
                          const UiRect& rect,
                          const forge::math::Vec4& color) {
    batch.DrawQuad(rect.x, rect.y, rect.w, rect.h, color);
}

void UiToolkit::DrawPanelCard(forge::render::SpriteBatch2D& batch,
                              const UiRect& rect,
                              const forge::math::Vec4& bgColor,
                              const forge::math::Vec4& borderColor,
                              float borderThickness) {
    batch.DrawQuad(rect.x, rect.y, rect.w, rect.h, bgColor);
    batch.DrawRectOutline(rect.x, rect.y, rect.w, rect.h, borderThickness, borderColor);
}

void UiToolkit::DrawProgressBar(forge::render::SpriteBatch2D& batch,
                                const UiRect& rect,
                                float fraction,
                                const forge::math::Vec4& bgColor,
                                const forge::math::Vec4& fillColor) {
    batch.DrawQuad(rect.x, rect.y, rect.w, rect.h, bgColor);
    const float clamped = std::clamp(fraction, 0.0f, 1.0f);
    if (clamped > 0.0f) {
        batch.DrawQuad(rect.x, rect.y, rect.w * clamped, rect.h, fillColor);
    }
}

bool UiToolkit::DrawButton(forge::render::SpriteBatch2D& batch,
                           const UiRect& rect,
                           const forge::platform::InputState& input,
                           const forge::math::Vec4& normalColor,
                           const forge::math::Vec4& hoverColor) {
    const bool hovered = rect.Contains(input.MouseX(), input.MouseY());
    batch.DrawQuad(rect.x, rect.y, rect.w, rect.h, hovered ? hoverColor : normalColor);
    return hovered && input.IsMousePressed(forge::platform::MouseButton::Left);
}

bool UiToolkit::DrawTextButton(forge::render::SpriteBatch2D& batch,
                               const forge::assets::FontAtlasData& font,
                               forge::rhi::ITexture* fontTex,
                               const UiInputContext& uiCtx,
                               const forge::platform::InputState& input,
                               const UiRect& rect,
                               const std::string& label,
                               float textScale,
                               const UiTheme& theme) {
    const auto m = uiCtx.MousePos(input);
    bool hovered = rect.Contains(m.x, m.y);
    for (const auto& tp : input.TouchPoints()) {
        if (tp.active) {
            const auto p = uiCtx.TouchPos(tp);
            if (rect.Contains(p.x, p.y)) {
                hovered = true;
            }
        }
    }
    const forge::math::Vec4 fill =
        hovered ? forge::math::Vec4(0.16f, 0.24f, 0.34f, 0.98f)
                : forge::math::Vec4(0.10f, 0.14f, 0.20f, 0.94f);
    batch.DrawQuad(rect.x, rect.y, rect.w, rect.h, fill);
    batch.DrawRectOutline(rect.x, rect.y, rect.w, rect.h, hovered ? 2.5f : 1.5f, theme.border);
    const float textTop = rect.y + (rect.h - font.pixelHeight * textScale) * 0.5f;
    DrawCenteredText(batch, font, fontTex, rect.x + rect.w * 0.5f, textTop, textScale, theme.text,
                     label);
    return uiCtx.CheckJustPressed(rect, input);
}

bool UiToolkit::DrawSlider(forge::render::SpriteBatch2D& batch,
                           const forge::assets::FontAtlasData& font,
                           forge::rhi::ITexture* fontTex,
                           const UiInputContext& uiCtx,
                           const forge::platform::InputState& input,
                           const UiRect& rect,
                           const std::string& label,
                           float minVal,
                           float maxVal,
                           float& inOutVal,
                           const std::string& suffix,
                           const UiTheme& theme) {
    const float span = std::max(0.001f, maxVal - minVal);
    float t = std::clamp((inOutVal - minVal) / span, 0.0f, 1.0f);

    const std::string display =
        (suffix == "%")
            ? FormatIntValue(inOutVal * 100.0f, "%")
            : (suffix == "deg" ? FormatIntValue(inOutVal, " DEG") : FormatIntValue(inOutVal * 100.0f, "%"));
    batch.DrawText(font, fontTex, rect.x, rect.y - 22.0f, 0.64f, theme.text,
                   label + ": " + display);

    batch.DrawQuad(rect.x, rect.y + rect.h * 0.32f, rect.w, rect.h * 0.36f,
                   {0.14f, 0.18f, 0.24f, 1.0f});
    batch.DrawQuad(rect.x, rect.y + rect.h * 0.32f, rect.w * t, rect.h * 0.36f, theme.accent);
    batch.DrawQuad(rect.x + rect.w * t - 7.0f, rect.y + 2.0f, 14.0f, rect.h - 4.0f, theme.text);

    bool changed = false;
    if (uiCtx.CheckHold(rect, input)) {
        float px = uiCtx.MousePos(input).x;
        for (const auto& tp : input.TouchPoints()) {
            if (tp.active) {
                const auto p = uiCtx.TouchPos(tp);
                if (rect.Contains(p.x, p.y)) {
                    px = p.x;
                    break;
                }
            }
        }
        const float newT = std::clamp((px - rect.x) / std::max(1.0f, rect.w), 0.0f, 1.0f);
        const float newVal = minVal + newT * span;
        if (std::abs(newVal - inOutVal) > 0.002f) {
            inOutVal = newVal;
            changed = true;
        }
    }
    return changed;
}

bool UiToolkit::DrawToggle(forge::render::SpriteBatch2D& batch,
                           const forge::assets::FontAtlasData& font,
                           forge::rhi::ITexture* fontTex,
                           const UiInputContext& uiCtx,
                           const forge::platform::InputState& input,
                           const UiRect& rect,
                           const std::string& label,
                           bool& inOutVal,
                           const UiTheme& theme) {
    const std::string full = label + ": " + (inOutVal ? "ON" : "OFF");
    UiTheme t = theme;
    t.border = inOutVal ? theme.accentGreen : theme.textMuted;
    if (DrawTextButton(batch, font, fontTex, uiCtx, input, rect, full, 0.68f, t)) {
        inOutVal = !inOutVal;
        return true;
    }
    return false;
}

bool UiToolkit::DrawStepper(forge::render::SpriteBatch2D& batch,
                            const forge::assets::FontAtlasData& font,
                            forge::rhi::ITexture* fontTex,
                            const UiInputContext& uiCtx,
                            const forge::platform::InputState& input,
                            const UiRect& rect,
                            const std::string& label,
                            const std::string& valueLabel,
                            int& inOutIndex,
                            int itemCount,
                            const UiTheme& theme) {
    if (DrawTextButton(batch, font, fontTex, uiCtx, input, rect,
                       label + ": < " + valueLabel + " >", 0.68f, theme)) {
        inOutIndex = (inOutIndex + 1) % std::max(1, itemCount);
        return true;
    }
    return false;
}

SettingsMenuResult UiToolkit::DrawSettingsMenu(forge::render::SpriteBatch2D& batch,
                                               const forge::assets::FontAtlasData& font,
                                               forge::rhi::ITexture* fontTex,
                                               const UiInputContext& uiCtx,
                                               const forge::platform::InputState& input,
                                               GameSettings& settings,
                                               SettingsMenuState& menuState,
                                               const UiTheme& theme) {
    SettingsMenuResult res;
    const float W = uiCtx.logicalW;
    const float H = uiCtx.logicalH;
    const UiRect modal{72.0f, 44.0f, W - 144.0f, H - 88.0f};
    DrawPanelCard(batch, modal, theme.panelBg, theme.border, 2.5f);

    batch.DrawText(font, fontTex, modal.x + 32.0f, modal.y + 20.0f, 1.15f, theme.accent,
                   "SETTINGS");
    batch.DrawText(font, fontTex, modal.x + 215.0f, modal.y + 30.0f, 0.64f, theme.textMuted,
                   "Controls, Camera, Graphics & Keybinds");

    // Column 1: Controls & Camera
    const float c1x = modal.x + 32.0f;
    const float colW = 320.0f;
    batch.DrawText(font, fontTex, c1x, modal.y + 72.0f, 0.78f, theme.accentGreen,
                   "INPUT & CAMERA");
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c1x, modal.y + 126.0f, colW, 28.0f}, "Mouse Sensitivity", 0.2f,
                              2.5f, settings.mouseSensitivity, "%", theme);
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c1x, modal.y + 188.0f, colW, 28.0f}, "Touch Sensitivity", 0.2f,
                              2.5f, settings.touchSensitivity, "%", theme);
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c1x, modal.y + 250.0f, colW, 28.0f}, "Camera FOV", 55.0f, 105.0f,
                              settings.fovDegrees, "deg", theme);
    res.changed |= DrawToggle(batch, font, fontTex, uiCtx, input,
                              {c1x, modal.y + 302.0f, colW, 38.0f}, "Invert Y Axis",
                              settings.invertY, theme);
    res.changed |= DrawToggle(batch, font, fontTex, uiCtx, input,
                              {c1x, modal.y + 352.0f, colW, 38.0f}, "Head Bob",
                              settings.headBobEnabled, theme);

    // Column 2: Graphics & Audio
    const float c2x = c1x + colW + 38.0f;
    batch.DrawText(font, fontTex, c2x, modal.y + 72.0f, 0.78f, theme.accent,
                   "GRAPHICS & AUDIO");
    const char* qNames[3] = {"Low (FXAA)", "Medium", "High (4x MSAA + SSAO)"};
    int qIdx = static_cast<int>(settings.graphicsQuality);
    if (DrawStepper(batch, font, fontTex, uiCtx, input, {c2x, modal.y + 106.0f, colW, 38.0f},
                    "Quality", qNames[std::clamp(qIdx, 0, 2)], qIdx, 3, theme)) {
        settings.graphicsQuality = static_cast<GraphicsQuality>(qIdx);
        res.changed = true;
    }
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c2x, modal.y + 182.0f, colW, 28.0f}, "Brightness", 0.6f, 1.5f,
                              settings.brightness, "%", theme);
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c2x, modal.y + 244.0f, colW, 28.0f}, "Master Volume", 0.0f, 1.0f,
                              settings.masterVolume, "%", theme);
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c2x, modal.y + 306.0f, colW, 28.0f}, "SFX Volume", 0.0f, 1.0f,
                              settings.sfxVolume, "%", theme);
    res.changed |= DrawSlider(batch, font, fontTex, uiCtx, input,
                              {c2x, modal.y + 368.0f, colW, 28.0f}, "Music Volume", 0.0f, 1.0f,
                              settings.musicVolume, "%", theme);

    // Column 3: Rebindable Keybinds
    const float c3x = c2x + colW + 38.0f;
    const float c3W = modal.x + modal.w - 32.0f - c3x;
    batch.DrawText(font, fontTex, c3x, modal.y + 72.0f, 0.78f, {0.96f, 0.80f, 0.34f, 1.0f},
                   "KEYBINDS (CLICK TO REBIND)");

    if (!menuState.activeRebindAction.empty()) {
        const auto k = input.LastPressedKey();
        if (k == forge::platform::KeyCode::Escape) {
            menuState.activeRebindAction.clear();
        } else if (k != forge::platform::KeyCode::Unknown) {
            settings.keybinds[menuState.activeRebindAction] = k;
            menuState.activeRebindAction.clear();
            res.changed = true;
        }
    }

    float rowY = modal.y + 106.0f;
    for (const auto& act : menuState.orderedActions) {
        if (rowY + 34.0f > modal.y + modal.h - 76.0f) {
            break;
        }
        const bool waiting = (menuState.activeRebindAction == act);
        std::string keyName = "Unbound";
        if (const auto it = settings.keybinds.find(act); it != settings.keybinds.end()) {
            keyName = std::string(forge::platform::KeyCodeName(it->second));
        }
        UiTheme rowTheme = theme;
        if (waiting) {
            rowTheme.border = {0.98f, 0.78f, 0.22f, 1.0f};
        }
        const std::string btnText =
            waiting ? (act + ": [PRESS ANY KEY]") : (act + "  [" + keyName + "]");
        if (DrawTextButton(batch, font, fontTex, uiCtx, input, {c3x, rowY, c3W, 34.0f}, btnText,
                           0.62f, rowTheme)) {
            menuState.activeRebindAction = waiting ? "" : act;
        }
        rowY += 42.0f;
    }

    if (DrawTextButton(batch, font, fontTex, uiCtx, input,
                       {modal.x + 32.0f, modal.y + modal.h - 62.0f, 220.0f, 44.0f},
                       "RESET DEFAULTS", 0.72f, theme)) {
        settings = GameSettings{};
        res.resetPressed = true;
        res.changed = true;
    }
    if (DrawTextButton(batch, font, fontTex, uiCtx, input,
                       {modal.x + modal.w - 232.0f, modal.y + modal.h - 62.0f, 200.0f, 44.0f},
                       "BACK", 0.78f, theme)) {
        menuState.activeRebindAction.clear();
        res.backPressed = true;
    }
    return res;
}

void UiToolkit::DrawVirtualStickOverlay(forge::render::SpriteBatch2D& batch,
                                        float logicalW,
                                        float logicalH,
                                        const VirtualStickVisualState& stick,
                                        float radiusNorm) {
    const float cx = stick.originNorm.x * logicalW;
    const float cy = stick.originNorm.y * logicalH;
    const float radiusPx = radiusNorm * logicalH;
    const float kx = stick.currentNorm.x * logicalW;
    const float ky = stick.currentNorm.y * logicalH;

    const forge::math::Vec4 ringCol =
        stick.active ? forge::math::Vec4(0.32f, 0.86f, 0.96f, 0.72f)
                     : forge::math::Vec4(0.75f, 0.82f, 0.90f, 0.28f);
    batch.DrawRing(cx, cy, radiusPx * 0.92f, radiusPx, 0.0f, 6.28318f, ringCol, 24);
    batch.DrawCircle(stick.active ? kx : cx, stick.active ? ky : cy, radiusPx * 0.36f,
                     stick.active ? forge::math::Vec4(0.38f, 0.92f, 0.65f, 0.85f)
                                  : forge::math::Vec4(0.75f, 0.82f, 0.90f, 0.35f),
                     16);
}

} // namespace forge::gameplay
