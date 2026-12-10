#pragma once
#include "imgui.h"

namespace ImGui {
    extern ImFont* SystemFont;
    const ImWchar* GetGlyphRangesChineseSimplifiedOfficial();
    const ImWchar* GetGlyphRangesChineseTraditionalOfficial();
    bool My_Android_LoadSystemFont(float SizePixels);
    ImFont* My_AddFontFromFileTTF(const char* filename, float size_pixels, const ImFontConfig* font_cfg_template, const ImWchar* glyph_ranges);
}
