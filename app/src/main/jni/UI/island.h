// ============================================================
//  include/UI/island.h — 灵动岛窗口动画引擎（从模板抽离，纯 ImGui）
//  来源：imgui-test-c(最终)-1.3 jni/include/animation/animation.h
//  移植：去掉对 AndroidImgui/TouchHelperA 的依赖，只保留 ImGui 动画
// ============================================================
#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include <cmath>

// ---------- 辅助：计算两点之间的距离 ----------
inline float dist2D(float x1, float y1, float x2, float y2) {
    float dx = x1 - x2;
    float dy = y1 - y2;
    return std::sqrt(dx * dx + dy * dy);
}

// ---------- 1. 动画插值引擎 ----------
inline void Anim_Float(float& curr, float target, float speed, float dt) {
    curr += (target - curr) * speed * dt;
    if (fabsf(curr - target) < 0.15f) curr = target;
}

// ---------- 2. 窗口形态枚举 ----------
enum AnimState {
    STATE_MINIMIZED,  // 灵动岛迷你模式（顶部小胶囊）
    STATE_FULL        // 完整窗口模式
};

// ---------- 3. 灵动岛状态存储 ----------
struct IslandContext {
    AnimState state         = STATE_FULL;
    bool      transitioning = false;

    float curX = 100, curY = 150;   // 动画实时坐标
    float curW = 360, curH = 500;   // 动画实时宽高
    float contentAlpha = 1.0f;

    float userX = -1, userY = 120;  // 用户拖拽记忆
    float userW = 360, userH = 540;

    static constexpr float islandW = 260;   // 灵动岛宽度
    static constexpr float islandH = 48;    // 灵动岛高度
    static constexpr float islandY = 35;    // 距顶部距离

    static constexpr float speed = 14.0f;
    static constexpr float kTapThreshold = 50.0f;
};

// ---------- 4. 窗口位置/大小动画更新 ----------
inline bool Island_UpdateTarget(IslandContext& ctx, float screenW, float screenH, float dt) {
    float tx, ty, tw, th, ta;
    if (ctx.state == STATE_MINIMIZED) {
        tw = ctx.islandW;
        th = ctx.islandH;
        tx = (screenW - tw) * 0.5f;
        ty = ctx.islandY;
        ta = 0.0f;
    } else {
        tw = ctx.userW;
        th = ctx.userH;
        tx = ctx.userX;
        ty = ctx.userY;
        ta = 1.0f;
    }

    if (ctx.transitioning) {
        Anim_Float(ctx.curX, tx, ctx.speed, dt);
        Anim_Float(ctx.curY, ty, ctx.speed, dt);
        Anim_Float(ctx.curW, tw, ctx.speed, dt);
        Anim_Float(ctx.curH, th, ctx.speed, dt);
        Anim_Float(ctx.contentAlpha, ta, 15.0f, dt);

        ImGui::SetNextWindowPos(ImVec2(ctx.curX, ctx.curY));
        ImGui::SetNextWindowSize(ImVec2(ctx.curW, ctx.curH));

        if (fabsf(ctx.curW - tw) < 0.5f &&
            fabsf(ctx.curH - th) < 0.5f &&
            fabsf(ctx.curX - tx) < 0.5f) {
            ctx.transitioning = false;
        }
        return true;
    }

    if (ctx.state == STATE_MINIMIZED) {
        ImGui::SetNextWindowPos(ImVec2(tx, ty));
        ImGui::SetNextWindowSize(ImVec2(tw, th));
    } else {
        ImGui::SetNextWindowPos(ImVec2(ctx.userX, ctx.userY), ImGuiCond_Once);
        ImGui::SetNextWindowSize(ImVec2(ctx.userW, ctx.userH), ImGuiCond_Once);
    }
    return false;
}

