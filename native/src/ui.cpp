#include "ui.hpp"
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>
namespace dx::ui {
static ImFont* load_font(const std::filesystem::path& root, const wchar_t* face, float size) {
    auto& io = ImGui::GetIO();
    auto file = std::filesystem::path(L"C:/Windows/Fonts") / face;
    ImFont* font = std::filesystem::exists(file) ? io.Fonts->AddFontFromFileTTF(file.string().c_str(), size, nullptr, io.Fonts->GetGlyphRangesCyrillic()) : io.Fonts->AddFontDefault();
    auto chinese = std::filesystem::path(L"C:/Windows/Fonts/msyh.ttc");
    if (std::filesystem::exists(chinese)) {
        ImFontConfig cfg; cfg.MergeMode = true;
        io.Fonts->AddFontFromFileTTF(chinese.string().c_str(), size, &cfg, io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    }
    const auto awesome = root / "assets/fonts/fa-solid-900.ttf";
    if (std::filesystem::exists(awesome)) {
        static const ImWchar ranges[]{0xf000,0xf8ff,0};
        ImFontConfig cfg; cfg.MergeMode = true; cfg.PixelSnapH = true; cfg.GlyphOffset.y = 1;
        io.Fonts->AddFontFromFileTTF(awesome.string().c_str(), size - 2, &cfg, ranges);
    }
    return font;
}
void setup(const std::filesystem::path& root) {
    ImGui::StyleColorsDark();
    auto& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(20,18); s.FramePadding = ImVec2(11,7);
    s.ItemSpacing = ImVec2(10,10); s.ItemInnerSpacing = ImVec2(8,6);
    s.WindowRounding = 10; s.ChildRounding = 10; s.FrameRounding = 7;
    s.PopupRounding = 8; s.ScrollbarSize = 5; s.ScrollbarRounding = 5;
    s.WindowBorderSize = 0; s.ChildBorderSize = 0; s.PopupBorderSize = 1;
    s.Colors[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(background);
    s.Colors[ImGuiCol_ChildBg] = ImGui::ColorConvertU32ToFloat4(panel);
    s.Colors[ImGuiCol_PopupBg] = ImVec4(.09f,.10f,.13f,1);
    s.Colors[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(white);
    s.Colors[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(muted);
    s.Colors[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(border);
    s.Colors[ImGuiCol_FrameBg] = ImVec4(.11f,.125f,.155f,1);
    s.Colors[ImGuiCol_FrameBgHovered] = ImVec4(.16f,.18f,.22f,1);
    s.Colors[ImGuiCol_FrameBgActive] = ImVec4(.20f,.16f,.19f,1);
    s.Colors[ImGuiCol_Button] = ImVec4(.13f,.145f,.18f,1);
    s.Colors[ImGuiCol_ButtonHovered] = ImVec4(.19f,.21f,.26f,1);
    s.Colors[ImGuiCol_ButtonActive] = ImVec4(.30f,.15f,.19f,1);
    s.Colors[ImGuiCol_CheckMark] = ImGui::ColorConvertU32ToFloat4(red);
    s.Colors[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(red);
    s.Colors[ImGuiCol_SliderGrabActive] = ImVec4(1,.35f,.39f,1);
    s.Colors[ImGuiCol_Header] = ImVec4(.25f,.12f,.15f,1);
    s.Colors[ImGuiCol_HeaderHovered] = ImVec4(.28f,.15f,.18f,1);
    s.Colors[ImGuiCol_HeaderActive] = ImVec4(.38f,.17f,.22f,1);
    s.Colors[ImGuiCol_Tab] = ImVec4(.11f,.125f,.155f,1);
    s.Colors[ImGuiCol_TabHovered] = ImVec4(.25f,.13f,.16f,1);
    s.Colors[ImGuiCol_TabSelected] = ImGui::ColorConvertU32ToFloat4(elevated);
    s.Colors[ImGuiCol_TabSelectedOverline] = ImGui::ColorConvertU32ToFloat4(red);
    s.Colors[ImGuiCol_TabDimmed] = ImVec4(.09f,.10f,.13f,1);
    s.Colors[ImGuiCol_TabDimmedSelected] = ImVec4(.18f,.13f,.16f,1);
    s.Colors[ImGuiCol_Separator] = ImGui::ColorConvertU32ToFloat4(border);
    s.Colors[ImGuiCol_TextSelectedBg] = ImVec4(.65f,.18f,.23f,.5f);
    body = load_font(root, L"segoeui.ttf", 16);
    bold = load_font(root, L"seguisb.ttf", 16.5f);
    heading = load_font(root, L"seguisb.ttf", 24);
    caption = load_font(root, L"segoeui.ttf", 13.5f);
    ImGui::GetIO().FontDefault = body;
}
void label(const char* text, ImU32 color, ImFont* font) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    if (font) ImGui::PushFont(font);
    ImGui::TextUnformatted(text);
    if (font) ImGui::PopFont();
    ImGui::PopStyleColor();
}
void wrapped(const char* text, ImU32 color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(text); ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
bool toggle(const char* id, bool& value) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 20.0f, w = 38.0f;
    bool clicked = ImGui::InvisibleButton(id, ImVec2(w,h));
    if (clicked) value = !value;
    bool hovered = ImGui::IsItemHovered();
    auto* dl = ImGui::GetWindowDrawList();
    const ImU32 track = value ? red_soft : (hovered ? IM_COL32(47,53,65,255) : IM_COL32(36,41,51,255));
    const ImU32 knob = value ? red : (hovered ? IM_COL32(142,150,166,255) : IM_COL32(94,102,118,255));
    dl->AddRectFilled(p, ImVec2(p.x+w,p.y+h), track, h*.5f);
    dl->AddCircleFilled(ImVec2(p.x+(value ? w-h*.5f : h*.5f),p.y+h*.5f), h*.5f-2.0f, knob, 24);
    if (ImGui::IsItemFocused()) dl->AddRect(p, ImVec2(p.x+w,p.y+h), white, h*.5f);
    return clicked;
}
bool slider(const char* id, const char* text, float& value, float lo, float hi, const char* fmt, ID3D11ShaderResourceView* tex, const char* glyph) {
    ImGui::PushID(id);
    auto p = ImGui::GetCursorScreenPos();
    float avail = ImGui::GetContentRegionAvail().x;
    auto* dl = ImGui::GetWindowDrawList();
    float text_x = p.x;
    if (tex) {
        dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)), ImVec2(p.x, p.y), ImVec2(p.x+20, p.y+20), ImVec2(0,0), ImVec2(1,1), IM_COL32_WHITE, 4.0f);
        text_x += 28.0f;
    } else if (glyph && *glyph) {
        dl->AddText(ImVec2(p.x+2, p.y+2), red, glyph);
        text_x += 26.0f;
    }
    char formatted[64]{};
    std::snprintf(formatted, sizeof formatted, fmt, value);
    auto val_size = ImGui::CalcTextSize(formatted);
    dl->AddText(ImVec2(text_x, p.y+1), white, text);
    dl->AddText(ImVec2(p.x + avail - val_size.x, p.y+1), muted, formatted);
    ImGui::Dummy(ImVec2(avail, 22.0f));
    auto sp = ImGui::GetCursorScreenPos();
    const float hit_h = 18.0f;
    ImGui::InvisibleButton("##track", ImVec2(avail, hit_h));
    bool changed = false;
    if (ImGui::IsItemActive()) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - sp.x) / std::max(1.0f, avail), 0.0f, 1.0f);
        float next = lo + t * (hi - lo);
        if (std::abs(next - value) > 1e-4f) { value = next; changed = true; }
    }
    float ratio = std::clamp((value - lo) / std::max(1e-4f, hi - lo), 0.0f, 1.0f);
    float cy = sp.y + hit_h * .5f;
    float track_h = 4.0f;
    dl->AddRectFilled(ImVec2(sp.x, cy - track_h*.5f), ImVec2(sp.x + avail, cy + track_h*.5f), IM_COL32(39,44,54,255), 2.0f);
    float knob_x = sp.x + 6.0f + ratio * std::max(1.0f, avail - 12.0f);
    dl->AddRectFilled(ImVec2(sp.x, cy - track_h*.5f), ImVec2(knob_x, cy + track_h*.5f), red, 2.0f);
    dl->AddCircleFilled(ImVec2(knob_x, cy), ImGui::IsItemHovered() || ImGui::IsItemActive() ? 7.5f : 6.5f, IM_COL32(246,247,250,255), 24);
    dl->AddCircle(ImVec2(knob_x, cy), ImGui::IsItemHovered() || ImGui::IsItemActive() ? 7.5f : 6.5f, IM_COL32(20,22,28,160), 24, 1.2f);
    ImGui::Spacing();
    ImGui::PopID();
    return changed;
}
bool pill_tabs(const char* id, const char* const* labels, int count, int& selected) {
    ImGui::PushID(id);
    bool changed = false;
    auto* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine(0, 4);
        auto ts = ImGui::CalcTextSize(labels[i]);
        ImVec2 size(ts.x + 24.0f, 32.0f);
        auto p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton(labels[i], size)) {
            if (selected != i) { selected = i; changed = true; }
        }
        bool active = (selected == i);
        bool hovered = ImGui::IsItemHovered();
        if (active) dl->AddRectFilled(p, ImVec2(p.x+size.x, p.y+size.y), elevated, 7.0f);
        else if (hovered) dl->AddRectFilled(p, ImVec2(p.x+size.x, p.y+size.y), IM_COL32(25,28,35,255), 7.0f);
        dl->AddText(ImVec2(p.x + (size.x - ts.x)*.5f, p.y + (size.y - ts.y)*.5f), active ? red : (hovered ? white : muted), labels[i]);
    }
    ImGui::PopID();
    return changed;
}
bool button(const char* id, const char* text, ImVec2 size, bool primary) {
    ImGui::PushID(id);
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, red);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(240,82,91,255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(194,47,60,255));
    }
    bool hit = ImGui::Button(text,size);
    if (primary) ImGui::PopStyleColor(3);
    ImGui::PopID(); return hit;
}
void row(const char* text, const std::string& value) {
    float x = ImGui::GetCursorPosX();
    float available = ImGui::GetContentRegionAvail().x;
    float value_width = ImGui::CalcTextSize(value.c_str()).x;
    label(text,muted);
    ImGui::SameLine(x+std::max(available*.46f,available-value_width));
    label(value.c_str());
}
void begin_card(const char* id, ImVec2 size, const char* title, const char* icon) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg,panel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16,14));
    ImGuiChildFlags cflags = ImGuiChildFlags_AlwaysUseWindowPadding;
    if (size.y <= 0.0f) cflags |= ImGuiChildFlags_AutoResizeY;
    ImGui::BeginChild(id,size,cflags,ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    auto p = ImGui::GetWindowPos(); auto s = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddRect(p,ImVec2(p.x+s.x,p.y+s.y),border,10);
    if (title) {
        if (icon) { label(icon,red); ImGui::SameLine(0,8); }
        label(title,muted,bold);
        ImGui::Spacing();
    }
}
void end_card() { ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor(); }
void image_box(ID3D11ShaderResourceView* texture, ImVec2 size, const char* fallback, float rounding, ImVec2 uv0, ImVec2 uv1) {
    auto p = ImGui::GetCursorScreenPos();
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x+size.x, p.y+size.y), IM_COL32(30,34,42,255), rounding);
    if (texture) {
        dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)), p, ImVec2(p.x+size.x, p.y+size.y), uv0, uv1, IM_COL32_WHITE, rounding);
    } else if (fallback && *fallback) {
        auto extent = ImGui::CalcTextSize(fallback);
        dl->AddText(ImVec2(p.x+(size.x-extent.x)*.5f, p.y+(size.y-extent.y)*.5f), muted, fallback);
    }
    dl->AddRect(p, ImVec2(p.x+size.x, p.y+size.y), border, rounding);
    ImGui::Dummy(size);
}
std::string humanize(std::string value) {
    for (const std::string prefix : {"npc_dota_hero_", "item_"})
        if (value.starts_with(prefix)) { value.erase(0,prefix.size()); break; }
    if (value == "magnataur") return "Magnus";
    if (value == "nevermore") return "Shadow Fiend";
    if (value == "zuus") return "Zeus";
    if (value == "rattletrap") return "Clockwerk";
    if (value == "shredder") return "Timbersaw";
    if (value == "furion") return "Nature's Prophet";
    if (value == "skeleton_king") return "Wraith King";
    if (value == "wisp") return "Io";
    if (value == "abyssal_underlord") return "Underlord";
    if (value == "obsidian_destroyer") return "Outworld Destroyer";
    if (value == "windrunner") return "Windranger";
    if (value == "necrolyte") return "Necrophos";
    if (value == "queenofpain") return "Queen of Pain";
    if (value == "vengefulspirit") return "Vengeful Spirit";
    if (value == "doom_bringer") return "Doom";
    if (value == "treant") return "Treant Protector";
    if (value == "centaur") return "Centaur Warrunner";
    if (value == "npc_dota_hero_" || value.empty() || value == "--") return "--";
    bool first = true;
    for (auto& ch : value) {
        if (ch == '_') { ch = ' '; first = true; }
        else if (first) { ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); first = false; }
    }
    return value;
}
static std::wstring lower(const std::string& value) {
    int count = MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,nullptr,0);
    if (count <= 0) return {};
    std::wstring wide(count,L'\0'); MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,wide.data(),count);
    CharLowerBuffW(wide.data(),count); wide.pop_back(); return wide;
}
bool matches(const std::string& value, const std::string& query) { return query.empty() || lower(value).find(lower(query)) != std::wstring::npos; }
}
