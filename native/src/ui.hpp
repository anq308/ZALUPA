#pragma once
#include <d3d11.h>
#include <imgui.h>
#include <filesystem>
#include <string>
namespace dx::ui {
inline ImFont* body = nullptr;
inline ImFont* bold = nullptr;
inline ImFont* heading = nullptr;
inline ImFont* caption = nullptr;
inline constexpr ImU32 background = IM_COL32(16,18,22,255);
inline constexpr ImU32 rail = IM_COL32(13,15,19,255);
inline constexpr ImU32 sidebar = IM_COL32(18,20,25,255);
inline constexpr ImU32 panel = IM_COL32(23,26,32,255);
inline constexpr ImU32 elevated = IM_COL32(31,35,43,255);
inline constexpr ImU32 border = IM_COL32(36,40,49,255);
inline constexpr ImU32 red = IM_COL32(225,59,72,255);
inline constexpr ImU32 red_soft = IM_COL32(98,31,40,255);
inline constexpr ImU32 white = IM_COL32(236,238,242,255);
inline constexpr ImU32 muted = IM_COL32(130,138,156,255);
inline constexpr ImU32 green = IM_COL32(76,193,144,255);
inline constexpr ImU32 blue = IM_COL32(78,142,233,255);
inline constexpr ImU32 amber = IM_COL32(240,184,76,255);
inline constexpr const char* home = "\xef\x80\x95";
inline constexpr const char* hero = "\xef\x80\x87";
inline constexpr const char* bolt = "\xef\x83\xa7";
inline constexpr const char* bag = "\xef\x8a\x90";
inline constexpr const char* code = "\xef\x84\xa1";
inline constexpr const char* plug = "\xef\x87\xa6";
inline constexpr const char* gear = "\xef\x80\x93";
inline constexpr const char* globe = "\xef\x82\xac";
inline constexpr const char* search = "\xef\x80\x82";
inline constexpr const char* clock = "\xef\x80\x97";
inline constexpr const char* coins = "\xef\x94\x9e";
inline constexpr const char* chart = "\xef\x88\x81";
inline constexpr const char* refresh = "\xef\x80\xa1";
inline constexpr const char* folder = "\xef\x81\xbc";
inline constexpr const char* check = "\xef\x80\x8c";
inline constexpr const char* chevron = "\xef\x81\x94";
inline constexpr const char* close = "\xef\x80\x8d";
inline constexpr const char* minus = "\xef\x81\xa8";
inline constexpr const char* expand = "\xef\x81\xa5";
inline constexpr const char* download = "\xef\x80\x99";
inline constexpr const char* play = "\xef\x81\x8b";
inline constexpr const char* info = "\xef\x81\x9a";
inline constexpr const char* eye = "\xef\x81\xae";
inline constexpr const char* shield = "\xef\x8f\xad";
inline constexpr const char* crosshair = "\xef\x81\x9b";
inline constexpr const char* camera = "\xef\x80\xb0";
inline constexpr const char* sliders = "\xef\x87\x9e";
inline constexpr const char* arrow_up = "\xef\x81\xb7";
inline constexpr const char* arrow_down = "\xef\x81\xb8";
inline constexpr const char* warning = "\xef\x81\xb1";
void setup(const std::filesystem::path& root);
bool toggle(const char* id, bool& value);
bool slider(const char* id, const char* label, float& value, float lo, float hi, const char* fmt, ID3D11ShaderResourceView* tex = nullptr, const char* glyph = nullptr);
bool pill_tabs(const char* id, const char* const* labels, int count, int& selected);
bool button(const char* id, const char* label, ImVec2 size, bool primary = false);
void label(const char* text, ImU32 color = white, ImFont* font = nullptr);
void wrapped(const char* text, ImU32 color = muted);
void row(const char* label, const std::string& value);
void begin_card(const char* id, ImVec2 size, const char* title = nullptr, const char* icon = nullptr);
void end_card();
void image_box(ID3D11ShaderResourceView* texture, ImVec2 size, const char* fallback, float rounding = 6.0f, ImVec2 uv0 = ImVec2(0,0), ImVec2 uv1 = ImVec2(1,1));
std::string humanize(std::string value);
bool matches(const std::string& value, const std::string& query);
}