// ---------- 5. 灵动岛迷你栏绘制（点击展开 + 跑马灯） ----------
inline bool Island_DrawMiniBar(ImDrawList* dl, ImVec2 pos, ImVec2 size, const char* text, float time) {
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(0)) {
        float cx = pos.x + size.x * 0.5f;
        float cy = pos.y + size.y * 0.5f;
        if (dist2D(io.MousePos.x, io.MousePos.y, cx, cy) <= IslandContext::kTapThreshold) {
            return true;
        }
    }

    ImVec2 textPos(pos.x + 16, pos.y + (size.y - ImGui::GetTextLineHeight()) * 0.5f);
    ImVec2 textSize = ImGui::CalcTextSize(text);
    float  maxWidth = size.x - 30;

    dl->PushClipRect(ImVec2(pos.x + 12, pos.y), ImVec2(pos.x + size.x - 12, pos.y + size.y), true);

    if (textSize.x > maxWidth) {
        float loop   = textSize.x + 50;
        float offset = fmodf(time * 45.0f, loop);
        dl->AddText(ImVec2(textPos.x - offset, textPos.y), IM_COL32(0, 255, 230, 255), text);
        dl->AddText(ImVec2(textPos.x - offset + loop, textPos.y), IM_COL32(0, 255, 230, 255), text);
    } else {
        dl->AddText(textPos, IM_COL32(0, 255, 230, 255), text);
    }

    dl->PopClipRect();
    return false;
}

// ---------- 6. 红绿灯三点（最小化按钮） ----------
// 点击判定只命中圆点本身（半径 8.5 + 5px 余量），
// 避免窗口空白/标题栏误触导致缩窗、且把 UP 事件泄露给游戏触发退出。
// ---------- 7. 右上角关闭按钮（❌）----------
// 点击后和红绿灯一样：缩小成灵动岛 + 粒子消散，不是退出。
// winW 是当前窗口宽度，按钮贴在窗口右上角。
inline bool Island_DrawCloseButton(ImVec2 winPos, float winW) {
    const float visR = 17.0f;    // 视觉半径
    const float hitR = 30.0f;    // 命中半径（比视觉大一圈，好点）
    const float padR = 34.0f;    // 距右边距

    float cx = winPos.x + winW - padR;
    float cy = winPos.y + 30.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiIO& io = ImGui::GetIO();
    bool hovered = dist2D(io.MousePos.x, io.MousePos.y, cx, cy) <= hitR;

    // 底圆：hover 时更亮
    dl->AddCircleFilled(ImVec2(cx, cy), visR,
                        hovered ? IM_COL32(255, 95, 87, 90) : IM_COL32(0, 0, 0, 55));
    dl->AddCircle(ImVec2(cx, cy), visR,
                  hovered ? IM_COL32(255, 120, 110, 220) : IM_COL32(160, 150, 160, 150),
                  32, 1.6f);

    // ✕ 两道斜线
    const float s = visR * 0.46f;
    ImU32 xCol = hovered ? IM_COL32(255, 255, 255, 245) : IM_COL32(110, 100, 115, 220);
    dl->AddLine(ImVec2(cx - s, cy - s), ImVec2(cx + s, cy + s), xCol, 2.8f);
    dl->AddLine(ImVec2(cx - s, cy + s), ImVec2(cx + s, cy - s), xCol, 2.8f);

    if (ImGui::IsMouseClicked(0) && hovered) return true;
    return false;
}

inline bool Island_DrawTrafficLights(ImVec2 winPos) {
    const float visR = 8.5f;
    const float hitR = 22.0f;   // 命中半径：比视觉圆点大一圈，手指/鼠标都容易点中
                                // （原来是 14，实测在 PC/模拟器上很难精确命中）

    float cx[3] = { winPos.x + 25, winPos.x + 48, winPos.x + 71 };
    float cy    = winPos.y + 25;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(ImVec2(cx[0], cy), visR, IM_COL32(255, 95, 87, 255));
    dl->AddCircleFilled(ImVec2(cx[1], cy), visR, IM_COL32(255, 189, 46, 255));
    dl->AddCircleFilled(ImVec2(cx[2], cy), visR, IM_COL32(39, 201, 63, 255));

    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(0)) {
        float mx = io.MousePos.x;
        float my = io.MousePos.y;
        for (int i = 0; i < 3; i++) {
            if (dist2D(mx, my, cx[i], cy) <= hitR) return true;
        }
    }
    return false;
}
