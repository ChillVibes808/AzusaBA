#pragma once
#include "Includes.h"
#include <cstdint>
#include <cstdio>

// 默认全部关闭
struct sConfig {
    struct sMemoryLobby {
        bool unlockAllMemoryLobby = false;
        bool replaceCharacter = false;
        long long characterId = 10059;  // 只在开关打开时生效
        bool globalReplace = false;     // 默认关闭
        bool autoApply = false;
    };

    // 战斗功能（服务器有校验，封号风险自负）
    struct sBattle {
        bool enableDamageMult = false;      // 伤害倍率
        int damageMultiplier = 10;
        bool enableGodMode = false;         // 锁血（受击倍率归零）
        bool enableMoveSpeed = false;       // 移速倍率
        int moveSpeedMultiplier = 3;
        bool enableAttackRange = false;     // 射程倍率
        int attackRangeMultiplier = 3;
        bool enableFireRate = false;        // 枪械射速
        int fireRateMultiplier = 5;
    };

    // UI 特效与外观设置
    struct sUI {
        bool enableRain = false;        // 下雨特效
        bool enableSnow = false;        // 下雪特效
        int  fontScalePercent = 100;    // 字号缩放（50~150，100=默认）
    };

    // 大厅人物外观（都是本地视觉，不改服务器数据）
    struct sLobbyLook {
        bool  autoRotate = false;       // 自动旋转
        int   rotateSpeedDeg = 30;     // 每秒旋转角度
        bool  customScale = false;      // 自定义大小
        int   scalePercent = 100;       // 缩放百分比（30~300）
        bool  upsideDown = false;       // 倒立
    };

    // 本地等级（只改本地显示，服务器数据不变）
    struct sLocalLevel {
        //  必须默认关闭：开启后 AccountDB.get_Level 返回 90，
        // 获胜结算走升级流程时会去查 AccountLevelExcel[91] → 空行 →
        // __strcmp(null) → SIGSEGV（tombstone_22 的根因）。
        bool enable = false;
        int  level = 90;                // 1~90
    };

    sMemoryLobby memoryLobby;
    sBattle battle;
    sUI ui;
    sLobbyLook lobbyLook;
    sLocalLevel localLevel;

    int version = 8;
};

extern sConfig Config;

void reset_config();
int save_config(const char* filename);
int load_config(const char* filename);
