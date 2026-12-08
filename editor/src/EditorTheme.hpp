#pragma once

#include <imgui.h>
#include <imgui_internal.h>
#include <filesystem>

namespace forge::editor {

inline void ApplyForgeDarkTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(8.0f, 8.0f);
    style.FramePadding = ImVec2(6.0f, 4.0f);
    style.CellPadding = ImVec2(6.0f, 3.0f);
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.ScrollbarSize = 13.0f;
    style.GrabMinSize = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;

    style.WindowRounding = 6.0f;
    style.ChildRounding = 5.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 5.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 4.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.92f, 0.93f, 0.95f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.53f, 0.58f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.11f, 0.12f, 0.14f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.09f, 0.10f, 0.12f, 1.00f);
    c[ImGuiCol_PopupBg] = ImVec4(0.13f, 0.14f, 0.17f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.22f, 0.24f, 0.28f, 1.00f);
    c[ImGuiCol_FrameBg] = ImVec4(0.17f, 0.18f, 0.22f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.23f, 0.25f, 0.30f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.28f, 0.31f, 0.37f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.08f, 0.09f, 0.11f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.13f, 0.16f, 1.00f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.10f, 0.11f, 0.13f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.22f, 0.25f, 0.31f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.88f, 0.48f, 0.12f, 0.55f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.92f, 0.52f, 0.14f, 0.85f);
    c[ImGuiCol_Button] = ImVec4(0.20f, 0.22f, 0.27f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.88f, 0.48f, 0.12f, 0.80f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.95f, 0.55f, 0.16f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.56f, 0.15f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.90f, 0.52f, 0.14f, 0.90f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.98f, 0.62f, 0.20f, 1.00f);
    c[ImGuiCol_Tab] = ImVec4(0.13f, 0.14f, 0.17f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.85f, 0.46f, 0.12f, 0.70f);
    c[ImGuiCol_TabSelected] = ImVec4(0.22f, 0.24f, 0.29f, 1.00f);
    c[ImGuiCol_TabSelectedOverline] = ImVec4(0.95f, 0.55f, 0.14f, 1.00f);
    c[ImGuiCol_DockingPreview] = ImVec4(0.95f, 0.55f, 0.14f, 0.45f);
    c[ImGuiCol_Separator] = ImVec4(0.22f, 0.24f, 0.28f, 1.00f);
    c[ImGuiCol_PlotLines] = ImVec4(0.95f, 0.60f, 0.18f, 1.00f);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.32f, 0.75f, 0.95f, 1.00f);
}

inline void LoadForgeEditorFonts(const std::filesystem::path& assetRoot,
                                 ImFont*& outUiFont,
                                 ImFont*& outMonoFont) {
    ImGuiIO& io = ImGui::GetIO();
    const auto roboto = assetRoot / "fonts" / "Roboto-Medium.ttf";
    const auto cousine = assetRoot / "fonts" / "Cousine-Regular.ttf";

    if (std::filesystem::exists(roboto)) {
        outUiFont = io.Fonts->AddFontFromFileTTF(roboto.string().c_str(), 15.5f);
    } else {
        outUiFont = io.Fonts->AddFontDefault();
    }
    if (std::filesystem::exists(cousine)) {
        outMonoFont = io.Fonts->AddFontFromFileTTF(cousine.string().c_str(), 13.5f);
    } else {
        outMonoFont = outUiFont;
    }
}

inline void BuildDefaultEditorDockLayout(ImGuiID dockspaceId) {
    if (ImGui::DockBuilderGetNode(dockspaceId) != nullptr &&
        ImGui::DockBuilderGetNode(dockspaceId)->IsSplitNode()) {
        return;
    }
    ImGui::DockBuilderRemoveNode(dockspaceId);
    ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->WorkSize);

    ImGuiID dockMain = dockspaceId;
    ImGuiID dockLeft =
        ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.19f, nullptr, &dockMain);
    ImGuiID dockRight =
        ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.25f, nullptr, &dockMain);
    ImGuiID dockBottom =
        ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.27f, nullptr, &dockMain);

    ImGui::DockBuilderDockWindow("Scene Hierarchy", dockLeft);
    ImGui::DockBuilderDockWindow("Inspector", dockRight);
    ImGui::DockBuilderDockWindow("Viewport", dockMain);
    ImGui::DockBuilderDockWindow("Asset Browser", dockBottom);
    ImGui::DockBuilderDockWindow("Console", dockBottom);
    ImGui::DockBuilderDockWindow("Profiler & Export", dockBottom);
    ImGui::DockBuilderDockWindow("Audio Mixer", dockBottom);
    ImGui::DockBuilderDockWindow("Tilemap Editor", dockBottom);
    ImGui::DockBuilderFinish(dockspaceId);
}

} // namespace forge::editor
