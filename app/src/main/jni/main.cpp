// ============================================================================
//  Blue Archive - Azusa /

// ============================================================================
#include "Includes.h"
#include "Tools/Tools.h"
#include "Game/Config.h"
#include "ImGui/Font.h"
#include "ImGui/my_imgui.h"
#include "xdl/xdl.h"
#include "libs/dobby.h"
#include "Includes/Logger.h"
#include "il2cppApi/il2cpp-api-functions.h"
#include "il2cppApi/il2cpp_dump.h"
#include "UI/ui_images.h"
#include "UI/island.h"
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <cmath>
#include <ctime>
#include <mutex>
#include <cstdlib>

// ---------------------------------------------------------------------------
// 日志：Logger.h 的 LOGD/LOGE 会把格式串 OBFUSCATE 掉（XOR），logcat 里
// grep 不到中文关键字，排查时非常不方便。这里改成明文，并额外写文件。
// ---------------------------------------------------------------------------
#undef LOGD
#undef LOGE
#undef LOGI
#undef LOGW

static char g_nativeLogPath[512] = {0};

static void NLogToFile(const char* line) {
    if (g_nativeLogPath[0] == 0) return;
    int fd = syscall(56 /*SYS_openat*/, -100 /*AT_FDCWD*/, g_nativeLogPath,
                     0x441 /*O_WRONLY|O_CREAT|O_APPEND*/, 0644);
    if (fd < 0) return;
    syscall(64 /*SYS_write*/, fd, line, strlen(line));
    syscall(57 /*SYS_close*/, fd);
}

// 默认日志落点：Java 还没传参时也能写到一个我能读到的地方
static void EnsureDefaultLogPath() {
    if (g_nativeLogPath[0] != 0) return;
    const char* cands[] = {
        OBFUSCATE("/sdcard/Android/data/com.RoamingStar.BlueArchive/files/azusa_native_log.txt"),
        OBFUSCATE("/sdcard/Android/data/com.nexon.bluearchive/files/azusa_native_log.txt"),
        OBFUSCATE("/sdcard/Android/data/com.YostarJP.BlueArchive/files/azusa_native_log.txt"),
        OBFUSCATE("/sdcard/Android/data/com.RoamingStar.BlueArchive.bilibili/files/azusa_native_log.txt"),
        OBFUSCATE("/data/local/tmp/azusa_native_log.txt"),
    };
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        int fd = syscall(56, -100, cands[i], 0x441, 0644);
        if (fd >= 0) {
            syscall(57, fd);
            strncpy(g_nativeLogPath, cands[i], sizeof(g_nativeLogPath) - 1);
            g_nativeLogPath[sizeof(g_nativeLogPath) - 1] = 0;
            return;
        }
    }
}

#define NLOG(level, fmt, ...) do {                                        \
        EnsureDefaultLogPath();                                           \
        char _b[1024];                                                    \
        int _n = snprintf(_b, sizeof(_b), fmt "\n", ##__VA_ARGS__);       \
        if (_n > 0) {                                                     \
            __android_log_print(level, "AzusaNative", "%s", _b);          \
            NLogToFile(_b);                                               \
        }                                                                 \
    } while (0)

#define LOGD(...) NLOG(ANDROID_LOG_INFO,  __VA_ARGS__)
#define LOGI(...) NLOG(ANDROID_LOG_INFO,  __VA_ARGS__)
#define LOGW(...) NLOG(ANDROID_LOG_WARN,  __VA_ARGS__)
#define LOGE(...) NLOG(ANDROID_LOG_ERROR, __VA_ARGS__)

// ==================== hook 入口追踪 ====================
// 目的：崩溃后看日志最后一条 TRACE，就知道最后进入的是哪个 hook。
// 每个 hook 前 40 次全记，之后每 200 次记一次，避免高频 hook 拖慢游戏。
static void HookTrace(int idx, const char* name) {
    static volatile unsigned int seen[32] = {0};
    if (idx < 0 || idx >= 32) return;
    unsigned int c = __sync_fetch_and_add(&seen[idx], 1);
    if (c < 40 || (c % 200) == 0) {
        static volatile long seq = 0;
        LOGI("TRACE H%02d %s n=%u seq=%ld", idx, name, c + 1,
             (long)__sync_fetch_and_add(&seq, 1));
    }
}
#define HOOK_ENTER(idx, name) HookTrace((idx), (name))


// ==================== 全局 ====================
int glWidth = 0;
int glHeight = 0;
bool g_Initialized = false;
extern uintptr_t il2cpp_base;

// ---------- Java 回调（注入结果 Toast）----------
static JavaVM* g_vm = nullptr;
static jobject g_bridge = nullptr;
static jmethodID g_mOnInjected = nullptr;
static jmethodID g_mOnToggle = nullptr;
static jmethodID g_mNoticeRefresh = nullptr;   // Bridge.refreshNotice(Z)V
static jmethodID g_mBgRefresh = nullptr;       // Bridge.refreshBg(Z)V
static jmethodID g_mOpenUrl = nullptr;         // Bridge.openUrl(Ljava/lang/String;)V
static int g_lastInjectOk = -1;      // 上次注入结果（供 setBridge 补发）
static int g_lastInjectTotal = -1;

static void NotifyInjected(int okHooks, int totalHooks) {
    g_lastInjectOk = okHooks;
    g_lastInjectTotal = totalHooks;

    if (!g_vm || !g_bridge || !g_mOnInjected) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    env->CallVoidMethod(g_bridge, g_mOnInjected, (jint)okHooks, (jint)totalHooks);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) g_vm->DetachCurrentThread();
}

static void NotifyToggle(bool opened) {
    if (!g_vm || !g_bridge || !g_mOnToggle) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    env->CallVoidMethod(g_bridge, g_mOnToggle, (jboolean)opened);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) g_vm->DetachCurrentThread();
}

static void* g_memoryLobbyData = nullptr;
static void* g_characterData = nullptr;

std::map<long long, std::string> dynamicCharacterMap;
static bool g_needCharListUpdate = false;
static bool g_charListReady = false;

typedef void* (*GetNameString_t)(void* thisPtr, long long characterId);
static GetNameString_t CharacterData_GetPersonalNameString = nullptr;
static GetNameString_t CharacterData_GetDevNameString = nullptr;
static GetNameString_t CharacterData_GetFullNameString = nullptr;

// ==================== 版本号（改这里就够了）====================
#define AZUSA_VERSION      "5.2.5"
#define AZUSA_GAME_VERSION "3.0.2"

// ==================== 颜色 / 样式 ====================
static const ImU32 COL_ACCENT      = IM_COL32(255, 138, 178, 255);
static const ImU32 COL_ACCENT_DIM  = IM_COL32(255, 138, 178, 90);
static const ImU32 COL_TRACK_OFF   = IM_COL32(190, 190, 200, 255);
static const ImU32 COL_TEXT        = IM_COL32(38, 30, 42, 255);
static const ImU32 COL_TEXT_DIM    = IM_COL32(110, 100, 118, 255);
static const ImU32 COL_WHITE       = IM_COL32(255, 255, 255, 255);
// 参考图风格：主蓝 + 左栏浅灰 + 内容白卡
static const ImU32 COL_BRAND       = IM_COL32(47, 128, 237, 255);
static const ImU32 COL_BRAND_DARK  = IM_COL32(30, 96, 190, 255);
static const ImU32 COL_SIDEBAR     = IM_COL32(240, 242, 247, 255);
static const ImU32 COL_CARD        = IM_COL32(255, 255, 255, 248);
static const ImU32 COL_CARD_BG     = IM_COL32(245, 247, 252, 255);
static const ImU32 COL_LINE        = IM_COL32(230, 230, 235, 255);
static const ImU32 COL_DOT_GREEN   = IM_COL32(52, 199, 89, 255);

// ==================== 点击捕获（防丢帧）====================
// MotionEventClick 里置位，绘制时消费一次。用于在「DOWN/UP 落在同一帧」时
// 仍能识别出一次点击（ImGui 自带的 IsMouseClicked 在这种情况下会漏掉）。
static bool g_tapPending = false;
static float g_tapX = 0.0f, g_tapY = 0.0f;
static long long g_tapAt = 0;

// 跨线程安全的时间戳（MotionEventClick 跑在 Java UI 线程，
// 不能用 ImGui::GetTime() —— 那是渲染线程的 thread_local 状态）
static long long TapNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

// 取一次点击（取完清空）。maxAgeMs 毫秒内的才算有效，避免积压的旧点击延迟生效。
static bool TakeTap(float* outX, float* outY, long long maxAgeMs = 400) {
    if (!g_tapPending) return false;
    long long age = TapNowMs() - g_tapAt;
    g_tapPending = false;
    if (age > maxAgeMs || age < 0) return false;
    if (outX) *outX = g_tapX;
    if (outY) *outY = g_tapY;
    return true;
}

// ==================== il2cpp 字符串 ====================
static std::string ReadIl2CppString(void* str) {
    if (!str) return "";
    int len = *(int*)((uintptr_t)str + 0x10);
    if (len <= 0 || len > 512) return "";
    char16_t* chars = (char16_t*)((uintptr_t)str + 0x14);
    std::string result;
    result.reserve(len * 3);
    for (int i = 0; i < len; i++) {
        char16_t c = chars[i];
        if (c < 0x80) {
            result += (char)c;
        } else if (c < 0x800) {
            result += (char)(0xC0 | (c >> 6));
            result += (char)(0x80 | (c & 0x3F));
        } else if (c >= 0xD800 && c <= 0xDBFF) {
            if (i + 1 < len) {
                char16_t c2 = chars[i + 1];
                if (c2 >= 0xDC00 && c2 <= 0xDFFF) {
                    uint32_t cp = 0x10000 + ((uint32_t)(c - 0xD800) << 10) + (uint32_t)(c2 - 0xDC00);
                    result += (char)(0xF0 | (cp >> 18));
                    result += (char)(0x80 | ((cp >> 12) & 0x3F));
                    result += (char)(0x80 | ((cp >> 6) & 0x3F));
                    result += (char)(0x80 | (cp & 0x3F));
                    i++;
                    continue;
                }
            }
            result += '?';
        } else if (c >= 0xDC00 && c <= 0xDFFF) {
            result += '?';
        } else {
            result += (char)(0xE0 | (c >> 12));
            result += (char)(0x80 | ((c >> 6) & 0x3F));
            result += (char)(0x80 | (c & 0x3F));
        }
    }
    return result;
}

// 判断 CharacterData 是否真的初始化完成。
// dump: MX.Data.CharacterData
//   characterSpawnTempleteIdDic @ 0x28
//   characterDic                @ 0x30   ← 名字查询靠它
// 游戏初始化早期 dic 还是 null，此时调 GetCharacterPersonalNameString
// 会直接访问 dic+0x10 → SIGSEGV (fault addr 0x10)。这就是闪退的真凶。
static bool IsValidManagedPtr(void* ptr);   // 前置声明（定义在后面）
static long long NowMs();                   // 前置声明
static void RestorePlayerHp(void* instance, void* stat);  // 前置声明

static bool CharacterDataReady() {
    if (!g_characterData) return false;
    if (!IsValidManagedPtr(g_characterData)) return false;
    void* dic = *(void**)((uintptr_t)g_characterData + 0x30);
    if (!IsValidManagedPtr(dic)) return false;
    int count = *(int*)((uintptr_t)dic + 0x20);   // Dictionary._count
    return count > 0;
}

static std::string NameOf(long long id) {
    // 严格前置校验：任何一个字段不合法就返回空，绝不去调游戏方法
    if (!CharacterDataReady()) return "";
    if (CharacterData_GetPersonalNameString) {
        std::string s = ReadIl2CppString(CharacterData_GetPersonalNameString(g_characterData, id));
        if (!s.empty()) return s;
    }
    if (CharacterData_GetFullNameString) {
        std::string s = ReadIl2CppString(CharacterData_GetFullNameString(g_characterData, id));
        if (!s.empty()) return s;
    }
    return "";
}

static std::string DevOf(long long id) {
    if (!CharacterDataReady() || !CharacterData_GetDevNameString) return "";
    return ReadIl2CppString(CharacterData_GetDevNameString(g_characterData, id));
}

// ==================== 托管内存直读 ====================
static bool IsValidManagedPtr(void* ptr) {
    if (!ptr) return false;
    if ((uintptr_t)ptr < 0x1000) return false;
    void* klass = *(void**)ptr;
    if (!klass) return false;
    if ((uintptr_t)klass < 0x1000) return false;
    return true;
}

// MemoryLobbyData + 0x30 = Dictionary<long, List<MemoryLobbyExcel>> sortTable
// Entry: { int32 hashCode, int32 next, int64 key, void* value } = 24 bytes
static void* LookupSortTable(void* memoryLobbyData, long long characterId) {
    if (!memoryLobbyData) return nullptr;
    void* sortTable = *(void**)((uintptr_t)memoryLobbyData + 0x30);
    if (!IsValidManagedPtr(sortTable)) return nullptr;

    void* entriesArr = *(void**)((uintptr_t)sortTable + 0x18);
    int count = *(int*)((uintptr_t)sortTable + 0x20);
    if (!IsValidManagedPtr(entriesArr) || count <= 0 || count > 50000) return nullptr;

    char* entryData = (char*)((uintptr_t)entriesArr + 0x20);
    for (int i = 0; i < count; i++) {
        char* entry = entryData + (long long)i * 24;
        int32_t entryHash = *(int32_t*)(entry);
        if (entryHash < 0) continue;
        long long entryKey = *(long long*)(entry + 8);
        if (entryKey == characterId) {
            void* value = *(void**)(entry + 16);
            if (IsValidManagedPtr(value)) return value;
        }
    }
    return nullptr;
}

static int GetListCount(void* list) {
    if (!IsValidManagedPtr(list)) return 0;
    int c = *(int*)((uintptr_t)list + 0x18);
    return (c >= 0 && c < 50000) ? c : 0;
}

// MemoryLobbyExcel = { int32 bb_pos, int32 pad, ByteBuffer* bb } = 16 bytes（dump 已确认）
static bool CopyExcelFromList(void* list, int index, void* outExcel) {
    if (!IsValidManagedPtr(list) || !outExcel) return false;
    int count = *(int*)((uintptr_t)list + 0x18);
    if (index < 0 || index >= count || count > 50000) return false;
    void* itemsArr = *(void**)((uintptr_t)list + 0x10);
    if (!IsValidManagedPtr(itemsArr)) return false;

    char* excelData = (char*)((uintptr_t)itemsArr + 0x20 + (long long)index * 16);
    void* bb = *(void**)(excelData + 8);
    if (!bb) return false;
    memcpy(outExcel, excelData, 16);
    return true;
}

static void UpdateCharacterList() {
    if (!g_memoryLobbyData || !IsValidManagedPtr(g_memoryLobbyData)) return;
    // 名字查询依赖 CharacterData，没初始化完就只用 ID，避免碰到空字典
    const bool canName = CharacterDataReady();
    void* sortTable = *(void**)((uintptr_t)g_memoryLobbyData + 0x30);
    if (!IsValidManagedPtr(sortTable)) return;
    void* entriesArr = *(void**)((uintptr_t)sortTable + 0x18);
    int count = *(int*)((uintptr_t)sortTable + 0x20);
    if (!IsValidManagedPtr(entriesArr) || count <= 0 || count > 50000) return;

    char* entryData = (char*)((uintptr_t)entriesArr + 0x20);
    std::map<long long, std::string> newMap;
    for (int i = 0; i < count; i++) {
        char* entry = entryData + (long long)i * 24;
        if (*(int32_t*)(entry) < 0) continue;
        long long charId = *(long long*)(entry + 8);
        if (charId <= 0 || charId > 999999) continue;

        std::string personal = canName ? NameOf(charId) : std::string();
        std::string dev = canName ? DevOf(charId) : std::string();
        std::string name;
        if (!personal.empty() && !dev.empty()) name = personal + " [" + dev + "]";
        else if (!personal.empty()) name = personal;
        else {
            char buf[32];
            snprintf(buf, sizeof(buf), "ID_%lld", charId);
            name = buf;
        }
        newMap[charId] = name;
    }
    if (!newMap.empty()) {
        dynamicCharacterMap = newMap;
        g_charListReady = true;
        LOGD("character list: %zu", newMap.size());
    }
}

// ==================== 大厅人物外观（旋转 / 缩放 / 倒立）====================
// 思路：hook UILobbyContainer.SetLayerRecursive(Transform)，它在大厅容器初始化/
// 换人时会被调用，参数就是角色的 Transform 根节点。拿到后每帧改它的
// localRotation / localScale —— 纯粹本地视觉，不动任何服务器数据。
// Vector3 = {x,y,z}，Quaternion = {x,y,z,w}，都是 blittable struct，可直接构造。

struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };

static void* g_lobbyTr = nullptr;          // 大厅角色根 Transform（托管指针）
static bool  g_lobbyTrDirty = false;       // 需要重置回默认值（换人/新容器）
static float g_rotateAccum = 0.0f;         // 自动旋转累计角度

// ---- 通过 il2cpp_runtime_invoke 调 Unity API ----
// 绝对不能直接跳 methodPointer 调用：Transform 失效（换人/离开大厅/已销毁）时
// Unity 会抛 C# 异常，而本项目是 -fno-exceptions 编译的，异常穿到 C++ 层没人接
// → std::terminate → SIGABRT。实测崩溃栈：
//   libNeko.so → libil2cpp → libunity → libil2cpp → abort
//   Abort message: 'terminating with uncaught exception of type Il2CppExceptionWrapper'
// runtime_invoke 会把异常收进 exc 参数返回，我们检查即可，绝不崩游戏。
static const MethodInfo* g_miSetScale = nullptr;
static const MethodInfo* g_miSetRot = nullptr;
static const MethodInfo* g_miGetTransform = nullptr;
static bool g_unityApiReady = false;
static int  g_unityApiFail = 0;

// 按类名+方法名取 MethodInfo（不是 methodPointer）
static const MethodInfo* GetMethodInfo(const char* dll, const char* ns,
                                       const char* cls, const char* name, int argc) {
    if (!il2cpp_domain_get || !il2cpp_thread_attach) return nullptr;
    auto domain = il2cpp_domain_get();
    if (!domain) return nullptr;
    il2cpp_thread_attach(domain);
    size_t n = 0;
    auto asms = il2cpp_domain_get_assemblies(domain, &n);
    if (!asms) return nullptr;
    for (size_t i = 0; i < n; i++) {
        auto img = il2cpp_assembly_get_image(asms[i]);
        if (!img) continue;
        if (strcmp(il2cpp_image_get_name(img), dll) != 0) continue;
        auto klass = il2cpp_class_from_name(img, ns, cls);
        if (!klass) continue;
        const MethodInfo* mi = il2cpp_class_get_method_from_name((Il2CppClass*)klass, name, argc);
        if (mi) return mi;
    }
    return nullptr;
}

static void InitUnityApi() {
    if (g_unityApiReady) return;
    if (!il2cpp_runtime_invoke) { g_unityApiFail++; return; }
    if (!g_miSetScale) {
        g_miSetScale = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                     "Transform", "set_localScale", 1);
    }
    if (!g_miSetRot) {
        g_miSetRot = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                   "Transform", "set_localRotation", 1);
    }
    // 一并预取 get_transform，避免 SafeGetTransform 在游戏线程做 strcmp
    if (!g_miGetTransform) {
        g_miGetTransform = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                         "Component", "get_transform", 0);
        if (!g_miGetTransform) {
            g_miGetTransform = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                             "Transform", "get_transform", 0);
        }
    }
    g_unityApiReady = (g_miSetScale && g_miSetRot && g_miGetTransform);
    if (g_unityApiReady) {
        LOGI("Unity API 就绪(runtime_invoke): setScale=%p setRot=%p",
             (void*)g_miSetScale, (void*)g_miSetRot);
    } else {
        g_unityApiFail++;
    }
}

// 安全调用：异常收进 exc，不影响游戏
static bool SafeSetScale(void* tr, Vec3 v) {
    if (!tr || !g_miSetScale || !il2cpp_runtime_invoke) return false;
    void* args[1] = { &v };
    Il2CppException* exc = nullptr;
    il2cpp_runtime_invoke(g_miSetScale, tr, args, &exc);
    if (exc) {
        static int s_n = 0;
        if (s_n++ < 3) LOGW("set_localScale 异常(已忽略)，Transform 可能已失效");
        return false;
    }
    return true;
}

static bool SafeSetRot(void* tr, Quat q) {
    if (!tr || !g_miSetRot || !il2cpp_runtime_invoke) return false;
    void* args[1] = { &q };
    Il2CppException* exc = nullptr;
    il2cpp_runtime_invoke(g_miSetRot, tr, args, &exc);
    if (exc) {
        static int s_n = 0;
        if (s_n++ < 3) LOGW("set_localRotation 异常(已忽略)，Transform 可能已失效");
        return false;
    }
    return true;
}

// ---- 前置声明（定义在后面的捕获段）----
static void* g_spineBases[64];
static int   g_spineBaseCount;
static void* SafeGetTransform(void* component);

// 对「正在执行 LateUpdate 的那个对象」施加变换。
// 关键安全性：只在对象自己的回调里动手 —— 此刻它必定存活，
// 不会出现缓存的 Transform 已销毁、再去访问就 SIGSEGV 的问题
// （tombstone_11 就是缓存悬空指针导致的 __strcmp_aarch64 崩溃）。
static void ApplyLookToAlive(void* component) {
    const bool any = Config.lobbyLook.autoRotate ||
                     Config.lobbyLook.customScale ||
                     Config.lobbyLook.upsideDown;
    if (!any || !component) return;

    // 注意：这里绝对不能调 InitUnityApi()。
    // GetMethodInfo 会遍历所有程序集并做 strcmp，在游戏线程（UnityMain）里做
    // 会和 il2cpp 内部状态竞争，实测崩在 __strcmp_aarch64（tombstone_11/12）。
    // MethodInfo 一律由我们自己的线程预先取好，这里只读缓存。
    if (!g_unityApiReady) return;

    void* tr = SafeGetTransform(component);
    if (!tr) return;

    float s = 1.0f;
    if (Config.lobbyLook.customScale) {
        int pct = Config.lobbyLook.scalePercent;
        if (pct < 30) pct = 30;
        if (pct > 300) pct = 300;
        s = (float)pct / 100.0f;
    }
    float sy = Config.lobbyLook.upsideDown ? -s : s;
    SafeSetScale(tr, Vec3{ s, sy, 1.0f });

    if (Config.lobbyLook.autoRotate) {
        // 用真实时间差算增量，不依赖别人的 tick
        static long long s_last = 0;
        long long now = TapNowMs();
        float dt = (s_last > 0) ? (float)(now - s_last) / 1000.0f : 0.016f;
        s_last = now;
        if (dt <= 0.0f || dt > 0.5f) dt = 0.016f;

        int spd = Config.lobbyLook.rotateSpeedDeg;
        if (spd < 5) spd = 5;
        if (spd > 720) spd = 720;
        g_rotateAccum += (float)spd * dt;
        while (g_rotateAccum >= 360.0f) g_rotateAccum -= 360.0f;

        float rad = g_rotateAccum * 3.14159265f / 180.0f;
        if (Config.lobbyLook.upsideDown) rad = -rad;
        float half = rad * 0.5f;
        SafeSetRot(tr, Quat{ 0.0f, 0.0f, sinf(half), cosf(half) });
    } else if (Config.lobbyLook.upsideDown) {
        SafeSetRot(tr, Quat{ 0.0f, 0.0f, 0.0f, 1.0f });
    }

    // 诊断：每 5 秒一次
    static long long s_log = 0;
    long long t = TapNowMs();
    if (t - s_log > 5000) {
        s_log = t;
        LOGI("外观生效: 角度=%.1f 缩放=%.2f 倒立=%d",
             g_rotateAccum, s, Config.lobbyLook.upsideDown ? 1 : 0);
    }
}

// 前置声明（TrackSpineBase 定义在后面）
static void TrackSpineBase(void* self);

// ==================== 3D 战斗角色（EntityVisual / CharacterVisual）====================
// Spine 只管 2D 立绘。战斗里的 3D 单位是 CharacterVisual : EntityVisual : MonoBehaviour，
// 根节点由 EntityVisual.get_MyTransform() 返回。<MyTransform>k__BackingField 偏移 0x38。
// 实测（v4.2.1）这样改 3D 角色旋转是有效的。
static const MethodInfo* g_miGetMyTransform = nullptr;

static void ApplyLookToEntity(void* entityVisual) {
    const bool any = Config.lobbyLook.autoRotate ||
                     Config.lobbyLook.customScale ||
                     Config.lobbyLook.upsideDown;
    if (!any || !entityVisual) return;
    if (!g_unityApiReady || !g_miGetMyTransform || !il2cpp_runtime_invoke) return;

    Il2CppException* exc = nullptr;
    Il2CppObject* trObj = il2cpp_runtime_invoke(g_miGetMyTransform, entityVisual, nullptr, &exc);
    if (exc || !trObj) return;

    // 3D 模型倒立绕 Z 轴转 180°（y 取负会压成镜像，3D 里很难看）
    float s = 1.0f;
    if (Config.lobbyLook.customScale) {
        int pct = Config.lobbyLook.scalePercent;
        if (pct < 30) pct = 30;
        if (pct > 300) pct = 300;
        s = (float)pct / 100.0f;
    }
    SafeSetScale((void*)trObj, Vec3{ s, s, s });

    if (Config.lobbyLook.autoRotate) {
        static long long s_last = 0;
        long long now = TapNowMs();
        float dt = (s_last > 0) ? (float)(now - s_last) / 1000.0f : 0.016f;
        s_last = now;
        if (dt <= 0.0f || dt > 0.5f) dt = 0.016f;
        int spd = Config.lobbyLook.rotateSpeedDeg;
        if (spd < 5) spd = 5;
        if (spd > 720) spd = 720;
        g_rotateAccum += (float)spd * dt;
        while (g_rotateAccum >= 360.0f) g_rotateAccum -= 360.0f;
        float rad = g_rotateAccum * 3.14159265f / 180.0f;
        if (Config.lobbyLook.upsideDown) rad += 3.14159265f;
        float half = rad * 0.5f;
        SafeSetRot((void*)trObj, Quat{ 0.0f, 0.0f, sinf(half), cosf(half) });
    } else if (Config.lobbyLook.upsideDown) {
        SafeSetRot((void*)trObj, Quat{ 0.0f, 0.0f, 1.0f, 0.0f });
    }
}

static void (*old_EntityVisualAwake)(void* thisPtr) = nullptr;
void EntityVisual_Awake_Hook(void* thisPtr) {
    HOOK_ENTER(24, "EntityVisual_Awake_Hook");
    if (old_EntityVisualAwake) old_EntityVisualAwake(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToEntity(thisPtr);
}

static void (*old_EntityVisualStart)(void* thisPtr) = nullptr;
void EntityVisual_Start_Hook(void* thisPtr) {
    HOOK_ENTER(25, "EntityVisual_Start_Hook");
    if (old_EntityVisualStart) old_EntityVisualStart(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToEntity(thisPtr);
}

static void (*old_CharacterVisualLateUpdate)(void* thisPtr) = nullptr;
void CharacterVisual_LateUpdate_Hook(void* thisPtr) {
    HOOK_ENTER(26, "CharacterVisual_LateUpdate_Hook");
    if (old_CharacterVisualLateUpdate) old_CharacterVisualLateUpdate(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToEntity(thisPtr);
}

// ==================== 捕获战斗内角色骨架 ====================
// 用户明确：倒立/旋转/大小是「局内」（战斗）功能
// SpineBase : UnityEngine.MonoBehaviour，public SkeletonAnimation SkeletonAnimation（0x18），
// 每个战斗单位的骨架都挂在它身上。hook 它的 OnEnable/Awake 把实例收进来，
// 每帧对这些实例的 transform 施加变换。
// （数组与计数已在前面前置声明，这里只做说明）

static void TrackSpineBase(void* self) {
    if (!self || g_spineBaseCount >= 64) return;
    for (int i = 0; i < g_spineBaseCount; i++) {
        if (g_spineBases[i] == self) return;   // 已记录
    }
    g_spineBases[g_spineBaseCount++] = self;
    static int s_logged = 0;
    if (s_logged++ < 5) {
        LOGI("捕获战斗角色骨架 #%d: %p", g_spineBaseCount, self);
    }
}

// MonoBehaviour 是 Component 的子类，get_transform 在 Component 上
// （g_miGetTransform 已在上面声明）

static const MethodInfo* GetTransformMethod() {
    if (g_miGetTransform) return g_miGetTransform;
    g_miGetTransform = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                     "Component", "get_transform", 0);
    if (!g_miGetTransform) {
        g_miGetTransform = GetMethodInfo("UnityEngine.CoreModule.dll", "UnityEngine",
                                         "Transform", "get_transform", 0);
    }
    return g_miGetTransform;
}

// 安全调用 get_transform（异常收进 exc，不会崩）
static void* SafeGetTransform(void* component) {
    if (!component || !il2cpp_runtime_invoke) return nullptr;
    const MethodInfo* mi = g_miGetTransform;   // 只用预热好的缓存，不在这里查表
    if (!mi) return nullptr;
    Il2CppException* exc = nullptr;
    Il2CppObject* ret = il2cpp_runtime_invoke(mi, component, nullptr, &exc);
    if (exc || !ret) return nullptr;
    return ret;
}

// hook: Spine.Unity.SkeletonAnimation.LateUpdate()
// 这是每个角色骨架「每帧必走」的入口。之前的 SpineBase.OnEnable/Awake 实测
// 一次都没触发（战斗角色不走它），而 SkeletonRenderer.LateUpdate 也被
// SkeletonAnimation override 了，所以必须 hook 这个 override 本身。
static void (*old_SpineAnimLateUpdate)(void* thisPtr) = nullptr;
void SpineAnim_LateUpdate_Hook(void* thisPtr) {
    HOOK_ENTER(13, "SpineAnim_LateUpdate_Hook");
    if (old_SpineAnimLateUpdate) old_SpineAnimLateUpdate(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToAlive(thisPtr);   // 在自己回调里改，对象必然存活
}

// hook: SpineBase.OnEnable() —— 每次角色启用时登记
static void (*old_SpineBaseOnEnable)(void* thisPtr) = nullptr;
void SpineBase_OnEnable_Hook(void* thisPtr) {
    HOOK_ENTER(14, "SpineBase_OnEnable_Hook");
    if (old_SpineBaseOnEnable) old_SpineBaseOnEnable(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToAlive(thisPtr);
}

// hook: SpineBase.Awake() —— 双保险
static void (*old_SpineBaseAwake)(void* thisPtr) = nullptr;
void SpineBase_Awake_Hook(void* thisPtr) {
    HOOK_ENTER(15, "SpineBase_Awake_Hook");
    if (old_SpineBaseAwake) old_SpineBaseAwake(thisPtr);
    TrackSpineBase(thisPtr);
    ApplyLookToAlive(thisPtr);
}

// ==================== 已移除：AccountDB.get_Level 的 hook ====================
// ⚠️ 这组 hook 已永久删除，原因有实测证据（不是猜测）：
//
// 
static void* g_accountDB = nullptr;          // 不再捕获，恒为 nullptr

// 实测 AccountDB.get_Level() 从未被游戏调用（hook 装上但一次没进），
// 所以改它没用。真正给界面赋值的是 AccountLevelExpIndicator.SetLevelExp(level, exp, clear)，
// 这里直接改它的 level 参数，UI 就会显示自定义等级。
static const MethodInfo* g_miSetLabelText = nullptr;   // UILabel.set_text
static const MethodInfo* g_miSetSliderValue = nullptr; // UISlider.set_sliderValue

// ---- 等级标签实例登记表 ----
// 大厅和主页是两套界面、两个实例，各自刷新时机不同；
// 而且游戏后续的刷新会把我们改过的文本覆盖回去。
// 所以把所有见过的「带等级标签的对象」记下来，由驱动线程定期重刷，
// 任何一个界面被覆盖都能在 0.5 秒内纠正。
struct LevelLabelOwner { void* obj; int offset; };
static LevelLabelOwner g_lvOwners[16];
static int g_lvOwnerCount = 0;

static void RegisterLevelOwner(void* obj, int offset) {
    if (!obj || g_lvOwnerCount >= 16) return;
    for (int i = 0; i < g_lvOwnerCount; i++) {
        if (g_lvOwners[i].obj == obj && g_lvOwners[i].offset == offset) return;
    }
    g_lvOwners[g_lvOwnerCount].obj = obj;
    g_lvOwners[g_lvOwnerCount].offset = offset;
    g_lvOwnerCount++;
    LOGI("等级标签实例已登记 #%d obj=%p off=0x%x", g_lvOwnerCount, obj, offset);
}

// 把某个 owner 上 offset 处的 UILabel 文本改成自定义等级
static void ForceLevelLabel(void* owner, int offset) {
    if (!owner || !g_miSetLabelText || !il2cpp_runtime_invoke || !il2cpp_string_new) return;
    // owner 可能已被 Unity 销毁（切场景 / 获胜结算后大厅 UI 会整个回收）。
    // 必须先验对象头，否则读到野指针再拿去 invoke，il2cpp 内部会在
    // 解析类名时 __strcmp 崩掉（tombstone_22：fault addr 0x58）。
    if (!IsValidManagedPtr(owner)) return;
    void* label = *(void**)((char*)owner + offset);
    if (!label || !IsValidManagedPtr(label)) return;
    uintptr_t lp = (uintptr_t)label;
    if ((lp & 7) != 0 || lp < 0x1000) return;
    int lv = Config.localLevel.level;
    if (lv < 1) lv = 1;
    if (lv > 90) lv = 90;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", lv);
    Il2CppString* js = il2cpp_string_new(buf);
    if (!js) return;
    void* args[1] = { js };
    Il2CppException* exc = nullptr;
    il2cpp_runtime_invoke(g_miSetLabelText, label, args, &exc);

    // 
    // 注意：这只改本地显示，账号真实等级/经验仍在服务器，重登即恢复。
    if (offset == 0x20) {
        // expSlider 偏移 0x40
        void* slider = *(void**)((char*)owner + 0x40);
        uintptr_t sp = (uintptr_t)slider;
        if (slider && (sp & 7) == 0 && sp > 0x1000 && g_miSetSliderValue) {
            float full = 1.0f;
            void* a2[1] = { &full };
            Il2CppException* e2 = nullptr;
            il2cpp_runtime_invoke(g_miSetSliderValue, slider, a2, &e2);
        }
        // expLabel 偏移 0x30 —— 写成满级样式
        void* expLbl = *(void**)((char*)owner + 0x30);
        uintptr_t ep = (uintptr_t)expLbl;
        if (expLbl && (ep & 7) == 0 && ep > 0x1000 && g_miSetLabelText && il2cpp_string_new) {
            Il2CppString* ms = il2cpp_string_new("MAX");
            if (ms) {
                void* a3[1] = { ms };
                Il2CppException* e3 = nullptr;
                il2cpp_runtime_invoke(g_miSetLabelText, expLbl, a3, &e3);
            }
        }
    }
}

// 驱动线程定期调用：把所有登记过的等级标签重刷一遍
static void RefreshAllLevelLabels() {
    if (!Config.localLevel.enable) return;      // 默认关闭 → 这里直接返回，不碰任何对象
    static long long s_last = 0;
    long long now = TapNowMs();
    if (now - s_last < 500) return;
    s_last = now;
    // 倒序遍历，边刷边剔除已被销毁的 owner（对象头失效）
    for (int i = g_lvOwnerCount - 1; i >= 0; i--) {
        if (!IsValidManagedPtr(g_lvOwners[i].obj)) {
            LOGD("等级标签实例已失效，剔除 obj=%p", g_lvOwners[i].obj);
            g_lvOwners[i] = g_lvOwners[g_lvOwnerCount - 1];
            g_lvOwnerCount--;
            continue;
        }
        ForceLevelLabel(g_lvOwners[i].obj, g_lvOwners[i].offset);
    }
}

static void (*old_SetLevelExp)(void* thisPtr, int level, long long exp, bool clear) = nullptr;
static int s_sleLog = 0;

// 把 levelLabel(偏移 0x20) 的文本改掉。
// UILabel.set_text 在 BlueArchive.dll（不是 Assembly-CSharp.dll，之前查错程序集
// 导致 g_miSetLabelText 为空、改动无效）。
static void SetLevelLabelText(void* indicator, int lv) {
    if (!indicator || !g_miSetLabelText || !il2cpp_runtime_invoke || !il2cpp_string_new) return;
    void* label = *(void**)((char*)indicator + 0x20);   // private UILabel levelLabel
    if (!label) return;
    uintptr_t lp = (uintptr_t)label;
    if ((lp & 7) != 0 || lp < 0x1000) return;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", lv);
    Il2CppString* js = il2cpp_string_new(buf);
    if (!js) return;
    void* args[1] = { js };
    Il2CppException* exc = nullptr;
    il2cpp_runtime_invoke(g_miSetLabelText, label, args, &exc);
    if (!exc && s_sleLog < 5) {
        s_sleLog++;
        LOGI("等级标签已改为 %d", lv);
    }
}

void SetLevelExp_Hook(void* thisPtr, int level, long long exp, bool clear) {
    HOOK_ENTER(17, "SetLevelExp_Hook");
    // 关键：不再改 level 参数！
    // 之前直接改成 90 会让 SetLevelExp 内部去查 AccountLevelExcel[level+1]，
    // 表里没有 → 空引用 → __strcmp(null) → SIGSEGV（tombstone 15/16 的根因）。
    // 现在原样走完游戏逻辑，再把显示文本覆盖掉，既不崩也能改显示。
    if (old_SetLevelExp) old_SetLevelExp(thisPtr, level, exp, clear);

    RegisterLevelOwner(thisPtr, 0x20);       // AccountLevelExpIndicator.levelLabel
    if (!Config.localLevel.enable) return;
    ForceLevelLabel(thisPtr, 0x20);
}

// ---- 账号信息页立绘：UIAccountInfo.RefreshFavorite ----
// 这个页面的大立绘走 RefreshFavorite()（内部用 PortraitSpineCharacter，
// 字段在 UIAccountInfo+0x1C0）。它不走 UIService.LoadPortraitSpineCharacterAsync，
// 
// 做法：RefreshFavorite 执行完后，把 spineCharacter 上的角色换掉。
static void (*old_UIAccRefreshFav)(void* thisPtr) = nullptr;
static const MethodInfo* g_miSetRepresentative = nullptr;   // 备用

// 公共处理：从 UIAccountInfo 上取 spineCharacter(0x1C0) 并记录可用性。
// 实测 RefreshFavorite 时这个字段还是空的（立绘是异步加载的，之后才赋上），
// 所以 RefreshAll / OnOpened 里都再试一次。
static void TryAccountInfoSpine(void* thisPtr, const char* where) {
    if (!thisPtr) return;
    void* spine = *(void**)((char*)thisPtr + 0x1C0);
    uintptr_t sp = (uintptr_t)spine;
    bool ok = spine && (sp & 7) == 0 && sp > 0x1000;
    static int s_log = 0;
    if (s_log < 6) {
        s_log++;
        LOGI("账号信息页立绘探测[%s]: spineCharacter=%p (%s)",
             where, spine, ok ? "有效" : "空");
    }
}

void UIAccountInfo_RefreshFavorite_Hook(void* thisPtr) {
    HOOK_ENTER(20, "UIAccountInfo_RefreshFavorite_Hook");
    if (old_UIAccRefreshFav) old_UIAccRefreshFav(thisPtr);
    TryAccountInfoSpine(thisPtr, "RefreshFavorite");
}

// RefreshAll / OnOpened：页面打开时走，立绘可能已经异步加载完了
static void (*old_UIAccRefreshAll)(void* thisPtr) = nullptr;
void UIAccountInfo_RefreshAll_Hook(void* thisPtr) {
    HOOK_ENTER(21, "UIAccountInfo_RefreshAll_Hook");
    if (old_UIAccRefreshAll) old_UIAccRefreshAll(thisPtr);
    TryAccountInfoSpine(thisPtr, "RefreshAll");
}

static void (*old_UIAccOnOpened)(void* thisPtr, bool isBack) = nullptr;
void UIAccountInfo_OnOpened_Hook(void* thisPtr, bool isBack) {
    HOOK_ENTER(22, "UIAccountInfo_OnOpened_Hook");
    if (old_UIAccOnOpened) old_UIAccOnOpened(thisPtr, isBack);
    TryAccountInfoSpine(thisPtr, "OnOpened");
}

static void (*old_UIAccountInfoRefreshLv)(void* thisPtr) = nullptr;
void UIAccountInfo_RefreshLevelExp_Hook(void* thisPtr) {
    HOOK_ENTER(19, "UIAccountInfo_RefreshLevelExp_Hook");
    if (old_UIAccountInfoRefreshLv) old_UIAccountInfoRefreshLv(thisPtr);
    if (!thisPtr) return;
    if (!Config.localLevel.enable) return;
    if (!g_miSetLabelText || !il2cpp_runtime_invoke || !il2cpp_string_new) return;

    // 真实偏移（dump 3.0.2 已确
    //   private UILabel  level;     // 0xF8
    //   private UILabel  exp;       // 0x100
    //   private UISlider expGauge;  // 0x108
    //   private UnityEngine.GameObject maxLevelExp; // 0x118（满级用的对象）
    int lv = Config.localLevel.level;
    if (lv < 1) lv = 1;
    if (lv > 90) lv = 90;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", lv);

    // 1) 等级数字
    void* lvLbl = *(void**)((char*)thisPtr + 0xF8);
    uintptr_t lp = (uintptr_t)lvLbl;
    if (lvLbl && (lp & 7) == 0 && lp > 0x1000) {
        Il2CppString* js = il2cpp_string_new(buf);
        if (js) {
            void* a[1] = { js };
            Il2CppException* e = nullptr;
            il2cpp_runtime_invoke(g_miSetLabelText, lvLbl, a, &e);
            if (!e) {
                static int s_n = 0;
                if (s_n++ < 3) LOGI("账号信息页等级已改为 %d (label=%p)", lv, lvLbl);
            }
        }
    }

    //）
    if (lv >= 90 && g_miSetSliderValue) {
        void* slider = *(void**)((char*)thisPtr + 0x108);
        uintptr_t sp2 = (uintptr_t)slider;
        if (slider && (sp2 & 7) == 0 && sp2 > 0x1000) {
            float full = 1.0f;
            void* a2[1] = { &full };
            Il2CppException* e2 = nullptr;
            il2cpp_runtime_invoke(g_miSetSliderValue, slider, a2, &e2);
        }
        void* expLbl = *(void**)((char*)thisPtr + 0x100);
        uintptr_t ep = (uintptr_t)expLbl;
        if (expLbl && (ep & 7) == 0 && ep > 0x1000 && g_miSetLabelText && il2cpp_string_new) {
            Il2CppString* ms = il2cpp_string_new("MAX");
            if (ms) {
                void* a3[1] = { ms };
                Il2CppException* e3 = nullptr;
                il2cpp_runtime_invoke(g_miSetLabelText, expLbl, a3, &e3);
            }
        }
    }
}

// ---- 大厅账户信息里的等级标签（UILobbyAccountInfo.level，偏移 0x30）----
static void (*old_RefrehsLevelExp)(void* thisPtr) = nullptr;
void RefrehsLevelExp_Hook(void* thisPtr) {
    HOOK_ENTER(18, "RefrehsLevelExp_Hook");
    if (old_RefrehsLevelExp) old_RefrehsLevelExp(thisPtr);
    if (!thisPtr) return;
    RegisterLevelOwner(thisPtr, 0x30);       // UILobbyAccountInfo.level
    if (!Config.localLevel.enable) return;
    ForceLevelLabel(thisPtr, 0x30);
    LOGI("大厅等级标签已改为 %d", Config.localLevel.level);
}

// 保留空实现：每帧补写字段的方案已废弃（会写坏内存导致崩溃）
static void ApplyLocalLevel() {
    // intentionally empty
}

// ==================== 账号信息页等立绘：UIService.LoadPortraitSpineCharacterAsync ====================
// 账号信息页(UIAccountInfo)、ID卡(UIIdCard)、好友等都用这个方法加载 2D 立绘。
// 签名: (Int64 characterId, Transform parent, UIWidget renderOrder,
//        Action<PortraitSpineCharacter> callback, bool useDiorama, int formIndex)
// 只改第一个参数 characterId，其余原样透传。
static void (*old_LoadPortraitSpine)(long long charId, void* parent, void* renderOrder,
                                     void* callback, bool useDiorama, int formIndex) = nullptr;
void LoadPortraitSpine_Hook(long long charId, void* parent, void* renderOrder,
                            void* callback, bool useDiorama, int formIndex) {
    HOOK_ENTER(23, "LoadPortraitSpine_Hook");
    long long orig = charId;
    if (Config.memoryLobby.globalReplace && Config.memoryLobby.characterId > 0
            && charId != Config.memoryLobby.characterId) {
        charId = Config.memoryLobby.characterId;
        static int s_n = 0;
        if (s_n++ < 5) {
            LOGI("立绘替换: 原 %lld -> 目标 %lld", orig, charId);
        }
    }
    if (old_LoadPortraitSpine) {
        old_LoadPortraitSpine(charId, parent, renderOrder, callback, useDiorama, formIndex);
    }
}

// ==================== Hook: 数据实例 ====================
static void (*old_MemoryLobbyData_InitializeCommon)(void* thisPtr) = nullptr;
void MemoryLobbyData_InitializeCommon_Hook(void* thisPtr) {
    HOOK_ENTER(7, "MemoryLobbyData_InitializeCommon_Hook");
    if (old_MemoryLobbyData_InitializeCommon) old_MemoryLobbyData_InitializeCommon(thisPtr);
    if (thisPtr && IsValidManagedPtr(thisPtr)) {
        g_memoryLobbyData = thisPtr;
        g_needCharListUpdate = true;
        LOGD("MemoryLobbyData captured (InitializeCommon) %p", thisPtr);
    }
}

static void (*old_CharacterData_InitializeCommon)(void* thisPtr) = nullptr;
void CharacterData_InitializeCommon_Hook(void* thisPtr) {
    HOOK_ENTER(8, "CharacterData_InitializeCommon_Hook");
    if (old_CharacterData_InitializeCommon) old_CharacterData_InitializeCommon(thisPtr);
    if (thisPtr && IsValidManagedPtr(thisPtr)) {
        g_characterData = thisPtr;
        LOGD("CharacterData captured (InitializeCommon) %p", thisPtr);
    }
}

// ==================== Hook: 解锁判定 ====================
// 原则：old 指针为空 = 这个 hook 没装成功 = 不能改变任何行为。
// 关闭时一律原样转发，保证游戏行为与未注入完全相同。

static bool (*old_HasDataByCharacterId)(void* thisPtr, long long characterId) = nullptr;
bool HasDataByCharacterId_Hook(void* thisPtr, long long characterId) {
    HOOK_ENTER(6, "HasDataByCharacterId_Hook");
    if (thisPtr && !g_memoryLobbyData && IsValidManagedPtr(thisPtr)) {
        g_memoryLobbyData = thisPtr;
        g_needCharListUpdate = true;
    }
    if (Config.memoryLobby.unlockAllMemoryLobby) return true;
    return old_HasDataByCharacterId ? old_HasDataByCharacterId(thisPtr, characterId) : false;
}

static int (*old_LobbySpineCount)(long long characterId) = nullptr;
int LobbySpineCount_Hook(long long characterId) {
    HOOK_ENTER(3, "LobbySpineCount_Hook");
    if (!old_LobbySpineCount) return 0;
    int n = old_LobbySpineCount(characterId);
    if (Config.memoryLobby.unlockAllMemoryLobby && n <= 0) {
        LOGD("LobbySpineCount: char=%lld forced 0->1", characterId);
        return 1;
    }
    return n;
}

static int (*old_MemorialLobbySpineCount)(long long characterId) = nullptr;
int MemorialLobbySpineCount_Hook(long long characterId) {
    HOOK_ENTER(4, "MemorialLobbySpineCount_Hook");
    if (!old_MemorialLobbySpineCount) return 0;
    int orig = old_MemorialLobbySpineCount(characterId);
    if (!Config.memoryLobby.unlockAllMemoryLobby) return orig;
    if (orig > 0) return orig;

    int listed = 0;
    if (g_memoryLobbyData && IsValidManagedPtr(g_memoryLobbyData)) {
        listed = GetListCount(LookupSortTable(g_memoryLobbyData, characterId));
    }
    int finalCount = listed > 0 ? listed : 1;
    LOGD("MemorialLobbySpineCount: char=%lld 原=%d 表内=%d -> 返回 %d",
         characterId, orig, listed, finalCount);
    return finalCount;
}

static bool (*old_CanRotateLobbySpine)(long long characterId) = nullptr;
bool CanRotateLobbySpine_Hook(long long characterId) {
    HOOK_ENTER(5, "CanRotateLobbySpine_Hook");
    if (Config.memoryLobby.unlockAllMemoryLobby) return true;
    return old_CanRotateLobbySpine ? old_CanRotateLobbySpine(characterId) : false;
}

static bool (*old_IsMemorial)(void* thisPtr, int idx) = nullptr;
bool IsMemorial_Hook(void* thisPtr, int idx) {
    HOOK_ENTER(9, "IsMemorial_Hook");
    if (Config.memoryLobby.unlockAllMemoryLobby) return true;
    return old_IsMemorial ? old_IsMemorial(thisPtr, idx) : false;
}

// 绕过拥有校验，直读 sortTable
static bool (*old_TryGetMemoryLobbyExcelByIndex)(long long characterId, int index, void* outExcel) = nullptr;
bool TryGetMemoryLobbyExcelByIndex_Hook(long long characterId, int index, void* outExcel) {
    HOOK_ENTER(2, "TryGetMemoryLobbyExcelByIndex_Hook");
    // 先走原函数；原始逻辑成功就直接返回，绝不动它
    if (old_TryGetMemoryLobbyExcelByIndex &&
        old_TryGetMemoryLobbyExcelByIndex(characterId, index, outExcel)) {
        LOGD("TryGetExcel: char=%lld idx=%d 原函数成功", characterId, index);
        return true;
    }
    if (!Config.memoryLobby.unlockAllMemoryLobby) {
        LOGD("TryGetExcel: char=%lld idx=%d 原函数失败(功能未开)", characterId, index);
        return false;
    }
    if (!g_memoryLobbyData || !IsValidManagedPtr(g_memoryLobbyData) || !outExcel) {
        // 兜底：实例还没抓到，但从 sortTable 拿不到数据。
        // 记录一次，方便判断是"时机问题"还是"真没有数据"
        LOGD("TryGetExcel: char=%lld idx=%d data 未就绪 (data=%p out=%p)",
             characterId, index, g_memoryLobbyData, outExcel);
        return false;
    }

    void* list = LookupSortTable(g_memoryLobbyData, characterId);
    if (!list) {
        LOGD("TryGetExcel: char=%lld 在 sortTable 里没有条目", characterId);
        return false;
    }
    int cnt = GetListCount(list);
    if (CopyExcelFromList(list, index, outExcel)) {
        LOGD("TryGetExcel: char=%lld idx=%d 绕过成功 (表内共 %d 个)", characterId, index, cnt);
        return true;
    }
    LOGD("TryGetExcel: char=%lld idx=%d 越界 (表内共 %d 个)", characterId, index, cnt);
    return false;
}

// 返回 false 强制重载 Spine，使替换生效
static bool (*old_SameCharacterAndCostume)(void* thisObj, void* other) = nullptr;
bool SameCharacterAndCostume_Hook(void* thisObj, void* other) {
    HOOK_ENTER(0, "SameCharacterAndCostume_Hook");
    if (Config.memoryLobby.unlockAllMemoryLobby || Config.memoryLobby.replaceCharacter) {
        return false;
    }
    return old_SameCharacterAndCostume ? old_SameCharacterAndCostume(thisObj, other) : false;
}

static void* (*old_CreateLobbySpineLoadInfo)(long long characterId, int index, bool memory) = nullptr;
void* CreateLobbySpineLoadInfo_Hook(long long characterId, int index, bool memory) {
    HOOK_ENTER(1, "CreateLobbySpineLoadInfo_Hook");
    if (!old_CreateLobbySpineLoadInfo) {
        LOGE("CreateLobbySpineLoadInfo: old 指针为空！");
        return nullptr;
    }

    const long long origChar = characterId;
    const int origIndex = index;

    // 只有"指定角色替换"开启时才换角色，且绝不能动 index。
    // 之前写死 index=0 导致：记忆大厅有 2 个时，点第 2 个仍然加载第 1 个，
    // 表现就是"计数从 1/1 变 1/2，但点击没反应"。
    // 「全局替换」优先：不管游戏请求谁，一律换成目标角色。
    // 「替换大厅角色」是它的子集（只换当前选中的），两个开关任一开启都生效。
    const bool wantReplace = (Config.memoryLobby.globalReplace || Config.memoryLobby.replaceCharacter)
                             && Config.memoryLobby.characterId > 0;
    // 诊断：首次触发时打印开关状态，方便确认「到底哪个开关在生效」
    {
        static int s_dbg = 0;
        if (s_dbg < 3 && (characterId != origChar || Config.memoryLobby.globalReplace
                          || Config.memoryLobby.replaceCharacter)) {
            s_dbg++;
            LOGI("替换判定: global=%d replace=%d targetId=%lld want=%d (请求 char=%lld)",
                 Config.memoryLobby.globalReplace ? 1 : 0,
                 Config.memoryLobby.replaceCharacter ? 1 : 0,
                 Config.memoryLobby.characterId, wantReplace ? 1 : 0, origChar);
        }
    }
    if (wantReplace) {
        long long target = Config.memoryLobby.characterId;
        if (target != characterId) {
            characterId = target;
            index = 0;   // 换了角色，原 index 未必存在
        }
    }
    if (Config.memoryLobby.unlockAllMemoryLobby) {
        memory = true;
    }

    if (characterId != origChar || index != origIndex || memory) {
        LOGD("CreateLobbySpineLoadInfo: char=%lld idx=%d mem=%d (原 char=%lld idx=%d)",
             characterId, index, (int)memory, origChar, origIndex);
    }

    void* r = old_CreateLobbySpineLoadInfo(characterId, index, memory);
    if (!r) {
        LOGD("CreateLobbySpineLoadInfo: 返回 NULL (char=%lld idx=%d mem=%d)",
             characterId, index, (int)memory);
    } else {
        // dump: LobbySpineLoadInfo.Memory @ 0x24
        //
        long long resCharId  = *(long long*)((uintptr_t)r + 0x10);
        long long resCostume = *(long long*)((uintptr_t)r + 0x18);
        int resSpineIdx      = *(int*)((uintptr_t)r + 0x20);
        bool resMemory       = *(bool*)((uintptr_t)r + 0x24);
        LOGD("CreateLobbySpineLoadInfo 结果: char=%lld costume=%lld spineIdx=%d memory=%d",
             resCharId, resCostume, resSpineIdx, (int)resMemory);
        if (memory && !resMemory) {
            LOGD("!! 请求了记忆大厅但被回退成普通大厅（多半是该角色 spine 资源没下载）");
        }
    }
    return r;
}

// ==================== 核心：真正的解锁点 ====================
// dump 依据：
//   MX.Data.MemoryLobbyData.GetListByCharacterId(long) -> List<MemoryLobbyExcel>
//   MXAccount.GetMemoryLobbyDBListByCharacterId(long)   -> List<MemoryLobbyDB>  ← 拥有判定
// MemorialLobbySpineCount 内部走 MXAccount 的"已拥有"列表，所以只改 Count 没用：
// 计数能变（1/2），但数据拿不到，点了就是没反应。
//
// 这里 hook GetListByCharacterId：
//   1) 顺带捕获 MemoryLobbyData 实例（thisPtr），解决"实例抓不到"的时机问题
//   2) 原函数返回空（未拥有）时，直接返回 sortTable 里现成的 List<MemoryLobbyExcel>
//      对象 —— 不新建任何 il2cpp 对象，零分配风险
static void* (*old_GetListByCharacterId)(void* thisPtr, long long characterId) = nullptr;
void* GetListByCharacterId_Hook(void* thisPtr, long long characterId) {
    HOOK_ENTER(10, "GetListByCharacterId_Hook");
    // 
    if (thisPtr && IsValidManagedPtr(thisPtr)) {
        if (g_memoryLobbyData != thisPtr) {
            g_memoryLobbyData = thisPtr;
            LOGD("MemoryLobbyData captured (GetListByCharacterId) %p", thisPtr);
        }
    }

    void* r = old_GetListByCharacterId ? old_GetListByCharacterId(thisPtr, characterId) : nullptr;
    int origCount = r ? GetListCount(r) : 0;

    if (origCount > 0) {
        LOGD("GetListByCharacterId: char=%lld 原本就有 %d 个", characterId, origCount);
        return r;
    }
    if (!Config.memoryLobby.unlockAllMemoryLobby) return r;
    if (!thisPtr || !IsValidManagedPtr(thisPtr)) return r;

    // 从 sortTable 直接取现成的 List 对象返回
    void* list = LookupSortTable(thisPtr, characterId);
    int cnt = GetListCount(list);
    if (list && cnt > 0) {
        LOGD("GetListByCharacterId: char=%lld 未拥有 -> 返回表内 %d 个", characterId, cnt);
        return list;
    }
    LOGD("GetListByCharacterId: char=%lld 表里也没有 (原=%d)", characterId, origCount);
    return r;
}

// ==================== 战斗功能 ====================
// dump 依据（国服 3.0.2）：
//   MX.Logic.Battles.DamageResult   Damage @ 0x18 (Int64), Stability @ 0x20
//   MX.Logic.BattleEntities.BattleEntity.get_TacticEntityType() 实体地址 0xE3B5098
//   MX.Logic.BattleEntities.BattleEntityStat  valueTable @ 0x28
//   FlatData.StatType.MoveSpeed = 13
//


struct DamageReturn {   // 对应 DamageApplyResult{Int64 DamageTaken; Int64 DamageAbsorbed;}
    uint64_t r1;
    uint64_t r2;
};

enum TacticEntityType {
    TT_None = 0,
    TT_Student = 1,
    TT_Minion = 2,
    TT_Elite = 4,
    TT_Champion = 8,
    TT_Boss = 16,
    TT_Obstacle = 32,
    TT_Servant = 64,
    TT_Vehicle = 128,
    TT_Summoned = 256,
};

static TacticEntityType (*get_TacticEntityType)(void* instance) = nullptr;

static bool IsPlayerSide(TacticEntityType t) { return t == TT_Student; }

static bool IsEnemySide(TacticEntityType t) {
    return t == TT_Minion || t == TT_Elite || t == TT_Champion ||
           t == TT_Boss || t == TT_Vehicle || t == TT_Summoned;
}

// 伤害修改（保留，但从实测看这个函数在 3.0.2 里可能不是主路径）
// 加调用计数日志。
static DamageReturn (*old_ApplyDamage)(void* instance, void* attacker, void* damageResult, void* skillSpec) = nullptr;
static long long g_applyDamageCalls = 0;

DamageReturn ApplyDamage_Hook(void* instance, void* attacker, void* damageResult, void* skillSpec) {
    HOOK_ENTER(11, "ApplyDamage_Hook");
    if (!old_ApplyDamage) {
        DamageReturn empty{0, 0};
        return empty;
    }

    const bool wantDmg = Config.battle.enableDamageMult && Config.battle.damageMultiplier > 1;
    const bool wantGod = Config.battle.enableGodMode;

    // 全关 → 立刻透传，不记日志、不做反射调用。
    // 结算时战斗实体在销毁，这里任何一点停留都可能踩到悬空指针。
    if (!wantDmg && !wantGod) {
        return old_ApplyDamage(instance, attacker, damageResult, skillSpec);
    }

    // 前 20 次调用打日志，确认它是否被实战使用
    if (g_applyDamageCalls < 20) {
        g_applyDamageCalls++;
        if (get_TacticEntityType && instance) {
            LOGD("ApplyDamage 被调用 #%lld: targetType=%d dmgResult=%p",
                 g_applyDamageCalls, (int)get_TacticEntityType(instance), damageResult);
        } else {
            LOGD("ApplyDamage 被调用 #%lld: instance=%p dmgResult=%p",
                 g_applyDamageCalls, instance, damageResult);
        }
    }

    if ((wantDmg || wantGod) && instance && damageResult && get_TacticEntityType
            && IsValidManagedPtr(instance) && IsValidManagedPtr(damageResult)) {
        TacticEntityType type = get_TacticEntityType(instance);
        long long* dmg = (long long*)((uintptr_t)damageResult + 0x18);
        if (IsPlayerSide(type) && wantGod) {
            *dmg = 0;
        } else if (IsEnemySide(type) && wantDmg) {
            *dmg *= Config.battle.damageMultiplier;
        }
    }
    return old_ApplyDamage(instance, attacker, damageResult, skillSpec);
}

//

static std::map<std::pair<void*, int>, long long> g_origStat;
static const size_t MAX_STAT_CACHE = 4096;

static void RestoreAndSet(char* e, void* stat, int key, long long newValue) {
    auto k = std::make_pair(stat, key);
    if (g_origStat.size() > MAX_STAT_CACHE) g_origStat.clear();
    if (!g_origStat.count(k)) g_origStat[k] = *(long long*)(e + 16);
    long long orig = g_origStat[k];
    *(long long*)(e + 16) = (newValue > 0) ? newValue : orig;
}

// 主要属性修改入口
static void ApplyStatMods(void* stat, bool isPlayer) {
    if (!isPlayer) return;                      // 只改我方，敌人保持原样
    if (!IsValidManagedPtr(stat)) return;

    void* valueTable = *(void**)((uintptr_t)stat + 0x28);
    if (!IsValidManagedPtr(valueTable)) return;
    void* entries = *(void**)((uintptr_t)valueTable + 0x18);
    int count = *(int*)((uintptr_t)valueTable + 0x20);
    if (!IsValidManagedPtr(entries) || count <= 0 || count > 512) return;

    const bool dmg  = Config.battle.enableDamageMult && Config.battle.damageMultiplier > 1;
    const bool god  = Config.battle.enableGodMode;
    const bool move = Config.battle.enableMoveSpeed && Config.battle.moveSpeedMultiplier > 1;
    const bool rng  = Config.battle.enableAttackRange && Config.battle.attackRangeMultiplier > 1;
    const bool fire = Config.battle.enableFireRate && Config.battle.fireRateMultiplier > 1;

    char* base = (char*)((uintptr_t)entries + 0x20);
    for (int i = 0; i < count; i++) {
        char* e = base + (long long)i * 24;
        if (*(int32_t*)e < 0) continue;          // 空槽
        int32_t key = *(int32_t*)(e + 8);        // key 是 4 字节 int
        long long* val = (long long*)(e + 16);

        switch (key) {
            case 13:  // MoveSpeed 移速
                if (move) {
                    auto k = std::make_pair((void*)stat, 13);
                    if (!g_origStat.count(k)) g_origStat[k] = *val;
                    if (*val > 0) *val = g_origStat[k] * Config.battle.moveSpeedMultiplier;
                }
                break;
            case 21:  // WeaponRange 射程
            case 14:  // SightRange 视野
                if (rng) {
                    auto k = std::make_pair((void*)stat, key);
                    if (!g_origStat.count(k)) g_origStat[k] = *val;
                    if (*val > 0) *val = g_origStat[k] * Config.battle.attackRangeMultiplier;
                }
                break;
            case 38:  // DamageRatio 伤害倍率
            case 2:   // AttackPower 攻击力
                if (dmg) {
                    auto k = std::make_pair((void*)stat, key);
                    if (!g_origStat.count(k)) g_origStat[k] = *val;
                    if (*val > 0) *val = g_origStat[k] * Config.battle.damageMultiplier;
                }
                break;
            case 39:  // DamagedRatio 受击倍率 → 0 = 锁血
                if (god) {
                    auto k = std::make_pair((void*)stat, 39);
                    if (!g_origStat.count(k)) g_origStat[k] = *val;
                    *val = 0;
                }
                break;
            case 34:  // NormalAttackSpeed 枪械射速
            case 20:  // IgnoreDelayCount 攻击延迟（越小越快，所以是除）
                if (fire) {
                    auto k = std::make_pair((void*)stat, key);
                    if (!g_origStat.count(k)) g_origStat[k] = *val;
                    if (key == 34) {
                        if (*val > 0) *val = g_origStat[k] * Config.battle.fireRateMultiplier;
                    } else {
                        // IgnoreDelayCount 越大越不延迟，直接拉满更稳
                        *val = 9999;
                    }
                }
                break;
            default:
                break;
        }
    }
}

static void* (*old_get_CurrentStat)(void* instance) = nullptr;

// 是否有任何战斗功能被打开。全关时必须完全透传，
// 连 get_TacticEntityType 都不许调 —— 结算时战斗实体正在销毁，
// 在悬空实例上做 il2cpp 反射调用会崩在 __strcmp(null)（fault 0x58）。
static inline bool AnyBattleFeatureOn() {
    return Config.battle.enableDamageMult || Config.battle.enableGodMode ||
           Config.battle.enableMoveSpeed    || Config.battle.enableAttackRange ||
           Config.battle.enableFireRate;
}

void* get_CurrentStat_Hook(void* instance) {
    HOOK_ENTER(12, "get_CurrentStat_Hook");
    void* stat = old_get_CurrentStat ? old_get_CurrentStat(instance) : nullptr;
    if (!stat || !instance) return stat;

    // 全关 → 立刻返回，不碰任何对象，与原函数行为完全一致
    if (!AnyBattleFeatureOn()) return stat;

    // 只在开关打开时才做反射调用，且必须先验对象头
    if (!IsValidManagedPtr(instance) || !IsValidManagedPtr(stat)) return stat;

    TacticEntityType type = TT_None;
    bool isPlayer = false;
    if (get_TacticEntityType) {
        type = get_TacticEntityType(instance);
        isPlayer = (type == TT_Student);
    }

    // 锁血：我方血量每帧写回满值
    if (isPlayer && Config.battle.enableGodMode) {
        RestorePlayerHp(instance, stat);
    }

    if (isPlayer) ApplyStatMods(stat, true);
    return stat;
}

// ApplyDamage / get_CurrentStat 在 BattleEntity 上是 abstract（无函数体），
// 必须按原工程的做法用属性指纹找到具体实现类（Character）。
Il2CppClass* FindClassByFingerprint(const char* assemblyName, const char* namespaze,
                                    const std::vector<const char*>& properties,
                                    const char* methodName = nullptr, int argsCount = 0) {
    if (il2cpp_domain_get == nullptr) return nullptr;
    Il2CppDomain* domain = il2cpp_domain_get();
    const Il2CppAssembly* assembly = il2cpp_domain_assembly_open(domain, assemblyName);
    if (!assembly) return nullptr;
    const Il2CppImage* image = il2cpp_assembly_get_image(assembly);
    if (!image) return nullptr;

    size_t classCount = il2cpp_image_get_class_count(image);
    for (size_t i = 0; i < classCount; ++i) {
        const Il2CppClass* klass = il2cpp_image_get_class(image, i);
        if (!klass) continue;

        const char* currentNs = il2cpp_class_get_namespace((Il2CppClass*)klass);
        if (namespaze) {
            if (!currentNs || strcmp(namespaze, currentNs) != 0) continue;
        }

        bool allPropsFound = true;
        for (const char* propName : properties) {
            const PropertyInfo* prop = il2cpp_class_get_property_from_name((Il2CppClass*)klass, propName);
            if (!prop) {
                FieldInfo* field = il2cpp_class_get_field_from_name((Il2CppClass*)klass, propName);
                if (!field) { allPropsFound = false; break; }
            }
        }
        if (!allPropsFound) continue;

        if (methodName) {
            const MethodInfo* method = il2cpp_class_get_method_from_name((Il2CppClass*)klass, methodName, argsCount);
            if (!method) continue;
        }
        return (Il2CppClass*)klass;
    }
    return nullptr;
}

// ==================== 锁血 ====================
// 依据 dump（国服 3.0.2）：
//   private System.Int64 <HitPoint>k__BackingField;      // 0x78
//   private System.Int64 <MaxHPCapGauge>k__BackingField; // 0x88
//
// 注意：只写我方，敌人不碰。
static bool IsValidManagedPtr(void* ptr);

static void RestorePlayerHp(void* instance, void* stat) {
    if (!instance || !stat) return;
    if (!IsValidManagedPtr(stat) || !IsValidManagedPtr(instance)) return;

    // 从 valueTable 取 MaxHP
    long long maxHp = 0;
    void* valueTable = *(void**)((uintptr_t)stat + 0x28);
    if (IsValidManagedPtr(valueTable)) {
        void* entries = *(void**)((uintptr_t)valueTable + 0x18);
        int count = *(int*)((uintptr_t)valueTable + 0x20);
        if (IsValidManagedPtr(entries) && count > 0 && count < 512) {
            char* base = (char*)((uintptr_t)entries + 0x20);
            for (int i = 0; i < count; i++) {
                char* e = base + (long long)i * 24;
                if (*(int32_t*)e < 0) continue;
                if (*(int32_t*)(e + 8) == 1) {            // StatType.MaxHP
                    maxHp = *(long long*)(e + 16);
                    break;
                }
            }
        }
    }

    long long* hp = (long long*)((uintptr_t)instance + 0x78);
    long long cur = *hp;

    // 优先用 MaxHP；取不到就退回到一个安全的大值
    long long target = (maxHp > 0 && maxHp < 0x7FFFFFFF) ? maxHp : 999999;

    // 只在被打掉时才写回，避免每帧无谓写内存
    if (cur > 0 && cur < target) {
        *hp = target;
    }
}
// ==================== 主线程派发 ====================
// Unity 的 UnityMain 就是 Android 主线程，所以走 Java Handler 投递最可靠。
// 之前用 TimeScaleService.get_TimeScale 当 ticker 失败：hook 装上了但游戏不调它，
// 任务永远停在"已投递"状态（日志已确认）。
static jmethodID g_mPostToMain = nullptr;

static void PostToMain(int what) {
    if (!g_vm || !g_bridge || !g_mPostToMain) {
        LOGD("PostToMain: 桥未就绪 (vm=%p bridge=%p method=%p)",
             (void*)g_vm, g_bridge, (void*)g_mPostToMain);
        return;
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    env->CallVoidMethod(g_bridge, g_mPostToMain, (jint)what);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) g_vm->DetachCurrentThread();
}

// ==================== 初始化 ====================
// ==================== 干净的 hook 安装 ====================
// 不用 MemoryHide / SeccompHook：那套会内联 hook libc 的 openat/prctl/dladdr/sigaction，
// 还会用 mremap 把已加载的可执行页替换成诱饵页。多线程运行时替换执行页会直接 SIGSEGV
// （实测崩在 GLThread / UnityMain，pc 落在匿名映射）。这里只保留 DobbyHook 本身。
static int InstallHook(uintptr_t target, void* replacement, void** origin) {
    if (!target) return -1;
    return DobbyHook((void*)target, replacement, origin);
}

static void* lobby_look_thread(void*);   // 前置声明

void init_my_hook()
{
    int attempts = 0;
    while (true) {
        if (il2cpp_domain_get != nullptr) break;
        void* probe = getaddr("BlueArchive.dll", "", "UILobbyService",
                              "LobbySpineCount", 1);
        if (probe) break;
        usleep(500000);
        if (++attempts > 120) { LOGE("timeout waiting BlueArchive.dll"); return; }
    }

    uintptr_t a_SameChar = (uintptr_t)getaddr("BlueArchive.dll", "",
        "LobbySpineLoadInfo", "SameCharacterAndCostume", 1);
    uintptr_t a_Create = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyService", "CreateLobbySpineLoadInfo", 3);
    uintptr_t a_TryGet = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyService", "TryGetMemoryLobbyExcelByIndex", 3);
    uintptr_t a_LobbySpine = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyService", "LobbySpineCount", 1);
    uintptr_t a_MemSpine = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyService", "MemorialLobbySpineCount", 1);
    uintptr_t a_Rotate = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyService", "CanRotateLobbySpine", 1);
    uintptr_t a_HasData = (uintptr_t)getaddr("BlueArchive.dll", "MX.Data",
        "MemoryLobbyData", "HasDataByCharacterId", 1);
    uintptr_t a_MemInit = (uintptr_t)getaddr("BlueArchive.dll", "MX.Data",
        "MemoryLobbyData", "InitializeCommon", 0);
    uintptr_t a_CharInit = (uintptr_t)getaddr("BlueArchive.dll", "MX.Data",
        "CharacterData", "InitializeCommon", 0);
    uintptr_t a_IsMemorial = (uintptr_t)getaddr("BlueArchive.dll", "MX.SaveData",
        "LobbyCharacterSelectData", "IsMemorial", 1);
    // 真正解锁点：MemoryLobbyData.GetListByCharacterId(long)
    uintptr_t a_GetListByChar = (uintptr_t)getaddr("BlueArchive.dll", "MX.Data",
        "MemoryLobbyData", "GetListByCharacterId", 1);

    // ---------- 战斗角色骨架：SkeletonAnimation.LateUpdate（每帧必走）----------
  
    uintptr_t a_SpineAnimLate = (uintptr_t)getaddr("spine-unity.dll", "Spine.Unity",
        "SkeletonAnimation", "LateUpdate", 0);
    if (!a_SpineAnimLate) {
        // 兜底：基类的 LateUpdate（普通 SkeletonRenderer 也会走）
        a_SpineAnimLate = (uintptr_t)getaddr("spine-unity.dll", "Spine.Unity",
            "SkeletonRenderer", "LateUpdate", 0);
    }

    // ---------- 战斗角色骨架：SpineBase.OnEnable / Awake ----------
    uintptr_t a_SpineOnEnable = (uintptr_t)getaddr("BlueArchive.dll", "",
        "SpineBase", "OnEnable", 0);
    uintptr_t a_SpineAwake = (uintptr_t)getaddr("BlueArchive.dll", "",
        "SpineBase", "Awake", 0);

    // ---------- ：AccountDB.get_Level 已永久移除 ----------
    // ），
    // 这里连符号都不再解析，从根上避免被误装回去。
    // ---------- ----------
    uintptr_t a_SetLevelExp = (uintptr_t)getaddr("BlueArchive.dll", "",
        "AccountLevelExpIndicator", "SetLevelExp", 3);
    // ---------- 3D 战斗角色：EntityVisual / CharacterVisual ----------
    uintptr_t a_EntityAwake = (uintptr_t)getaddr("BlueArchive.dll", "",
        "EntityVisual", "Awake", 0);
    uintptr_t a_EntityStart = (uintptr_t)getaddr("BlueArchive.dll", "",
        "EntityVisual", "Start", 0);
    uintptr_t a_CharVisLate = (uintptr_t)getaddr("BlueArchive.dll", "",
        "CharacterVisual", "LateUpdate", 0);
    g_miGetMyTransform = GetMethodInfo("BlueArchive.dll", "", "EntityVisual", "get_MyTransform", 0);

    // ---------- 账号信息页等立绘：UIService.LoadPortraitSpineCharacterAsync ----------
    uintptr_t a_LoadPortrait = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UIService", "LoadPortraitSpineCharacterAsync", 6);

    // ---------- 账号信息页立绘/等级 ----------
    uintptr_t a_UIAccFav = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UIAccountInfo", "RefreshFavorite", 0);
    uintptr_t a_UIAccAll = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UIAccountInfo", "RefreshAll", 0);
    uintptr_t a_UIAccOpen = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UIAccountInfo", "OnOpened", 1);
    uintptr_t a_UIAccLv = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UIAccountInfo", "RefreshLevelExp", 0);

    // ---------- 大厅等级标签刷新 ----------
    uintptr_t a_RefrehsLvExp = (uintptr_t)getaddr("BlueArchive.dll", "",
        "UILobbyAccountInfo", "RefrehsLevelExp", 0);
    // UILabel.set_text 的 MethodInfo（供上面改写标签用）
    // UILabel 在 BlueArchive.dll（不是 Assembly-CSharp.dll）
    g_miSetLabelText = GetMethodInfo("BlueArchive.dll", "", "UILabel", "set_text", 1);
    g_miSetSliderValue = GetMethodInfo("BlueArchive.dll", "", "UISlider", "set_sliderValue", 1);
    LOGI("UILabel.set_text = %p  UISlider.set_sliderValue = %p",
         (void*)g_miSetLabelText, (void*)g_miSetSliderValue);

    // ---------- 战斗：ApplyDamage / get_CurrentStat / get_TacticEntityType ----------
    uintptr_t a_ApplyDamage = 0;
    uintptr_t a_CurrentStat = 0;
    get_TacticEntityType = (TacticEntityType(*)(void*))getaddr("BlueArchive.dll",
        "MX.Logic.BattleEntities", "BattleEntity", "get_TacticEntityType", 0);

    // 先试 BattleEntity 本身（部分版本不是 abstract）
    {
        std::vector<const char*> beProps = {"HitPoint", "MaxHPCapGauge"};
        Il2CppClass* be = FindClassByFingerprint("BlueArchive.dll", "MX.Logic.BattleEntities",
                                                 beProps, "ApplyDamage", 3);
        if (!be) be = FindClassByFingerprint("BlueArchive.dll", nullptr, beProps, "ApplyDamage", 3);
        if (be) {
            const MethodInfo* m = il2cpp_class_get_method_from_name(be, "ApplyDamage", 3);
            if (m && m->methodPointer) a_ApplyDamage = (uintptr_t)m->methodPointer;
            const MethodInfo* s = il2cpp_class_get_method_from_name(be, "get_CurrentStat", 0);
            if (s && s->methodPointer) a_CurrentStat = (uintptr_t)s->methodPointer;
            LOGD("战斗指纹类: %s.%s ApplyDamage=%p CurrentStat=%p",
                 il2cpp_class_get_namespace(be) ? il2cpp_class_get_namespace(be) : "",
                 il2cpp_class_get_name(be), (void*)a_ApplyDamage, (void*)a_CurrentStat);
        }
    }
    // 还是 0 就找具体角色类（Character：WeaponSetting / CostumeSetting / GearSetting）
    if (!a_ApplyDamage || !a_CurrentStat) {
        std::vector<const char*> charProps = {"WeaponSetting", "CostumeSetting", "GearSetting"};
        Il2CppClass* cc = FindClassByFingerprint("BlueArchive.dll", "MX.Logic.BattleEntities",
                                                charProps, "ApplyDamage", 3);
        if (cc) {
            const MethodInfo* m = il2cpp_class_get_method_from_name(cc, "ApplyDamage", 3);
            if (m && m->methodPointer && !a_ApplyDamage) a_ApplyDamage = (uintptr_t)m->methodPointer;
            const MethodInfo* s = il2cpp_class_get_method_from_name(cc, "get_CurrentStat", 0);
            if (s && s->methodPointer && !a_CurrentStat) a_CurrentStat = (uintptr_t)s->methodPointer;
            LOGD("角色类: %s ApplyDamage=%p CurrentStat=%p",
                 il2cpp_class_get_name(cc), (void*)a_ApplyDamage, (void*)a_CurrentStat);
        }
    }
    LOGD("战斗符号: TacticEntityType=%p ApplyDamage=%p CurrentStat=%p",
         (void*)get_TacticEntityType, (void*)a_ApplyDamage, (void*)a_CurrentStat);

    // 主线程 ticker（静态 getter，每帧被查询）

    CharacterData_GetPersonalNameString = (GetNameString_t)getaddr("BlueArchive.dll",
        "MX.Data", "CharacterData", "GetCharacterPersonalNameString", 1);
    CharacterData_GetDevNameString = (GetNameString_t)getaddr("BlueArchive.dll",
        "MX.Data", "CharacterData", "GetCharacterDevNameString", 1);
    CharacterData_GetFullNameString = (GetNameString_t)getaddr("BlueArchive.dll",
        "MX.Data", "CharacterData", "GetCharacterFullNameString", 1);

    LOGD("symbols: SameChar=%p Create=%p TryGet=%p LobbySpine=%p MemSpine=%p Rotate=%p HasData=%p MemInit=%p CharInit=%p IsMemorial=%p",
         (void*)a_SameChar, (void*)a_Create, (void*)a_TryGet, (void*)a_LobbySpine,
         (void*)a_MemSpine, (void*)a_Rotate, (void*)a_HasData, (void*)a_MemInit,
         (void*)a_CharInit, (void*)a_IsMemorial);

    int okHooks = 0;
    const int totalHooks = 26;
    int rc = 0;

// 注意：idx 是显式传入的常量，与 HOOK_ENTER 里的编号、遮罩位一一对应。
// 这样以后增删 hook 都不会让遮罩位和追踪标签错位（曾经因为自增导致对不上）。
#define TRY_HOOK(_idx, addr, fn, old)                                  \
    do {                                                               \
        const int idx = (_idx);                                        \
        if (g_hookMask & (1u << idx)) {                                \
            LOGI("hook idx=%d %-32s 按遮罩跳过", idx, #fn);             \
        } else if (addr) {                                             \
            rc = InstallHook((addr), (void*)(fn), (void**)(old));       \
            LOGD("hook idx=%d %-32s addr=%p rc=%d old=%p", idx, #fn,    \
                 (void*)(addr), rc, (void*)*(old));                     \
            if (rc == 0 && *(old) != nullptr) okHooks++;                \
        } else {                                                       \
            LOGE("hook idx=%d %-32s 符号未找到", idx, #fn);             \
        }                                                              \
    } while (0)

    // ===== 安全模式 =====
    // 存在这个文件时：只加载 so、只做符号预热，一个 hook 都不装。
    // 用途：判定 "闪退是游戏自身问题" 还是 "我们的 hook 造成"。
    // 路径必须在游戏自己能读到的位置（Android 11+ 读不到 /sdcard/Android/data 根目录）
    const char* g_pkgFiles = OBFUSCATE("/sdcard/Android/data/com.RoamingStar.BlueArchive/files");
    bool g_safeMode = false;
    {
        const char* cands[] = {
            OBFUSCATE("/sdcard/Android/data/com.RoamingStar.BlueArchive/files/azusa_safe.flag"),
            OBFUSCATE("/storage/emulated/0/Android/data/com.RoamingStar.BlueArchive/files/azusa_safe.flag"),
            OBFUSCATE("/sdcard/Android/data/azusa_safe.flag"),
        };
        for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
            if (access(cands[i], F_OK) == 0) { g_safeMode = true; break; }
        }
    }
    if (g_safeMode) {
        LOGI("!!! 安全模式：跳过全部 hook，仅加载 so !!!");
    }

    // ===== hook 组遮罩 =====
    // 文件内容是一个十进制整数，第 N 位为 1 表示跳过第 N 个 hook（从 0 开始，
    // 顺序与下面 TRY_HOOK 的调用顺序一致，每个 hook 的实际 idx 会打印在日志里）。
    // 例：echo 3 > .../azusa_hookmask.txt  → 跳过 idx 0 和 1 两个 hook
    unsigned int g_hookMask = 0;
    {
        const char* mf = OBFUSCATE("/sdcard/Android/data/com.RoamingStar.BlueArchive/files/azusa_hookmask.txt");
        int fd = open(mf, O_RDONLY);
        if (fd >= 0) {
            char mbuf[32] = {0};
            ssize_t rn = read(fd, mbuf, sizeof(mbuf) - 1);
            close(fd);
            if (rn > 0) g_hookMask = (unsigned int)strtoul(mbuf, nullptr, 0);
            LOGI("hook 遮罩: 0x%08x（对应位为 1 的 hook 会被跳过）", g_hookMask);
        }
    }
    (void)g_pkgFiles;

    if (!g_safeMode) {
    TRY_HOOK(0,  a_SameChar,  SameCharacterAndCostume_Hook,        &old_SameCharacterAndCostume);
    TRY_HOOK(1,  a_Create,    CreateLobbySpineLoadInfo_Hook,       &old_CreateLobbySpineLoadInfo);
    TRY_HOOK(2,  a_TryGet,    TryGetMemoryLobbyExcelByIndex_Hook,  &old_TryGetMemoryLobbyExcelByIndex);
    TRY_HOOK(3,  a_LobbySpine, LobbySpineCount_Hook,               &old_LobbySpineCount);
    TRY_HOOK(4,  a_MemSpine,  MemorialLobbySpineCount_Hook,        &old_MemorialLobbySpineCount);
    TRY_HOOK(5,  a_Rotate,    CanRotateLobbySpine_Hook,            &old_CanRotateLobbySpine);
    TRY_HOOK(6,  a_HasData,   HasDataByCharacterId_Hook,           &old_HasDataByCharacterId);
    TRY_HOOK(7,  a_MemInit,   MemoryLobbyData_InitializeCommon_Hook, &old_MemoryLobbyData_InitializeCommon);
    TRY_HOOK(8,  a_CharInit,  CharacterData_InitializeCommon_Hook, &old_CharacterData_InitializeCommon);
    TRY_HOOK(9,  a_IsMemorial, IsMemorial_Hook,                    &old_IsMemorial);
    TRY_HOOK(10, a_GetListByChar, GetListByCharacterId_Hook,       &old_GetListByCharacterId);
    TRY_HOOK(11, a_ApplyDamage, ApplyDamage_Hook,                  &old_ApplyDamage);
    TRY_HOOK(12, a_CurrentStat, get_CurrentStat_Hook,              &old_get_CurrentStat);
    TRY_HOOK(13, a_SpineAnimLate, SpineAnim_LateUpdate_Hook,       &old_SpineAnimLateUpdate);
    TRY_HOOK(14, a_SpineOnEnable, SpineBase_OnEnable_Hook,         &old_SpineBaseOnEnable);
    TRY_HOOK(15, a_SpineAwake,    SpineBase_Awake_Hook,            &old_SpineBaseAwake);
    // H16 AccountDB.get_Level 已永久移除（结算闪退元凶，见上方二分记录）
    TRY_HOOK(17, a_SetLevelExp, SetLevelExp_Hook,                  &old_SetLevelExp);
    TRY_HOOK(18, a_RefrehsLvExp, RefrehsLevelExp_Hook,             &old_RefrehsLevelExp);
    TRY_HOOK(19, a_UIAccLv,      UIAccountInfo_RefreshLevelExp_Hook, &old_UIAccountInfoRefreshLv);
    TRY_HOOK(20, a_UIAccFav,     UIAccountInfo_RefreshFavorite_Hook, &old_UIAccRefreshFav);
    TRY_HOOK(21, a_UIAccAll,     UIAccountInfo_RefreshAll_Hook,      &old_UIAccRefreshAll);
    TRY_HOOK(22, a_UIAccOpen,    UIAccountInfo_OnOpened_Hook,        &old_UIAccOnOpened);
    TRY_HOOK(23, a_LoadPortrait, LoadPortraitSpine_Hook,           &old_LoadPortraitSpine);
    TRY_HOOK(24, a_EntityAwake,  EntityVisual_Awake_Hook,          &old_EntityVisualAwake);
    TRY_HOOK(25, a_EntityStart,  EntityVisual_Start_Hook,          &old_EntityVisualStart);
    TRY_HOOK(26, a_CharVisLate,  CharacterVisual_LateUpdate_Hook,  &old_CharacterVisualLateUpdate);
    }   // if (!g_safeMode)

#undef TRY_HOOK

    // Unity API 符号解析放在这里（hook 安装阶段，游戏主循环还没跑起来）。
    // 之前放在运行期线程里循环重试，会和游戏线程同时遍历程序集列表做 strcmp，
    // 实测崩在 __strcmp_aarch64（tombstone_11/12/13/14）。这里同步做一次即可。
    InitUnityApi();
    LOGI("Unity API 预热: %s (setScale=%p setRot=%p getTr=%p getMyTr=%p)",
         g_unityApiReady ? "OK" : "失败",
         (void*)g_miSetScale, (void*)g_miSetRot, (void*)g_miGetTransform,
         (void*)g_miGetMyTransform);

    // 启动外观驱动线程（只启动一次）
    {
        static bool s_started = false;
        if (!s_started) {
            s_started = true;
            pthread_t th;
            if (pthread_create(&th, nullptr, lobby_look_thread, nullptr) == 0) {
                pthread_detach(th);
            }
        }
    }

    LOGI("=========== hooks installed: %d/%d ===========", okHooks, totalHooks);

    // 启动自检：把真正生效的配置值全部打出来。
    // 之后再遇到"我没开任何功能却崩了"，直接看这段就知道开关真实状态。
    LOGI("配置快照: 配装解锁=%d 换角色=%d(global=%d id=%lld) "
         "伤害=%d(%dx) 锁血=%d 移速=%d(%dx) 射程=%d(%dx) 射速=%d(%dx) "
         "雨=%d 雪=%d 字号=%d 自动旋转=%d(%d度/s) 缩放=%d(%d%%) 倒立=%d "
         "本地等级=%d(%d)",
         (int)Config.memoryLobby.unlockAllMemoryLobby,
         (int)Config.memoryLobby.replaceCharacter,
         (int)Config.memoryLobby.globalReplace,
         Config.memoryLobby.characterId,
         (int)Config.battle.enableDamageMult, Config.battle.damageMultiplier,
         (int)Config.battle.enableGodMode,
         (int)Config.battle.enableMoveSpeed, Config.battle.moveSpeedMultiplier,
         (int)Config.battle.enableAttackRange, Config.battle.attackRangeMultiplier,
         (int)Config.battle.enableFireRate, Config.battle.fireRateMultiplier,
         (int)Config.ui.enableRain, (int)Config.ui.enableSnow,
         Config.ui.fontScalePercent,
         (int)Config.lobbyLook.autoRotate, Config.lobbyLook.rotateSpeedDeg,
         (int)Config.lobbyLook.customScale, Config.lobbyLook.scalePercent,
         (int)Config.lobbyLook.upsideDown,
         (int)Config.localLevel.enable, Config.localLevel.level);
    LOGI("战斗功能总开关 AnyBattleFeatureOn=%d（0 = 战斗 hook 完全透传）",
         (int)AnyBattleFeatureOn());
    LOGI("所有功能开关默认关闭，行为与未注入一致；请在面板里手动打开");
    NotifyInjected(okHooks, totalHooks);
}

// ==================== 外观功能的独立驱动线程 ====================
// 为什么不能放在 RenderOverlay 里：面板没打开时 overlay 根本没挂载，
// step()/RenderOverlay 都不会被调用，功能就永远不生效。
// 这里起一个自己的线程，attach 到 il2cpp 后固定 60Hz 推进变换。
static void* lobby_look_thread(void*) {
    // 等 il2cpp 域就绪
    for (int i = 0; i < 200; i++) {
        if (il2cpp_domain_get && il2cpp_thread_attach && il2cpp_domain_get()) break;
        usleep(100000);
    }
    auto domain = il2cpp_domain_get ? il2cpp_domain_get() : nullptr;
    if (domain && il2cpp_thread_attach) il2cpp_thread_attach(domain);
    LOGI("外观驱动线程已启动");

    long long last = TapNowMs();
    while (true) {
        usleep(16666);   // ~60Hz
        long long now = TapNowMs();
        float dt = (float)(now - last) / 1000.0f;
        last = now;
        if (dt <= 0.0f || dt > 0.5f) dt = 0.016f;   // 防止卡顿后突跳
        // 变换由各对象自己的回调施加（见 ApplyLookToAlive），
        // 这里只做心跳，避免缓存指针导致的悬空访问
        (void)dt;
        RefreshAllLevelLabels();   // 定期重刷所有界面的等级标签
    }
    return nullptr;
}

void* main_thread(void* arg)
{
    // 起个正常的线程名（仅改名，不做任何 hook）
    {
        char name[] = "HeapTaskDaemon";
        // prctl 的宏在部分 sysroot 里不可见；SYS_prctl 在 aarch64 上是 167
        syscall(167 /*SYS_prctl*/, 15 /*PR_SET_NAME*/, name, 0, 0, 0);
    }

    // 等 libil2cpp 起来（最多等 60s，不再死等）
    void* handle = nullptr;
    for (int i = 0; i < 120 && handle == nullptr; i++) {
        handle = xdl_open("libil2cpp.so", 0);
        if (!handle) usleep(500000);
    }
    if (!handle) {
        LOGE("libil2cpp.so 未找到，放弃注入");
        NotifyInjected(0, 10);
        return nullptr;
    }

    il2cpp_api_init(handle);
    load_config(OBFUSCATE("/storage/emulated/0/Android/data/azusa_cfg.ini"));
    init_my_hook();
    return nullptr;
}

// ==================== 纹理 ====================
static void* g_bgTex = nullptr;
static void* g_iconTex = nullptr;
static void* g_avatarTex = nullptr;
static void* g_charTex = nullptr;   // 右下角贴的透明抠图人物
// 当前生效背景图尺寸（远程图可能和内置默认图不同）
static int g_bgImgW = -1, g_bgImgH = -1;

static void* MakeTexture(const unsigned char* rgba, int w, int h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (!tex) return nullptr;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glBindTexture(GL_TEXTURE_2D, 0);
    return (void*)(uintptr_t)tex;
}

static void DownsampleToSmall(const unsigned char* src, int sw, int sh);   // 前置声明

static void EnsureTextures() {
    if (!g_bgTex) {
        g_bgTex = MakeTexture(ui_bg_rgba, ui_bg_w, ui_bg_h);
        DownsampleToSmall(ui_bg_rgba, ui_bg_w, ui_bg_h);   // 模糊输入（CPU，一次）
    }
    if (!g_iconTex) g_iconTex = MakeTexture(ui_icon_rgba, ui_icon_w, ui_icon_h);
    if (!g_avatarTex) g_avatarTex = MakeTexture(ui_avatar_rgba, ui_avatar_w, ui_avatar_h);
    if (!g_charTex) g_charTex = MakeTexture(ui_char_rgba, ui_char_w, ui_char_h);
}


// ==================== 高斯模糊（按钮底） ====================
// 做法：把当前背景纹理在 CPU 上做「降采样 + 多次盒式模糊 + 升采样」，
// 得到一张模糊后的全屏底图纹理；按钮绘制时按自己的屏幕矩形取对应的 uv
// 区域，再用 AddImageRounded 圆角裁切 —— 视觉上等价于「按钮背后那一片背景被模糊」，
// 也就是真正的 Backdrop Blur（毛玻璃），而不是把按钮本身涂成半透明白。
//
// 性能：只在背景纹理变化时重算一次（g_blurSrcTex 变了才重做），
// 归一化盒式模糊用滑动窗口，O(w*h)，一次 1080x1920 约 3~5ms，可接受。

static void* g_blurTex = nullptr;      // 模糊后的全屏纹理
static void* g_blurSrcTex = nullptr;   // 这张模糊图对应的源纹理（变了才重算）
static int   g_blurW = 0, g_blurH = 0; // 模糊图的像素尺寸（降采样后）

// 背景图当前在屏幕上的绘制矩形与 uv（DrawButtonBackdrop 用它精确取样，
// 保证按钮毛玻璃和背后真实看到的背景像素一一对应）
static ImVec2 g_bgDrawMin(0, 0), g_bgDrawMax(0, 0);
static ImVec2 g_bgDrawUV0(0, 0), g_bgDrawUV1(1, 1);
static bool   g_bgDrawValid = false;

// 当前背景的降采样像素缓存（模糊的输入）。远程换图时同步更新。
static std::vector<unsigned char> g_bgSmallPix;
static int g_bgSmallW = 0, g_bgSmallH = 0;

// 一维盒式模糊（水平），滑动窗口，边界钳制
static void BoxBlurH(const unsigned char* src, unsigned char* dst, int w, int h, int r) {
    if (r <= 0) { memcpy(dst, src, (size_t)w * h * 4); return; }
    const int span = r * 2 + 1;
    for (int y = 0; y < h; y++) {
        const unsigned char* row = src + (size_t)y * w * 4;
        unsigned char* out = dst + (size_t)y * w * 4;
        int sr = 0, sg = 0, sb = 0, sa = 0;
        // 初始窗口（左侧越界钳制到第 0 列）
        for (int i = -r; i <= r; i++) {
            int x = i < 0 ? 0 : (i >= w ? w - 1 : i);
            sr += row[x * 4 + 0]; sg += row[x * 4 + 1];
            sb += row[x * 4 + 2]; sa += row[x * 4 + 3];
        }
        for (int x = 0; x < w; x++) {
            out[x * 4 + 0] = (unsigned char)(sr / span);
            out[x * 4 + 1] = (unsigned char)(sg / span);
            out[x * 4 + 2] = (unsigned char)(sb / span);
            out[x * 4 + 3] = (unsigned char)(sa / span);
            int xa = x - r;     if (xa < 0) xa = 0;      if (xa >= w) xa = w - 1;
            int xb = x + r + 1; if (xb < 0) xb = 0;      if (xb >= w) xb = w - 1;
            sr += row[xb * 4 + 0] - row[xa * 4 + 0];
            sg += row[xb * 4 + 1] - row[xa * 4 + 1];
            sb += row[xb * 4 + 2] - row[xa * 4 + 2];
            sa += row[xb * 4 + 3] - row[xa * 4 + 3];
        }
    }
}

// 一维盒式模糊（垂直）
static void BoxBlurV(const unsigned char* src, unsigned char* dst, int w, int h, int r) {
    if (r <= 0) { memcpy(dst, src, (size_t)w * h * 4); return; }
    const int span = r * 2 + 1;
    for (int x = 0; x < w; x++) {
        int sr = 0, sg = 0, sb = 0, sa = 0;
        for (int i = -r; i <= r; i++) {
            int y = i < 0 ? 0 : (i >= h ? h - 1 : i);
            const unsigned char* p = src + ((size_t)y * w + x) * 4;
            sr += p[0]; sg += p[1]; sb += p[2]; sa += p[3];
        }
        for (int y = 0; y < h; y++) {
            unsigned char* o = dst + ((size_t)y * w + x) * 4;
            o[0] = (unsigned char)(sr / span);
            o[1] = (unsigned char)(sg / span);
            o[2] = (unsigned char)(sb / span);
            o[3] = (unsigned char)(sa / span);
            int ya = y - r;     if (ya < 0) ya = 0;      if (ya >= h) ya = h - 1;
            int yb = y + r + 1; if (yb < 0) yb = 0;      if (yb >= h) yb = h - 1;
            const unsigned char* pa = src + ((size_t)ya * w + x) * 4;
            const unsigned char* pb = src + ((size_t)yb * w + x) * 4;
            sr += pb[0] - pa[0];
            sg += pb[1] - pa[1];
            sb += pb[2] - pa[2];
            sa += pb[3] - pa[3];
        }
    }
}

// 把源图降采样进 g_bgSmallPix（CPU，不碰 GL）。换背景图时调一次。
static void DownsampleToSmall(const unsigned char* src, int sw, int sh) {
    if (!src || sw <= 0 || sh <= 0) return;
    int dw = sw / 8, dh = sh / 8;
    if (dw < 8) dw = 8;
    if (dh < 8) dh = 8;
    if (dw > 240) { dh = dh * 240 / dw; dw = 240; }
    if (dh > 240) { dw = dw * 240 / dh; dh = 240; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;

    g_bgSmallPix.assign((size_t)dw * dh * 4, 0);
    for (int y = 0; y < dh; y++) {
        int sy0 = (int)((long long)y * sh / dh);
        int sy1 = (int)((long long)(y + 1) * sh / dh);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > sh) sy1 = sh;
        for (int x = 0; x < dw; x++) {
            int sx0 = (int)((long long)x * sw / dw);
            int sx1 = (int)((long long)(x + 1) * sw / dw);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > sw) sx1 = sw;
            long r = 0, g = 0, b = 0, a = 0, n = 0;
            for (int yy = sy0; yy < sy1; yy++) {
                const unsigned char* row = src + ((size_t)yy * sw) * 4;
                for (int xx = sx0; xx < sx1; xx++) {
                    r += row[xx * 4 + 0]; g += row[xx * 4 + 1];
                    b += row[xx * 4 + 2]; a += row[xx * 4 + 3];
                    n++;
                }
            }
            if (n <= 0) n = 1;
            unsigned char* o = &g_bgSmallPix[((size_t)y * dw + x) * 4];
            o[0] = (unsigned char)(r / n); o[1] = (unsigned char)(g / n);
            o[2] = (unsigned char)(b / n); o[3] = (unsigned char)(a / n);
        }
    }
    g_bgSmallW = dw;
    g_bgSmallH = dh;
}

// 用缓存的降采样图生成模糊纹理（GL 操作，必须在 GL 线程）
static void BakeBlurFromSmall() {
    if (g_bgSmallPix.empty() || g_bgSmallW <= 0 || g_bgSmallH <= 0) return;
    const int dw = g_bgSmallW, dh = g_bgSmallH;

    std::vector<unsigned char> small = g_bgSmallPix;   // 拷贝一份，保留原始缓存
    std::vector<unsigned char> tmp(small.size());
    int radius = 6;
    for (int pass = 0; pass < 2; pass++) {
        BoxBlurH(small.data(), tmp.data(), dw, dh, radius);
        BoxBlurV(tmp.data(), small.data(), dw, dh, radius);
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (!tex) return;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, dw, dh, 0, GL_RGBA, GL_UNSIGNED_BYTE, small.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    if (g_blurTex) {
        GLuint old = (GLuint)(uintptr_t)g_blurTex;
        glDeleteTextures(1, &old);
    }
    g_blurTex = (void*)(uintptr_t)tex;
    g_blurW = dw;
    g_blurH = dh;
    g_blurSrcTex = g_bgTex;
}

// 按钮底：把「按钮所在那一块屏幕区域」的模糊背景贴上去（圆角裁切 + 轻微提亮）
// 坐标是绝对屏幕坐标（ImGui 的 draw list 用的就是这个）
static void DrawButtonBackdrop(ImDrawList* dl, const ImVec2& pmin, const ImVec2& pmax,
                               float rounding, float tintAlpha = 0.42f) {
    if (!g_blurTex || glWidth <= 0 || glHeight <= 0) {
        // 
        dl->AddRectFilled(pmin, pmax, IM_COL32(255, 255, 255, 210), rounding);
        return;
    }
    // 屏幕坐标 → 模糊纹理 uv。
    // 模糊纹理是「整张背景图」降采样来的，而背景图是 cover 绘在面板矩形内，
    // 所以这里按面板矩形 + 当时的 uv 裁切做线性映射，
    // 按钮毛玻璃取到的就是它背后真实那片背景像素（等同 backdrop-filter）。
    float bx0 = 0.0f, by0 = 0.0f, bx1 = 1.0f, by1 = 1.0f;   // 默认全屏
    float ax = 0.0f, ay = 0.0f, aw = 1.0f, ah = 1.0f;       // 背景绘制矩形
    if (g_bgDrawValid) {
        bx0 = g_bgDrawUV0.x; by0 = g_bgDrawUV0.y;
        bx1 = g_bgDrawUV1.x; by1 = g_bgDrawUV1.y;
        ax = g_bgDrawMin.x; ay = g_bgDrawMin.y;
        aw = g_bgDrawMax.x - g_bgDrawMin.x;
        ah = g_bgDrawMax.y - g_bgDrawMin.y;
    } else if (glWidth > 0 && glHeight > 0) {
        ax = 0; ay = 0; aw = (float)glWidth; ah = (float)glHeight;
    }
    if (aw <= 1.0f) aw = 1.0f;
    if (ah <= 1.0f) ah = 1.0f;
    float u0 = bx0 + (pmin.x - ax) / aw * (bx1 - bx0);
    float v0 = by0 + (pmin.y - ay) / ah * (by1 - by0);
    float u1 = bx0 + (pmax.x - ax) / aw * (bx1 - bx0);
    float v1 = by0 + (pmax.y - ay) / ah * (by1 - by0);
    if (u0 < 0) u0 = 0; if (v0 < 0) v0 = 0;
    if (u1 > 1) u1 = 1; if (v1 > 1) v1 = 1;
    dl->AddImageRounded((ImTextureID)g_blurTex, pmin, pmax, ImVec2(u0, v0), ImVec2(u1, v1),
                        COL_WHITE, rounding);
    // 白色提亮，保证深色背景下按钮不至于糊成一团
    int a = (int)(tintAlpha * 255.0f);
    if (a > 0) dl->AddRectFilled(pmin, pmax, IM_COL32(255, 255, 255, a), rounding);
}


// ========================================
// 替换 ImGui::Button：，再画文字，
// 点击区域用 InvisibleButton 拿（不画 ImGui 自带底）。
// tint 是叠加的按钮色（品牌蓝/粉色等），传 0 表示纯毛玻璃白。
static bool GlassButton(const char* label, const ImVec2& size, ImU32 tint = 0,
                        float rounding = 18.0f, bool pressedTint = false) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;

    const ImVec2 pos = window->DC.CursorPos;
    ImVec2 sz = size;
    if (sz.x <= 0.0f) sz.x = ImGui::GetContentRegionAvail().x;
    if (sz.y <= 0.0f) sz.y = ImGui::GetFrameHeight() + 12.0f;

    const ImGuiID id = window->GetID(label);
    const ImRect bb(pos, ImVec2(pos.x + sz.x, pos.y + sz.y));
    ImGui::ItemSize(bb);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered = false, held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

    ImDrawList* dl = window->DrawList;

    // 1) 毛玻璃底
    DrawButtonBackdrop(dl, bb.Min, bb.Max, rounding, held ? 0.58f : (hovered ? 0.50f : 0.42f));

    // 2) 可选按钮色叠加
    if (tint != 0) {
        ImVec4 tc = ImGui::ColorConvertU32ToFloat4(tint);
        float a = held ? 0.92f : (hovered ? 0.85f : 0.75f);
        dl->AddRectFilled(bb.Min, bb.Max, ImGui::GetColorU32(ImVec4(tc.x, tc.y, tc.z, a)), rounding);
    }

    // 3) 边缘高光，强化玻璃质感
    dl->AddRect(bb.Min, bb.Max,
                hovered ? IM_COL32(255, 255, 255, 220) : IM_COL32(255, 255, 255, 130),
                rounding, 0, hovered ? 2.0f : 1.2f);

    // 4) 文字居中
    // 关键：label 
    char disp[192];
    {
        const char* hash = strstr(label, "##");
        size_t n = hash ? (size_t)(hash - label) : strlen(label);
        if (n >= sizeof(disp)) n = sizeof(disp) - 1;
        memcpy(disp, label, n);
        disp[n] = 0;
    }
    const ImVec2 ts = ImGui::CalcTextSize(disp, NULL, true);
    ImVec2 tp(bb.Min.x + (sz.x - ts.x) * 0.5f, bb.Min.y + (sz.y - ts.y) * 0.5f);
    ImU32 textCol = (tint != 0) ? COL_WHITE
                                : (hovered ? IM_COL32(255, 255, 255, 255) : COL_TEXT);
    dl->AddText(tp, textCol, disp);

    return pressed;
}

// ==================== 开关控件 ====================
static std::map<ImGuiID, float> g_toggleAnim;

static bool ToggleSwitch(const char* label, bool* v) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;

    const ImGuiStyle& style = ImGui::GetStyle();
    const ImGuiID id = window->GetID(label);

    const float h = 56.0f;
    const float w = 104.0f;
    const ImVec2 labelSize = ImGui::CalcTextSize(label, NULL, true);
    const ImVec2 pos = window->DC.CursorPos;
    const float spacing = 22.0f;
    const ImRect bb(pos, ImVec2(pos.x + w + spacing + labelSize.x, pos.y + h));
    ImGui::ItemSize(ImVec2(bb.GetWidth(), h), style.FramePadding.y);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered = false, held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    if (pressed) {
        *v = !*v;
        ImGui::MarkItemEdited(id);
    }

    float& t = g_toggleAnim[id];
    float target = *v ? 1.0f : 0.0f;
    float speed = 8.0f * ImGui::GetIO().DeltaTime;
    if (speed > 1.0f) speed = 1.0f;
    t += (target - t) * speed;

    ImDrawList* dl = window->DrawList;
    const ImU32 trackCol = ImGui::GetColorU32(ImLerp(ImVec4(0.75f, 0.75f, 0.80f, 0.95f),
                                                     ImVec4(1.00f, 0.54f, 0.70f, 1.00f), t));
    // 
    DrawButtonBackdrop(dl, bb.Min, ImVec2(bb.Min.x + w, bb.Min.y + h), h * 0.5f, 0.50f);
    {
        ImVec4 tc = ImGui::ColorConvertU32ToFloat4(trackCol);
        dl->AddRectFilled(bb.Min, ImVec2(bb.Min.x + w, bb.Min.y + h),
                          ImGui::GetColorU32(ImVec4(tc.x, tc.y, tc.z, 0.72f)), h * 0.5f);
    }
    if (hovered) {
        dl->AddRect(bb.Min, ImVec2(bb.Min.x + w, bb.Min.y + h), IM_COL32(255, 255, 255, 170),
                    h * 0.5f, 0, 2.0f);
    }

    const float knobR = h * 0.5f - 5.0f;
    const float x0 = bb.Min.x + knobR + 5.0f;
    const float x1 = bb.Min.x + w - knobR - 5.0f;
    const float kx = x0 + (x1 - x0) * t;
    dl->AddCircleFilled(ImVec2(kx, bb.Min.y + h * 0.5f), knobR, IM_COL32(0, 0, 0, 40));
    dl->AddCircleFilled(ImVec2(kx, bb.Min.y + h * 0.5f - 1.0f), knobR, IM_COL32(255, 255, 255, 235));
    dl->AddCircle(ImVec2(kx, bb.Min.y + h * 0.5f - 1.0f), knobR, IM_COL32(255, 255, 255, 255), 32, 1.5f);

    const ImVec2 tp(bb.Min.x + w + spacing, bb.Min.y + (h - labelSize.y) * 0.5f);
    dl->AddText(tp, COL_TEXT, label);
    return pressed;
}

// ==================== 图标状态 ====================
static ImVec2 g_iconPos(0, 0);
static bool g_iconInited = false;
static bool g_uiOpen = false;
static bool g_showIcon = true;       // 悬浮图标（默认显示；音量键也可唤起面板）
static bool g_dragging = false;
static ImVec2 g_dragMouseStart(0, 0);
static ImVec2 g_dragIconStart(0, 0);
static float g_dragDist = 0.0f;
static bool g_prevDown = false;

static const float ICON_SIZE = 132.0f;

// ==================== 灵动岛窗口状态 ====================

static IslandContext g_island;
static bool g_minimized = false;   // 是否处于
static char g_islandText[128] = "AzusaBA辅助";

static void NoticeOnOpen();   // 前置声明（打开面板时拉公告并重判闸门）

static void IslandExpand() {
    g_minimized = false;
    g_island.state = STATE_FULL;
    g_island.transitioning = true;
    g_uiOpen = true;
    NoticeOnOpen();
}

// 供 Java（音量键）调用
extern "C" void KaiToggleUI() {
    // 音量键直接展开
    if (g_minimized) {
        IslandExpand();
        return;
    }
    bool wasOpen = g_uiOpen;
    g_uiOpen = !g_uiOpen;
    if (!g_uiOpen) {
        g_minimized = false;
        g_island.state = STATE_FULL;
        g_island.transitioning = false;
    }
    if (g_uiOpen && !wasOpen) NoticeOnOpen();
    NotifyToggle(g_uiOpen);
}

extern "C" void KaiSetUIOpen(bool open) {
    if (open) {
        // /关闭 → 完整面板
        bool wasOpen = g_uiOpen;
        g_minimized = false;
        g_island.state = STATE_FULL;
        g_uiOpen = true;
        if (!wasOpen) NoticeOnOpen();
    } else {
        g_uiOpen = false;
        g_minimized = false;
        g_island.state = STATE_FULL;
        g_island.transitioning = false;
    }
    NotifyToggle(g_uiOpen);
}

extern "C" bool KaiIsUIOpen() {
    return g_uiOpen;
}

static void DrawFloatingIcon() {
    if (!g_iconInited) {
        g_iconPos = ImVec2(glWidth - ICON_SIZE - 46.0f, glHeight * 0.34f);
        g_iconInited = true;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    ImRect rect(g_iconPos, ImVec2(g_iconPos.x + ICON_SIZE, g_iconPos.y + ICON_SIZE));

    // 拖拽 / 点击
    bool down = io.MouseDown[0];
    if (!down && g_prevDown && g_dragging) {
        g_dragging = false;
        if (g_dragDist < 16.0f) KaiSetUIOpen(true);
    }
    if (down && !g_prevDown && rect.Contains(io.MousePos)) {
        g_dragging = true;
        g_dragMouseStart = io.MousePos;
        g_dragIconStart = g_iconPos;
        g_dragDist = 0.0f;
    }
    if (g_dragging && down) {
        ImVec2 d(io.MousePos.x - g_dragMouseStart.x, io.MousePos.y - g_dragMouseStart.y);
        g_dragDist = sqrtf(d.x * d.x + d.y * d.y);
        g_iconPos = ImVec2(g_dragIconStart.x + d.x, g_dragIconStart.y + d.y);
        if (g_iconPos.x < 0) g_iconPos.x = 0;
        if (g_iconPos.y < 0) g_iconPos.y = 0;
        if (g_iconPos.x > glWidth - ICON_SIZE) g_iconPos.x = glWidth - ICON_SIZE;
        if (g_iconPos.y > glHeight - ICON_SIZE) g_iconPos.y = glHeight - ICON_SIZE;
        rect = ImRect(g_iconPos, ImVec2(g_iconPos.x + ICON_SIZE, g_iconPos.y + ICON_SIZE));
    }
    g_prevDown = down;

    // 光晕
    dl->AddCircleFilled(ImVec2(g_iconPos.x + ICON_SIZE * 0.5f, g_iconPos.y + ICON_SIZE * 0.5f),
                        ICON_SIZE * 0.60f, IM_COL32(255, 160, 195, g_dragging ? 120 : 70), 48);
    if (g_iconTex) {
        dl->AddImageRounded(g_iconTex, rect.Min, rect.Max, ImVec2(0, 0), ImVec2(1, 1),
                            COL_WHITE, ICON_SIZE * 0.5f);
    } else {
        dl->AddCircleFilled(ImVec2(g_iconPos.x + ICON_SIZE * 0.5f, g_iconPos.y + ICON_SIZE * 0.5f),
                            ICON_SIZE * 0.5f, COL_BRAND, 48);
    }
}

// ==================== 页面 ====================
static long long g_searchId = 0;

static void DrawBackgroundImage(const ImVec2& pmin, const ImVec2& pmax, float rounding) {
    if (!g_bgTex) return;
    // cover: 保持比例铺满
    float boxW = pmax.x - pmin.x, boxH = pmax.y - pmin.y;
    int imgW = g_bgImgW > 0 ? g_bgImgW : ui_bg_w;
    int imgH = g_bgImgH > 0 ? g_bgImgH : ui_bg_h;
    float imgAspect = (float)imgW / (float)imgH;
    float boxAspect = boxW / boxH;
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (boxAspect > imgAspect) {
        // 需要裁掉上下
        float need = imgAspect / boxAspect;
        float pad = (1.0f - need) * 0.5f;
        uv0.y = pad; uv1.y = 1.0f - pad;
    } else {
        float need = boxAspect / imgAspect;
        float pad = (1.0f - need) * 0.5f;
        uv0.x = pad; uv1.x = 1.0f - pad;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImageRounded(g_bgTex, pmin, pmax, uv0, uv1, COL_WHITE, rounding);
    // 白色雾面，保证文字可读
    dl->AddRectFilled(pmin, pmax, IM_COL32(255, 255, 255, 120), rounding);

    g_bgDrawMin = pmin;
    g_bgDrawMax = pmax;
    g_bgDrawUV0 = uv0;
    g_bgDrawUV1 = uv1;
    g_bgDrawValid = true;
}

static int g_page = 0;   // 0 = 主页声明, 1 = 主要功能, 2 = 瞄准功能, 3 = 程序设置, 4 = 更新公告

// ==================== 角色 ID 输入：数字键盘 / ID 列表弹窗 ====================
static bool  g_showKeypad = false;     // 数字键盘是否展开
static bool  g_showIdList = false;     // ID 列表弹窗是否展开
static char  g_idBuf[16] = {0};        // 正在输入的 ID 文本

static void IdBufReset() {
    snprintf(g_idBuf, sizeof(g_idBuf), "%lld",
             Config.memoryLobby.characterId > 0 ? Config.memoryLobby.characterId : 0);
}
static long long IdBufValue() {
    long long v = 0;
    for (int i = 0; g_idBuf[i]; i++) {
        if (g_idBuf[i] >= '0' && g_idBuf[i] <= '9') {
            v = v * 10 + (g_idBuf[i] - '0');
            if (v > 9999999999LL) return 9999999999LL;   // 防止溢出
        }
    }
    return v;
}

// ==================== 翻页动画（线性）====================
// 切页时内容从右侧线性滑入 + 淡入，整个过程 g_pageAnim 从 0 匀速走到 1。
// 之前是瞬间切换，没有任何过渡。
static float g_pageAnim = 1.0f;                 // 1 = 动画结束（稳态）
static int   g_pagePrev = 0;                    // 上一页（用于方向判定，暂时只做单向滑入）
static const float kPageAnimDur = 0.20f;        // 整段动画时长（秒）

// 请求切页：只在页真的变了时重置动画，重复点同一页不会闪
static void PageSwitchTo(int pageIdx) {
    if (pageIdx == g_page) return;
    g_pagePrev = g_page;
    g_page = pageIdx;
    g_pageAnim = 0.0f;
}

// ==================== 运行模式（手机端 / PC端）====================
// 手机端：保持原有行为，用户按【音量−】唤起面板。
// PC端  ：进游戏后自动挂载 overlay 并打开面板（模拟器/串流场景用）。
// 模式写在游戏私有目录 azusa_mode.txt，Java 侧启动时读它决定是否自动挂面板。
// NoticeRead/NoticeWrite 定义在文件后面，这里先声明
static std::string NoticeRead(const char* name, size_t cap);
static void NoticeWrite(const char* name, const std::string& s);

static int  g_runMode = 0;        // 0 = 手机端, 1 = PC端
static bool g_runModeLoaded = false;

static void ModeLoad() {
    if (g_runModeLoaded) return;
    g_runModeLoaded = true;
    // 优先读 APP 写的公共文件，其次读游戏私有目录里的旧文件
    std::string v;
    int fd = (int)syscall(56 /*openat*/, -100, "/sdcard/Azusa/mode.txt", 0, 0);
    if (fd >= 0) {
        char buf[64];
        long n = (long)syscall(63 /*read*/, fd, buf, sizeof(buf));
        syscall(57 /*close*/, fd);
        if (n > 0) v.assign(buf, (size_t)n);
    }
    if (v.empty()) v = NoticeRead("azusa_mode.txt", 32);
    g_runMode = (v.find("pc") != std::string::npos) ? 1 : 0;
}

static void ModeSave(int mode) {
    g_runMode = mode;
    NoticeWrite("azusa_mode.txt", mode == 1 ? "pc" : "phone");
}

// 公告闸门（定义在后面）
static void NoticeOnOpen();
static void NoticeStartFetch(bool force);
static void StartBgFetch(bool force);
static void OpenUrlInBrowser(const char* url);
static std::string RemoteNoticeUrlCache();
static bool NoticePendingNow();
static std::string NoticeBodySnapshot();
extern const char* NOTICE_BUILTIN;

static void DrawSideNavItem(const char* label, int pageIdx, const ImVec2& size) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID id = window->GetID(label);
    ImVec2 pos = window->DC.CursorPos;
    ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::ItemSize(size, 6.0f);
    if (!ImGui::ItemAdd(bb, id)) return;

    bool hovered = false, held = false;
    if (ImGui::ButtonBehavior(bb, id, &hovered, &held)) {
        PageSwitchTo(pageIdx);   // 触发线性翻页动画
    }

    ImDrawList* dl = window->DrawList;
    const bool active = (g_page == pageIdx);
    // 毛玻璃底（未选中项更透明；选中项叠品牌蓝）
    DrawButtonBackdrop(dl, bb.Min, bb.Max, size.y * 0.5f, active ? 0.18f : (hovered ? 0.52f : 0.44f));
    ImU32 bg = active ? COL_BRAND : IM_COL32(0, 0, 0, 0);
    if (active) dl->AddRectFilled(bb.Min, bb.Max, bg, size.y * 0.5f);
    dl->AddCircleFilled(ImVec2(bb.Min.x + 26, bb.Min.y + size.y * 0.5f), 6.0f,
                        active ? COL_WHITE : IM_COL32(150, 150, 160, 170));
    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(bb.Min.x + 48, bb.Min.y + (size.y - ts.y) * 0.5f),
                active ? COL_WHITE : COL_TEXT, label);
}

static void DrawPageTop(const char* title) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 ts = ImGui::CalcTextSize(title);
    float avail = ImGui::GetContentRegionAvail().x;
    dl->AddText(ImVec2(p.x + (avail - ts.x) * 0.5f, p.y), COL_TEXT, title);
    ImGui::Dummy(ImVec2(0, ts.y + 16));
    dl->AddLine(ImVec2(p.x, p.y + ts.y + 20), ImVec2(p.x + avail, p.y + ts.y + 20),
                COL_LINE, 2.0f);
    ImGui::Dummy(ImVec2(0, 14));
}

static void DrawHomePage() {
    DrawPageTop("主页声明");

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
    ImGui::Text("AzusaBA");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("AzusaBA辅助");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 12));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("作者  AzusaBA");
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::TextWrapped("此辅助完全公益，请勿倒卖");
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::TextWrapped("本项目仅供学习研究，请勿倒卖");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 16));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("功能一览");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("记忆大厅：解锁所有记忆大厅 / 替换大厅角色");
    ImGui::TextWrapped("战斗：伤害倍率、锁血、人物移速、人物射程、枪械射速");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 16));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("使用说明：");
    ImGui::TextWrapped("1. 点右侧圆形图标，或按 音量− 键 唤起面板");
    ImGui::TextWrapped("2. 记忆大厅：开开关后回大厅点一下换人按钮");
    ImGui::TextWrapped("3. 战斗：进战斗后按需打开对应开关");
    ImGui::TextWrapped("4. 所有功能默认关闭，需手动开启");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 16));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("战斗数值服务器会校验，可能不结算甚至封号，风险自负。");
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::Text("v" AZUSA_VERSION "  ·  适配国服 " AZUSA_GAME_VERSION);
    ImGui::PopStyleColor();
}

// 瞄准分区已删除：导航、页面分发里的瞄准页全部移除。

static void DrawSettingsPage() {
    DrawPageTop("程序设置");

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 150), COL_CARD_BG, 18.0f);
    ImGui::Dummy(ImVec2(18, 16));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("当前版本");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("v" AZUSA_VERSION);
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("适配国服 " AZUSA_GAME_VERSION);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(18, 16));

    // 运行模式在 APP（点桌面图标进入的 AzusaBA 界面）里选，这里只显示当前状态。
    ModeLoad();
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("运行模式");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped(g_runMode == 1
        ? "PC端：进游戏后自动弹出面板"
        : "手机端：按【音量−】键唤起面板");
    ImGui::TextWrapped("如需切换，请回到桌面打开 AzusaBA 修改。");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 12));

    // ===== 大厅人物外观 =====
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("局内人物");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped(g_spineBaseCount > 0
            ? "已锁定 %d 个战斗角色（改动实时生效）"
            : "等待进入战斗…（进战斗后自动锁定角色）",
            g_spineBaseCount);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));

    ToggleSwitch("自动旋转", &Config.lobbyLook.autoRotate);
    if (Config.lobbyLook.autoRotate) {
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        ImGui::Text("旋转速度：%d°/秒", Config.lobbyLook.rotateSpeedDeg);
        ImGui::PopStyleColor();
        ImGui::SliderInt("##rotspd", &Config.lobbyLook.rotateSpeedDeg, 10, 360, "%d");
    }

    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("自定义大小", &Config.lobbyLook.customScale);
    if (Config.lobbyLook.customScale) {
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        ImGui::Text("缩放：%d%%", Config.lobbyLook.scalePercent);
        ImGui::PopStyleColor();
        ImGui::SliderInt("##lobbyscale", &Config.lobbyLook.scalePercent, 30, 300, "%d%%");
    }

    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("人物倒立", &Config.lobbyLook.upsideDown);

    // ===== 本地等级 =====
    ImGui::Dummy(ImVec2(0, 14));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("本地等级");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("只改本地显示，服务器数据不变，重登后仍是真实等级。");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("自定义等级", &Config.localLevel.enable);
    if (Config.localLevel.enable) {
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        ImGui::Text("等级：%d", Config.localLevel.level);
        ImGui::PopStyleColor();
        ImGui::SliderInt("##locallv", &Config.localLevel.level, 1, 90, "%d");
    }
    ImGui::Dummy(ImVec2(0, 14));

    // 特效与外观：雨 / 雪 / 字号
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("特效与外观");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("下雨特效", &Config.ui.enableRain);
    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("下雪特效", &Config.ui.enableSnow);
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("界面字号：%d%%", Config.ui.fontScalePercent);
    ImGui::PopStyleColor();
    ImGui::SliderInt("##fontsize", &Config.ui.fontScalePercent, 50, 150, "%d%%");
    ImGui::Dummy(ImVec2(0, 8));

    ImGui::Dummy(ImVec2(0, 12));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("公告来源：%s", RemoteNoticeUrlCache().c_str());
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 10));
    if (GlassButton("重新拉取公告", ImVec2(0, 78), COL_BRAND)) NoticeStartFetch(true);
    ImGui::Dummy(ImVec2(0, 8));
    if (GlassButton("重新拉取背景图", ImVec2(0, 78), COL_BRAND)) StartBgFetch(true);
    ImGui::Dummy(ImVec2(0, 12));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("战斗数值服务器会校验，可能不结算甚至封号，风险自负。");
    ImGui::PopStyleColor();
}

static void DrawNoticePage() {
    DrawPageTop("更新公告");

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 196), COL_CARD_BG, 18.0f);
    ImGui::Dummy(ImVec2(18, 16));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("最新版本");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("v" AZUSA_VERSION);
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    const char* dlUrl = OBFUSCATE("https://github.com/WOOUMJ/AzusaBA/releases");
    ImGui::TextWrapped("下载地址：%s", dlUrl);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.50f, 0.93f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.44f, 0.85f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    if (GlassButton("立即更新", ImVec2(w - 36.0f, 84.0f), COL_ACCENT)) {
        const char* dlUrl2 = OBFUSCATE("https://github.com/WOOUMJ/AzusaBA/releases");
        OpenUrlInBrowser(dlUrl2);
    }
    ImGui::PopStyleColor(3);
    ImGui::Dummy(ImVec2(0, 12));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("更新内容");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));
    std::string body = NoticeBodySnapshot();
    if (body.empty()) body = NOTICE_BUILTIN;
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x - 12.0f);
    ImGui::TextUnformatted(body.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 12));
}


static void DrawMainFeaturePage() {
    DrawPageTop("主要功能");

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ToggleSwitch("解锁所有记忆大厅", &Config.memoryLobby.unlockAllMemoryLobby);
    ImGui::Dummy(ImVec2(0, 8));
    ToggleSwitch("替换大厅角色", &Config.memoryLobby.replaceCharacter);
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("未拥有角色的记忆大厅受资源限制：spine 包没下载，数据给了也渲染不出来。");
    ImGui::PopStyleColor();

    // ---------------- 战斗功能 ----------------
    ImGui::Dummy(ImVec2(0, 12));
    {
        ImDrawList* dl2 = ImGui::GetWindowDrawList();
        ImVec2 p2 = ImGui::GetCursorScreenPos();
        dl2->AddLine(ImVec2(p2.x, p2.y), ImVec2(p2.x + ImGui::GetContentRegionAvail().x, p2.y),
                     COL_LINE, 2.0f);
    }
    ImGui::Dummy(ImVec2(0, 12));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
    ImGui::Text("战斗功能");
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ToggleSwitch("伤害倍率", &Config.battle.enableDamageMult);
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    ImGui::SliderInt("##dmgmult", &Config.battle.damageMultiplier, 1, 1000);
    ImGui::Dummy(ImVec2(0, 6));

    ToggleSwitch("锁血（我方伤害归零）", &Config.battle.enableGodMode);
    ImGui::Dummy(ImVec2(0, 6));

    ToggleSwitch("人物移速", &Config.battle.enableMoveSpeed);
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    ImGui::SliderInt("##movemult", &Config.battle.moveSpeedMultiplier, 1, 20);
    ImGui::Dummy(ImVec2(0, 6));

    ToggleSwitch("人物射程", &Config.battle.enableAttackRange);
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    ImGui::SliderInt("##rngmult", &Config.battle.attackRangeMultiplier, 1, 20);
    ImGui::Dummy(ImVec2(0, 6));

    ToggleSwitch("枪械射速", &Config.battle.enableFireRate);
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    ImGui::SliderInt("##firemult", &Config.battle.fireRateMultiplier, 1, 50);
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("属性类（伤害/锁血/移速/射程/射速）走同一通道，只改我方，敌人不受影响。");
    ImGui::TextWrapped("战斗数据服务器会校验，可能不结算甚至封号，风险自负。");
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0, 10));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y),
                COL_LINE, 2.0f);
    ImGui::Dummy(ImVec2(0, 12));

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("当前大厅角色");
    ImGui::PopStyleColor();

    // ---- 目标角色 ID：可直接输入任意 ID（支持全部 200+ 角色，不限于有大厅数据的）----
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("目标角色 ID（可直接填下面列表里的任意数字）");
    ImGui::PopStyleColor();

    {
        // ---- 当前输入值显示 ----
        char shown[32];
        long long cur = IdBufValue();
        snprintf(shown, sizeof(shown), "%lld", cur);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
        ImGui::Text("ID: %s", shown);
        ImGui::PopStyleColor();

        ImGui::SameLine();
        if (GlassButton(g_showKeypad ? "收起键盘" : "数字键盘",
                        ImVec2(170, 62), g_showKeypad ? COL_BRAND : 0, 14.0f)) {
            g_showKeypad = !g_showKeypad;
            if (g_showKeypad) IdBufReset();
        }
        ImGui::SameLine();
        if (GlassButton("选择角色", ImVec2(170, 62), 0, 14.0f)) {
            g_showIdList = true;
        }
        ImGui::SameLine();
        if (GlassButton("应用", ImVec2(120, 62), COL_BRAND, 14.0f)) {
            Config.memoryLobby.characterId = IdBufValue();
            LOGI("目标角色 ID 设为 %lld", Config.memoryLobby.characterId);
        }

        // ---- 数字键盘：1-9 / 0 / 删除 / 清空 ----
        if (g_showKeypad) {
            ImGui::Dummy(ImVec2(0, 8));
            const char* keys[12] = {"1","2","3","4","5","6","7","8","9","删除","0","清空"};
            float kw = (ImGui::GetContentRegionAvail().x - 20.0f) / 3.0f;
            for (int i = 0; i < 12; i++) {
                if (i % 3 != 0) ImGui::SameLine(0, 10.0f);
                char lbl[32];
                snprintf(lbl, sizeof(lbl), "%s##k%d", keys[i], i);
                bool isDel = (i == 9), isClr = (i == 11);
                ImU32 tint = isDel ? COL_ACCENT : (isClr ? 0 : 0);
                if (GlassButton(lbl, ImVec2(kw, 78), tint, 14.0f)) {
                    size_t len = strlen(g_idBuf);
                    if (isDel) {
                        if (len > 0) g_idBuf[len - 1] = 0;      // 删除最后一位
                    } else if (isClr) {
                        g_idBuf[0] = 0;                          // 清空
                    } else {
                        if (len < 13) {
                            g_idBuf[len] = keys[i][0];
                            g_idBuf[len + 1] = 0;
                        }
                    }
                    LOGD("ID 输入: %s", g_idBuf);
                }
            }
        }
    }

    ImGui::Dummy(ImVec2(0, 8));

    // ---- 全局替换开关 ----
    ToggleSwitch("全局替换（所有大厅角色 → 目标）", &Config.memoryLobby.globalReplace);

    // ---- 特殊学生快捷列表：点一下就设为目标 + 自动开启全局替换 ----
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
    ImGui::Text("特殊学生（点一下即全局替换）");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped("这些角色没有记忆大厅数据，全局替换后进大厅即可看到。");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6));
    {
        struct SpecialEntry { long long id; const char* name; };
        static const SpecialEntry kSpecial[] = {
            {19900000, "阿罗娜"},
            {19900001, "凛"},
            {19900002, "桃可"},
            {19900003, "空"},
            {19900004, "步"},
            {19900005, "葵"},
            {19900006, "普拉娜"},
            {190001724LL, "空 / 天使24"},
        };
        const int n = (int)(sizeof(kSpecial) / sizeof(kSpecial[0]));
        // 两列排布，省纵向空间
        for (int i = 0; i < n; i += 2) {
            float colW = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
            for (int k = 0; k < 2 && i + k < n; k++) {
                const SpecialEntry& e = kSpecial[i + k];
                if (k == 1) ImGui::SameLine(0, 10.0f);
                char label[96];
                snprintf(label, sizeof(label), "%s##sp%lld", e.name, e.id);
                bool sel = (Config.memoryLobby.characterId == e.id);
                if (GlassButton(label, ImVec2(colW, 62), sel ? COL_BRAND : 0, 14.0f)) {
                    Config.memoryLobby.characterId = e.id;
                    Config.memoryLobby.globalReplace = true;
                    LOGI("特殊学生选中: %s (%lld)，已开启全局替换", e.name, e.id);
                }
            }
        }
    }
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::TextWrapped(Config.memoryLobby.globalReplace
            ? "已开启：进大厅后所有角色位都会换成目标角色（含未拥有角色）"
            : "关闭时：只有「替换大厅角色」开关生效，且只换当前选中的那一个");
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0, 10));

    std::string curName = "跟随游戏";
    if (Config.memoryLobby.characterId > 0) {
        if (dynamicCharacterMap.count(Config.memoryLobby.characterId))
            curName = dynamicCharacterMap[Config.memoryLobby.characterId];
        else {
            char b[32];
            snprintf(b, sizeof(b), "%lld", Config.memoryLobby.characterId);
            curName = b;
        }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
    ImGui::Text("当前目标：%s", curName.c_str());
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0, 8));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
    ImGui::Text("共 %zu 个角色有记忆大厅数据（可为空，直接填 ID 也能用）",
                dynamicCharacterMap.size());
    ImGui::PopStyleColor();

    if (GlassButton("刷新列表", ImVec2(230, 70), COL_BRAND)) UpdateCharacterList();

    ImGui::BeginChild("##charlist", ImVec2(0, 0), true);
    if (dynamicCharacterMap.empty()) {
        ImGui::TextDisabled("列表为空：进入游戏大厅后点刷新，或直接在上面填 ID");
    } else {
        for (auto const& kv : dynamicCharacterMap) {
            char label[192];
            snprintf(label, sizeof(label), "%lld  %s", kv.first, kv.second.c_str());
            if (ImGui::Selectable(label, Config.memoryLobby.characterId == kv.first)) {
                Config.memoryLobby.characterId = kv.first;
            }
        }
    }
    ImGui::EndChild();
}

// ==================== 远程公告闸门 ====================
// 目的：每次进面板先弹公告，点确认才放行。公告正文从远程拉（Java 侧 RemoteNotice）。
// 判定逻辑：正文指纹 != 上次确认过的指纹 → 拦；相同 → 直接放。

static std::string g_noticeText;          // 当前公告正文
static std::mutex  g_noticeMx;            // 渲染线程 / 拉取线程共用
static bool        g_noticePending = false;// 正在拉取
static long long   g_noticePendingAt = 0;  // 开始拉取的时刻
static bool        g_noticeGateOn  = false;// 闸门是否在拦
static std::string g_noticeAckHash;       // 已确认过的指纹
static bool        g_noticeAckLoaded = false;
static bool        g_noticeDirReady = false;
static char        g_noticeDir[448] = {0};

static unsigned long long NoticeHash(const std::string& s) {
    // FNV-1a 64
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < s.size(); i++) {
        h ^= (unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void NoticeDir() {
    if (g_noticeDirReady) return;
    // 日志路径形如 /sdcard/Android/data/<pkg>/files/azusa_native_log.txt
    // 文件名去掉就是外部私有目录，正好放缓存和已读标记。
    static const char* fallback = "/sdcard/Android/data/com.RoamingStar.BlueArchive/files";
    if (g_nativeLogPath[0]) {
        strncpy(g_noticeDir, g_nativeLogPath, sizeof(g_noticeDir) - 1);
        char* slash = strrchr(g_noticeDir, '/');
        if (slash && slash != g_noticeDir) *slash = 0;
        else strncpy(g_noticeDir, fallback, sizeof(g_noticeDir) - 1);
    } else {
        strncpy(g_noticeDir, fallback, sizeof(g_noticeDir) - 1);
    }
    g_noticeDir[sizeof(g_noticeDir) - 1] = 0;
    g_noticeDirReady = true;
}

static void NoticeJoin(char* out, size_t cap, const char* name) {
    NoticeDir();
    snprintf(out, cap, "%s/%s", g_noticeDir, name);
}

static int NoticeOpenRead(const char* name) {
    char path[512];
    NoticeJoin(path, sizeof(path), name);
    // O_RDONLY
    return (int)syscall(56 /*openat*/, -100 /*AT_FDCWD*/, path, 0, 0);
}

static std::string NoticeRead(const char* name, size_t cap) {
    int fd = NoticeOpenRead(name);
    if (fd < 0) return std::string();
    std::string out;
    char buf[1024];
    while (out.size() < cap) {
        long n = (long)syscall(63 /*read*/, fd, buf, sizeof(buf));
        if (n <= 0) break;
        out.append(buf, (size_t)n);
    }
    syscall(57 /*close*/, fd);
    if (out.size() > cap) out.resize(cap);
    return out;
}

static void NoticeWrite(const char* name, const std::string& s) {
    char path[512];
    NoticeJoin(path, sizeof(path), name);
    int fd = (int)syscall(56, -100, path, 0x241 /*O_WRONLY|O_CREAT|O_TRUNC*/, 0644);
    if (fd < 0) return;
    if (!s.empty()) syscall(64 /*write*/, fd, s.data(), s.size());
    syscall(57, fd);
}

static std::string NoticeNormalize(std::string s) {
    // \r\n → \n，单个 \r → \n
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '\r') {
            out.push_back('\n');
            if (i + 1 < s.size() && s[i + 1] == '\n') i++;
        } else {
            out.push_back(c);
        }
    }
    while (!out.empty() && (out[out.size() - 1] == '\n' || out[out.size() - 1] == ' ')) out.resize(out.size() - 1);
    while (!out.empty() && (out[0] == '\n' || out[0] == ' ')) out.erase(0, 1);
    if (out.size() > 8000) out.resize(8000);
    return out;
}

static void NoticeLoadAckOnce() {
    if (g_noticeAckLoaded) return;
    g_noticeAckLoaded = true;
    std::string a = NoticeRead(OBFUSCATE("azusa_notice_ack.txt"), 64);
    g_noticeAckHash = a;
}

static void DrawNoticeGate();   // 前置声明

// ---- 公告文本来源 ----
// 1. 远程（Java RemoteNotice 拉下来后调 setRemoteNotice 写缓存）
// 2. 本地缓存 azusa_notice_cache.txt（离线也能弹上一次的内容）
// 3. 内置兜底文本（从没过网也不至于卡死，确认一次后不会再弹）
// 项目主页（请替换为自己的仓库地址）
static const char* AZUSA_PROJECT_URL =
    "https://github.com/WOOUMJ/AzusaBA";

const char* NOTICE_BUILTIN =
    "欢迎使用 Azusa\n"
    "\n"
    "· 本项目仅供学习研究，请勿倒卖\n"
    "· 战斗类功能服务器会校验，风险自负\n"
    "\n"
    "详细说明见面板内「公告」页。\n";

static std::string NoticeHashHex(const std::string& s) {
    char b[32];
    snprintf(b, sizeof(b), "%016llx", NoticeHash(s));
    return std::string(b);
}

// 渲染线程用的公告正文快照（加锁拷贝，避免与拉取线程竞争）
static std::string NoticeBodySnapshot() {
    std::lock_guard<std::mutex> lk(g_noticeMx);
    return g_noticeText;
}

// 公告页底部展示的 URL（直接读 Java 侧同一个配置文件）
// 配置文件格式：
//   第 1 行 = 公告地址（https）
//   第 2 行（可选）= always / once
//        always = 每次打开面板都弹
//        once   = 只在正文变化后弹一次（默认）
// 这个函数会在渲染循环里每帧被调用，所以加 2 秒缓存，别每秒开 60 次文件。
static char        g_cfgCache[512] = {0};
static long long   g_cfgCacheAt = 0;
static bool        g_cfgLoaded = false;

static void NoticeCfgReload() {
    long long now = NowMs();
    if (g_cfgLoaded && now - g_cfgCacheAt < 2000) return;
    std::string u = NoticeRead(OBFUSCATE("azusa_notice_url.txt"), 512);
    size_t i = 0;
    // 统一换行
    std::string n;
    n.reserve(u.size());
    for (; i < u.size(); i++) {
        if (u[i] == '\r') {
            n.push_back('\n');
            if (i + 1 < u.size() && u[i + 1] == '\n') i++;
        } else {
            n.push_back(u[i]);
        }
    }
    strncpy(g_cfgCache, n.c_str(), sizeof(g_cfgCache) - 1);
    g_cfgCache[sizeof(g_cfgCache) - 1] = 0;
    g_cfgCacheAt = now;
    g_cfgLoaded = true;
}

// 第 idx 条有效行（跳过空行和 # 注释）
static std::string NoticeCfgLine(int idx) {
    NoticeCfgReload();
    const char* u = g_cfgCache;
    int line = 0;
    const char* p = u;
    while (true) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        std::string cur(p, len);
        while (!cur.empty() && (cur[cur.size() - 1] == ' ' || cur[cur.size() - 1] == '\t')) cur.resize(cur.size() - 1);
        while (!cur.empty() && (cur[0] == ' ' || cur[0] == '\t')) cur.erase(0, 1);
        // 注释和空行都不算"有效行"
        if (!cur.empty() && cur[0] != '#') {
            if (line == idx) return cur;
            line++;
        }
        if (!nl) break;
        p = nl + 1;
    }
    return std::string();
}

static bool NoticeAlwaysShow() {
    std::string m = NoticeCfgLine(1);
    return m == "always";
}

static std::string RemoteNoticeUrlCache() {
    std::string u = NoticeCfgLine(0);
    if (u.empty()) return "(未配置，用内置文案)";
    return u;
}

// 重新判定闸门：正文指纹 != 已确认指纹 → 拦
static void NoticeEvaluate() {
    NoticeLoadAckOnce();
    std::string cached = NoticeNormalize(NoticeRead(OBFUSCATE("azusa_notice_cache.txt"), 8192));
    if (cached.empty()) cached = NOTICE_BUILTIN;
    std::string ack;
    {
        std::lock_guard<std::mutex> lk(g_noticeMx);
        g_noticeText = cached;
        ack = g_noticeAckHash;
    }
    // always 模式：每次打开面板都拦；默认模式：正文变了才拦
    g_noticeGateOn = NoticeAlwaysShow() || (NoticeHashHex(cached) != ack);
}

static void NoticeOnOpen() {
    NoticeEvaluate();
    // 打开面板顺手拉一次远程（Java 侧有 60 秒节流）
    NoticeStartFetch(false);
    // 顺手拉一次远程背景图（Java 侧有 60 秒节流）
    StartBgFetch(false);
}

static long long NowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

// 调 Java 侧拉一次公告；force=true 忽略节流
static void NoticeStartFetch(bool force) {
    if (!g_vm || !g_bridge || !g_mNoticeRefresh) {
        g_noticePending = false;
        return;
    }
    // 外部配置文件为空时用内置默认地址（RemoteNotice.DEFAULT_URL），
    // 不再直接放弃 —— 这样开箱即用，无需手动写 azusa_notice_url.txt。
    (void)0;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    if (env) {
        g_noticePending = true;
        g_noticePendingAt = NowMs();
        env->CallVoidMethod(g_bridge, g_mNoticeRefresh, (jboolean)(force ? JNI_TRUE : JNI_FALSE));
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (attached) g_vm->DetachCurrentThread();
}

static bool NoticePendingNow() {
    if (!g_noticePending) return false;
    // 8 秒没等到回包就当作失败，别让"检查更新…"一直挂着
    if (NowMs() - g_noticePendingAt > 8000) {
        g_noticePending = false;
        return false;
    }
    return true;
}

// 调 Java 侧拉一次背景图（复用公告的 Bridge 回调通道）
static void StartBgFetch(bool force) {
    if (!g_vm || !g_bridge || !g_mBgRefresh) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    if (env) {
        env->CallVoidMethod(g_bridge, g_mBgRefresh, (jboolean)(force ? JNI_TRUE : JNI_FALSE));
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (attached) g_vm->DetachCurrentThread();
}

// 调 Java 侧用系统浏览器打开链接（立即更新跳官网）
static void OpenUrlInBrowser(const char* url) {
    if (!g_vm || !g_bridge || !g_mOpenUrl || !url || !url[0]) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    if (env) {
        jstring jurl = env->NewStringUTF(url);
        if (jurl) {
            env->CallVoidMethod(g_bridge, g_mOpenUrl, jurl);
            if (env->ExceptionCheck()) env->ExceptionClear();
            env->DeleteLocalRef(jurl);
        }
    }
    if (attached) g_vm->DetachCurrentThread();
}

// ==================== 缩窗消散特效 ====================
// 点击红绿灯缩窗时，窗口边缘迸出粒子向外飞散淡出，模拟"消散"
struct MiniParticle {
    ImVec2 pos, vel;
    float life, maxLife;
    ImU32 col;
    float radius;
};
static std::vector<MiniParticle> g_miniParticles;
static const int   kMiniParticleMax = 260;
static const float kMiniParticleLife = 0.80f;

static void SpawnMiniParticles(const ImVec2& winMin, const ImVec2& winMax) {
    // 沿窗口四边均匀取点，速度朝窗口外
    const float w = winMax.x - winMin.x;
    const float h = winMax.y - winMin.y;
    const int per = 22;   // 每条边 22 个（缩窗消散更明显）
    for (int i = 0; i < per; i++) {
        float t = (float)i / (float)(per - 1);
        // 顶边：向上飞
        g_miniParticles.push_back({
            ImVec2(winMin.x + w * t, winMin.y),
            ImVec2(0, -120.0f - (float)(rand() % 120)),
            kMiniParticleLife, kMiniParticleLife,
            IM_COL32(255, 214, 140, 220), 3.0f + (float)(rand() % 40) / 20.0f
        });
        // 底边：向下飞
        g_miniParticles.push_back({
            ImVec2(winMin.x + w * t, winMax.y),
            ImVec2(0, 120.0f + (float)(rand() % 120)),
            kMiniParticleLife, kMiniParticleLife,
            IM_COL32(255, 214, 140, 220), 3.0f + (float)(rand() % 40) / 20.0f
        });
        // 左边：向左飞
        g_miniParticles.push_back({
            ImVec2(winMin.x, winMin.y + h * t),
            ImVec2(-120.0f - (float)(rand() % 120), 0),
            kMiniParticleLife, kMiniParticleLife,
            IM_COL32(255, 214, 140, 220), 3.0f + (float)(rand() % 40) / 20.0f
        });
        // 右边：向右飞
        g_miniParticles.push_back({
            ImVec2(winMax.x, winMin.y + h * t),
            ImVec2(120.0f + (float)(rand() % 120), 0),
            kMiniParticleLife, kMiniParticleLife,
            IM_COL32(255, 214, 140, 220), 3.0f + (float)(rand() % 40) / 20.0f
        });
    }
    // 上限保护：太多就丢最老的
    while ((int)g_miniParticles.size() > kMiniParticleMax) {
        g_miniParticles.erase(g_miniParticles.begin());
    }
}

static void UpdateMiniParticles(float dt) {
    if (g_miniParticles.empty()) return;
    for (size_t i = 0; i < g_miniParticles.size();) {
        MiniParticle& p = g_miniParticles[i];
        p.life -= dt;
        if (p.life <= 0.0f) {
            p = g_miniParticles.back();
            g_miniParticles.pop_back();
            continue;
        }
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        // 速度轻微衰减，更像"散开后被空气拖住"
        p.vel.x *= (1.0f - 1.2f * dt);
        p.vel.y *= (1.0f - 1.2f * dt);
        i++;
    }
}

static void DrawMiniParticles(ImDrawList* dl) {
    if (g_miniParticles.empty()) return;
    for (size_t i = 0; i < g_miniParticles.size(); i++) {
        const MiniParticle& p = g_miniParticles[i];
        float a = p.life / p.maxLife;
        if (a <= 0.0f) continue;
        ImU32 col = p.col & 0x00FFFFFF;
        col |= ((ImU32)(a * 220.0f)) << 24;
        dl->AddCircleFilled(p.pos, p.radius * (0.5f + 0.5f * a), col, 24);
    }
}

// ==================== 天气特效：雨 / 雪 ====================
// 独立于缩窗粒子；开着对应开关就在整个游戏画面上飘雨/飘雪。
// 雨：细长斜线，快；雪：白色小圆，慢速摇摆飘落。
struct WeatherDrop {
    float x, y;        // 位置
    float len;         // 长度（雨）
    float speed;       // 下落速度
    float drift;       // 水平漂移基准（雪）
    float phase;       // 摇摆相位（雪）
    float radius;      // 半径（雪）
};
static std::vector<WeatherDrop> g_rainDrops, g_snowDrops;
static const int kRainMax = 180;
static const int kSnowMax = 140;

static void EnsureRain(int count) {
    while ((int)g_rainDrops.size() < count) {
        g_rainDrops.push_back({
            (float)(rand() % (glWidth + 200)) - 100.0f,
            (float)(rand() % glHeight),
            14.0f + (float)(rand() % 18),
            900.0f + (float)(rand() % 500),
            0, 0, 2.0f
        });
    }
    if ((int)g_rainDrops.size() > count) g_rainDrops.resize(count);
}
static void EnsureSnow(int count) {
    while ((int)g_snowDrops.size() < count) {
        g_snowDrops.push_back({
            (float)(rand() % (glWidth + 200)) - 100.0f,
            (float)(rand() % glHeight),
            0,
            60.0f + (float)(rand() % 80),
            0.0f, (float)(rand() % 1000) / 100.0f,
            3.0f + (float)(rand() % 40) / 20.0f
        });
    }
    if ((int)g_snowDrops.size() > count) g_snowDrops.resize(count);
}
static void UpdateWeather(float dt) {
    if (Config.ui.enableRain) EnsureRain(kRainMax);
    else if (!g_rainDrops.empty()) g_rainDrops.clear();
    if (Config.ui.enableSnow) EnsureSnow(kSnowMax);
    else if (!g_snowDrops.empty()) g_snowDrops.clear();

    for (size_t i = 0; i < g_rainDrops.size(); i++) {
        WeatherDrop& r = g_rainDrops[i];
        r.y += r.speed * dt;
        r.x -= r.speed * 0.28f * dt;   // 斜向
        if (r.y > glHeight + 40) {
            r.y = -30.0f;
            r.x = (float)(rand() % (glWidth + 120)) - 60.0f;
        }
    }
    for (size_t i = 0; i < g_snowDrops.size(); i++) {
        WeatherDrop& s = g_snowDrops[i];
        s.phase += dt * 2.2f;
        s.x = s.x + sinf(s.phase) * 18.0f * dt;
        s.y += s.speed * dt;
        if (s.y > glHeight + 30) {
            s.y = -20.0f;
            s.x = (float)(rand() % (glWidth + 120)) - 60.0f;
        }
    }
}
static void DrawWeather(ImDrawList* dl) {
    if (Config.ui.enableRain) {
        for (size_t i = 0; i < g_rainDrops.size(); i++) {
            const WeatherDrop& r = g_rainDrops[i];
            ImU32 col = IM_COL32(180, 205, 255, 110);
            dl->AddLine(ImVec2(r.x, r.y), ImVec2(r.x - r.len * 0.28f, r.y + r.len), col, 1.6f);
        }
    }
    if (Config.ui.enableSnow) {
        for (size_t i = 0; i < g_snowDrops.size(); i++) {
            const WeatherDrop& s = g_snowDrops[i];
            dl->AddCircleFilled(ImVec2(s.x, s.y), s.radius, IM_COL32(255, 255, 255, 200), 16);
        }
    }
}

static void DrawMainWindow() {
    float dt = ImGui::GetIO().DeltaTime;
    float time = (float)ImGui::GetTime();

    // 线性推进翻页动画：每帧加 dt/时长，到 1 停住（不缓动，严格线性）
    if (g_pageAnim < 1.0f) {
        g_pageAnim += dt / kPageAnimDur;
        if (g_pageAnim > 1.0f) g_pageAnim = 1.0f;
    }

    // 首次进入：记录完整窗口默认位置
    if (g_island.userX < 0) {
        g_island.userX = glWidth * 0.04f;
        g_island.userY = glHeight * 0.09f;
        g_island.userW = glWidth * 0.92f;
        g_island.userH = glHeight * 0.74f;
        g_island.curX = g_island.userX;
        g_island.curY = g_island.userY;
        g_island.curW = g_island.userW;
        g_island.curH = g_island.userH;
    }

    // 灵动岛动画驱动窗口位置/尺寸（SetNextWindowPos/Size 必须在 Begin 前）
    Island_UpdateTarget(g_island, (float)glWidth, (float)glHeight, dt);

    const float pad = 22.0f;
    ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
                                ImGuiWindowFlags_NoCollapse;
    if (g_island.state == STATE_MINIMIZED || g_island.transitioning) {
        winFlags |= ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,
                        g_island.state == STATE_MINIMIZED ? 24.0f : 26.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    int bgColorPushed = 1;
    if (g_island.state == STATE_MINIMIZED) {
        // 迷你胶囊：半透明深色底 + 白描边
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.05f, 0.10f, 0.72f));
        bgColorPushed = 2;
    }

    if (ImGui::Begin("##azusa_main", nullptr, winFlags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();

        // 最小化状态：只画灵动岛胶囊 + 跑马灯，不画内容
        if (g_island.state == STATE_MINIMIZED) {
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // ---- 缩小过程中的「逐渐消散」----
            // 之前 state 一变成 MINIMIZED 就直接不画内容了，面板是瞬间消失、
            // 只剩粒子，观感很生硬。这里在收缩过渡期继续把内容画出来，
            // 用 contentAlpha 线性淡出 + 窗口自身在缩小（自然裁切），
            // 视觉上就是面板一边缩一边化开消失。
            const bool dissolving = g_island.transitioning
                                    && g_island.contentAlpha > 0.02f
                                    && ws.x > 210.0f;
            if (dissolving) {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_island.contentAlpha);
                float dw = ws.x, dh = ws.y;
                // 内容区缩略重绘（简化版：铺一层背景 + 标题，够表现"在化开"）
                dl->AddRectFilled(wp, ImVec2(wp.x + dw, wp.y + dh),
                                  IM_COL32(255, 255, 255,
                                           (int)(200.0f * g_island.contentAlpha)), 24.0f);
                dl->AddRectFilled(wp, ImVec2(wp.x + dw * 0.34f, wp.y + dh),
                                  IM_COL32(240, 242, 247,
                                           (int)(230.0f * g_island.contentAlpha)), 24.0f);
                ImGui::PopStyleVar();
            }

            bool expand = Island_DrawMiniBar(dl, wp, ws, g_islandText, time);
            if (expand) {
                g_island.curX = wp.x; g_island.curY = wp.y;
                g_island.curW = ws.x; g_island.curH = ws.y;
                g_island.state = STATE_FULL;
                g_island.transitioning = true;
                g_minimized = false;   // 触摸矩形跟随完整面板
            }
            ImGui::End();
            ImGui::PopStyleColor(bgColorPushed);
            ImGui::PopStyleVar(3);
            return;
        }

        // 动画过渡中：内容淡入
        // 注意：必须把「是否 push」记进局部变量，Pop 时用同一个值。
        // 直接用 g_island.transitioning 判断两次是错的：绘制过程中
        // 点 ❌/红绿灯会把 transitioning 置 true，于是 push 被跳过、
        // 后面的 Pop 却执行了 → ImGui 断言 "Size > 0" failed → 直接 SIGABRT 崩游戏。
        const bool alphaPushed = g_island.transitioning;
        if (alphaPushed) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_island.contentAlpha);
        }

        const float w = ws.x;
        const float h = ws.y;
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // 背景（雾面）
        g_bgDrawValid = false;
        DrawBackgroundImage(wp, ImVec2(wp.x + w, wp.y + h), 26.0f);

        // ========== 左右分栏（参考图：浅灰边栏 + 白色内容） ==========
        float sidebarW = w * 0.34f;
        if (sidebarW < 300.0f) sidebarW = 300.0f;
        float gap = 10.0f;
        float contentX = sidebarW + gap;
        float contentW = w - contentX;
        if (contentW < 40.0f) contentW = 40.0f;

        // 左栏
        dl->AddRectFilled(ImVec2(wp.x, wp.y), ImVec2(wp.x + sidebarW, wp.y + h),
                          COL_SIDEBAR, 26.0f);
        // 右栏
        dl->AddRectFilled(ImVec2(wp.x + contentX, wp.y), ImVec2(wp.x + w, wp.y + h),
                          COL_CARD, 26.0f);

        // 右下角贴透明抠图人物（垫底装饰，放大 2 倍：0.34→0.68 宽，上限 220→440；
        // 半透明不挡文字，但放大后更靠角落，alpha 降到 175 避免盖住内容太死）
        if (g_charTex) {
            float chW = contentW * 0.68f;
            if (chW > 440.0f) chW = 440.0f;
            float chH = chW * ((float)ui_char_h / (float)ui_char_w);
            ImVec2 cMin(wp.x + contentX + contentW - chW - 16.0f,
                        wp.y + h - chH - 14.0f);
            dl->AddImage(g_charTex, cMin, ImVec2(cMin.x + chW, cMin.y + chH),
                         ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 175));
        }

        // 红绿灯三点：点击任意圆点 → 缩小悬浮窗
        bool wantShrink = false;
        if (Island_DrawTrafficLights(wp)) {
            wantShrink = true;
        }
        // 右上角 ：同样缩小成灵动岛 + 逐渐消散
        if (Island_DrawCloseButton(wp, w)) {
            wantShrink = true;
        }
        if (wantShrink) {
            LOGI("点击缩小按钮：面板缩为灵动岛（消散动画）");
            SpawnMiniParticles(wp, ImVec2(wp.x + w, wp.y + h));
            g_island.curX = wp.x; g_island.curY = wp.y;
            g_island.curW = ws.x; g_island.curH = ws.y;
            g_island.userX = wp.x; g_island.userY = wp.y;
            g_island.userW = ws.x; g_island.userH = ws.y;
            g_island.state = STATE_MINIMIZED;
            g_island.transitioning = true;
            g_minimized = true;   // 触摸矩形跟随胶囊
        }

        // ===== 左栏：头像 + 名字 + 状态 + 导航 =====
        float avSize = sidebarW * 0.34f;
        if (avSize > 148.0f) avSize = 148.0f;
        if (avSize < 80.0f) avSize = 80.0f;
        float avX = wp.x + (sidebarW - avSize) * 0.5f;
        float avY = wp.y + 62.0f;
        if (g_avatarTex) {
            dl->AddImage(g_avatarTex, ImVec2(avX, avY), ImVec2(avX + avSize, avY + avSize),
                         ImVec2(0, 0), ImVec2(1, 1), COL_WHITE);
        } else {
            dl->AddCircleFilled(ImVec2(avX + avSize * 0.5f, avY + avSize * 0.5f),
                                avSize * 0.5f, IM_COL32(230, 230, 235, 255));
        }
        dl->AddCircle(ImVec2(avX + avSize * 0.5f, avY + avSize * 0.5f),
                      avSize * 0.5f, IM_COL32(255, 255, 255, 220), 0, 3.0f);

        float nameY = avY + avSize + 14.0f;
        ImVec2 ts = ImGui::CalcTextSize("AzusaBA");
        dl->AddText(ImVec2(wp.x + (sidebarW - ts.x) * 0.5f, nameY), COL_TEXT, "AzusaBA");
        const char* sub = "AzusaBA辅助";
        ts = ImGui::CalcTextSize(sub);
        dl->AddText(ImVec2(wp.x + (sidebarW - ts.x) * 0.5f, nameY + 30.0f), COL_TEXT_DIM, sub);

        float sepY = nameY + 30.0f + 26.0f;
        dl->AddLine(ImVec2(wp.x + 26.0f, sepY), ImVec2(wp.x + sidebarW - 26.0f, sepY),
                    IM_COL32(0, 0, 0, 24), 2.0f);

        // 状态区
        float stY = sepY + 18.0f;
        float rowH = 40.0f;
        dl->AddCircleFilled(ImVec2(wp.x + 36.0f, stY + 12.0f), 7.0f, COL_DOT_GREEN);
        ts = ImGui::CalcTextSize("运行状态");
        dl->AddText(ImVec2(wp.x + 54.0f, stY), COL_TEXT_DIM, "运行状态");
        ts = ImGui::CalcTextSize("正常");
        dl->AddText(ImVec2(wp.x + sidebarW - 30.0f - ts.x, stY), COL_TEXT, "正常");
        stY += rowH;
        dl->AddCircleFilled(ImVec2(wp.x + 36.0f, stY + 12.0f), 7.0f, COL_BRAND);
        ts = ImGui::CalcTextSize("组件版本");
        dl->AddText(ImVec2(wp.x + 54.0f, stY), COL_TEXT_DIM, "组件版本");
        ts = ImGui::CalcTextSize(AZUSA_VERSION);
        dl->AddText(ImVec2(wp.x + sidebarW - 30.0f - ts.x, stY), COL_TEXT, AZUSA_VERSION);

        // 导航（瞄准分区已删除：0主页/1主要/2设置/3公告）
        float navY = stY + rowH + 22.0f;
        struct NavDef { const char* label; int page; };
        static const NavDef navs[] = {
            {"主页声明", 0}, {"主要功能", 1},
            {"程序设置", 2}, {"更新公告", 3}
        };
        float itemH = 88.0f;
        float itemGap = 12.0f;
        float itemX = wp.x + 20.0f;
        float itemW = sidebarW - 40.0f;
        for (int i = 0; i < 4; i++) {
            ImGui::SetCursorScreenPos(ImVec2(itemX, navY + i * (itemH + itemGap)));
            DrawSideNavItem(navs[i].label, navs[i].page, ImVec2(itemW, itemH));
        }

        // ===== 右栏内容区 =====
        ImGui::SetCursorScreenPos(ImVec2(wp.x + contentX + 22.0f, wp.y + 20.0f));
        ImGui::BeginChild("##page", ImVec2(contentW - 44.0f, h - 40.0f), false);
        if (g_page < 0) g_page = 0;
        if (g_page > 3) g_page = 3;   // ，旧 g_page==2 落到设置页

        // ---- 线性翻页动画：内容从右往左匀速滑入 + 淡入 ----
        // g_pageAnim: 0 → 1 线性推进
        float tNow = g_pageAnim;
        if (tNow < 0.0f) tNow = 0.0f;
        if (tNow > 1.0f) tNow = 1.0f;
        const float slidePx = 54.0f;                     // 起始偏移
        const float offX = (1.0f - tNow) * slidePx;      // 线性归位
        const bool animating = tNow < 0.999f;

        if (animating) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, tNow);   // 线性淡入
            ImGui::Indent(offX);                              // 线性滑入
        }

        if (g_page == 0) DrawHomePage();
        else if (g_page == 1) DrawMainFeaturePage();
        else if (g_page == 2) DrawSettingsPage();
        else DrawNoticePage();

        if (animating) {
            ImGui::Unindent(offX);
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();

        // 动画过渡中弹回 Alpha（用 push 时的同一个标志，保证配对）
        if (alphaPushed) {
            ImGui::PopStyleVar();
        }

        // 完整模式稳态：记录用户拖拽/大小后的位置（供最小化动画起点）
        if (g_island.state == STATE_FULL && !g_island.transitioning) {
            g_island.userX = wp.x;
            g_island.userY = wp.y;
            g_island.userW = ws.x;
            g_island.userH = ws.y;
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(bgColorPushed);
    ImGui::PopStyleVar(3);
}

// ---- 角色 ID 列表弹窗：点击选中 → 确定返回 ----
static void DrawIdListPopup() {
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2((float)glWidth, (float)glHeight), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.62f));
    ImGui::Begin("##idlist_popup", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoSavedSettings);

    const float w = glWidth * 0.86f;
    const float h = glHeight * 0.74f;
    ImGui::SetCursorPos(ImVec2((glWidth - w) * 0.5f, (glHeight - h) * 0.5f));
    ImGui::BeginChild("##idlist_card", ImVec2(w, h), true);
    {
        ImGui::Dummy(ImVec2(0, 12));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
        ImGui::Text("  选择角色（点击一行选中）");
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 8));

        // 选中项（本地暂存，点「确定」才写回 Config）
        static long long s_pick = 0;
        if (s_pick <= 0) s_pick = Config.memoryLobby.characterId;
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
        ImGui::Text("  当前选中：%lld", s_pick);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 8));

        ImGui::BeginChild("##idlist_body", ImVec2(0, h - 190.0f), false);
        {
            struct E { long long id; const char* name; };
            static const E kList[] = {
                {19900000, "阿罗娜"}, {19900001, "凛"}, {19900002, "桃可"},
                {19900003, "空"}, {19900004, "步"}, {19900005, "葵"},
                {19900006, "普拉娜"}, {190001724LL, "空 / 天使24"},
                // 常用学生
                {10000, "爱露"}, {10001, "艾米"}, {10002, "晴奈"}, {10003, "日富美"},
                {10004, "日奈"}, {10005, "星野"}, {10006, "伊织"}, {10007, "真纪"},
                {10009, "泉"}, {10010, "白子"}, {10015, "爱丽丝"}, {10019, "白洲梓"},
                {10020, "小春"}, {10021, "白洲梓（泳装）"}, {10022, "日奈（泳装）"},
                {10026, "妮露（邦妮）"}, {10033, "若藻"}, {10038, "宫子"},
                {10045, "星野（泳装）"}, {10052, "诺亚"}, {10059, "圣园未花"},
                {10110, "圣娅"}, {10134, "爱丽丝（临战）"}, {10150, "琴音"},
                {13010, "优香"}, {16001, "明日奈"}, {20000, "响"}, {20008, "亚子"},
                {20039, "妃咲"}, {20041, "莉音"}, {20054, "日鞠（临战）"},
                {23000, "爱理"}, {26000, "千夏"},
            };
            const int n = (int)(sizeof(kList) / sizeof(kList[0]));
            for (int i = 0; i < n; i++) {
                char label[128];
                snprintf(label, sizeof(label), "%lld  %s", kList[i].id, kList[i].name);
                if (ImGui::Selectable(label, s_pick == kList[i].id)) {
                    s_pick = kList[i].id;
                    char b[16];
                    snprintf(b, sizeof(b), "%lld", s_pick);
                    snprintf(g_idBuf, sizeof(g_idBuf), "%s", b);   // 同步到键盘缓冲
                }
            }
        }
        ImGui::EndChild();

        ImGui::Dummy(ImVec2(0, 8));
        const float innerW = w - 48.0f;
        const float gapX = 16.0f;
        const float halfW = (innerW - gapX) * 0.5f;

        if (GlassButton("返回", ImVec2(halfW, 84), 0, 16.0f)) {
            g_showIdList = false;   // 只关闭，不写回
        }
        ImGui::SameLine(0, gapX);
        if (GlassButton("确定", ImVec2(halfW, 84), COL_ACCENT, 16.0f)) {
            if (s_pick > 0) {
                Config.memoryLobby.characterId = s_pick;
                Config.memoryLobby.globalReplace = true;
                char b[16];
                snprintf(b, sizeof(b), "%lld", s_pick);
                snprintf(g_idBuf, sizeof(g_idBuf), "%s", b);
                LOGI("ID 列表选中并确认: %lld（已开启全局替换）", s_pick);
            }
            g_showIdList = false;
        }
    }
    ImGui::EndChild();

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// ---- 公告弹窗：拦在面板之前，确认才放行 ----
static void DrawNoticeGate() {
    // 快照一份，避免拉取线程在渲染过程中改 string 导致崩溃
    std::string body;
    {
        std::lock_guard<std::mutex> lk(g_noticeMx);
        body = g_noticeText;
    }

    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2((float)glWidth, (float)glHeight), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.55f));
    ImGui::Begin("##notice_gate", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoSavedSettings);

    const float w = glWidth * 0.84f;
    const float h = glHeight * 0.62f;
    ImGui::SetCursorPos(ImVec2((glWidth - w) * 0.5f, (glHeight - h) * 0.5f));
    ImGui::BeginChild("##notice_card", ImVec2(w, h), true);
    {
        ImGui::Dummy(ImVec2(0, 14));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_BRAND));
        ImGui::Text("  公告");
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 10));

        ImGui::BeginChild("##notice_body", ImVec2(0, h - 190.0f), false);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT));
        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x - 12.0f);
        ImGui::TextUnformatted(body.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::EndChild();

        if (NoticePendingNow()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
            ImGui::Text("  正在检查更新…");
            ImGui::PopStyleColor();
        } else {
            ImGui::Dummy(ImVec2(0, 6));
        }

        ImGui::Dummy(ImVec2(0, 6));

        // ---- 两个毛玻璃按钮：加群 / 确定 ----
        const float btnH = 92.0f;
        const float gapX = 16.0f;
        const float innerW = w - 48.0f;
        const float halfW = (innerW - gapX) * 0.5f;

        // 加群：跳转项目主页（用系统浏览器打开）
        if (GlassButton("加群", ImVec2(halfW, btnH), COL_BRAND, 18.0f)) {
            OpenUrlInBrowser(AZUSA_PROJECT_URL);
            LOGI("公告页点了加群");
        }
        ImGui::SameLine(0.0f, gapX);
        // 确定：记指纹并放行
        if (GlassButton("确定", ImVec2(halfW, btnH), COL_ACCENT, 18.0f)) {
            std::string h = NoticeHashHex(body);
            {
                std::lock_guard<std::mutex> lk(g_noticeMx);
                g_noticeAckHash = h;
            }
            NoticeWrite("azusa_notice_ack.txt", h);
            g_noticeGateOn = false;
            LOGI("公告已确认 %s", h.c_str());
        }
    }
    ImGui::EndChild();

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// ==================== 渲染 ====================
// 渲染线程是全局共用的（GLThread），这里任何一步失败都只能"不画"，
// 绝不能把异常/空指针抛给游戏 → 所以每一步都做显式校验。
static bool g_renderReady = false;

static void ApplyPendingBg();   // 前置声明（定义在 setRemoteBg 实现处）

void RenderOverlay()
{
    if (!g_Initialized) return;
    if (!g_renderReady) return;          // 字体/纹理没准备好就不画
    if (glWidth < 16 || glHeight < 16) return;


    // 灵动岛文字跟随 APP 里选的运行模式（只做一次）
    {
        static bool s_modeTextDone = false;
        if (!s_modeTextDone) {
            s_modeTextDone = true;
            ModeLoad();
            snprintf(g_islandText, sizeof(g_islandText), "%s",
                     g_runMode == 1 ? "AzusaBA辅助 · PC端" : "AzusaBA辅助 · 手机端");
        }
    }

    EnsureTextures();
    // 背景纹理变了就重建模糊底图（按钮毛玻璃用）
    {
        static void* s_lastBlurSrc = nullptr;
        if (g_bgTex && s_lastBlurSrc != g_bgTex) {
            if (!g_bgSmallPix.empty()) BakeBlurFromSmall();
            s_lastBlurSrc = g_bgTex;
        }
    }
    ApplyPendingBg();   // 远程背景图到了就换（GL 线程内做）

    // 天气特效：雨/雪 常驻渲染（不受面板开关影响），画在游戏画面之上、面板之下
    UpdateWeather(ImGui::GetIO().DeltaTime);
    DrawWeather(ImGui::GetBackgroundDrawList());

    if (g_uiOpen || g_minimized) {
        // 消散特效每帧更新（不依赖窗口状态，缩窗动画期间也继续播）
        UpdateMiniParticles(ImGui::GetIO().DeltaTime);
        // 关键修复：只在面板打开时才构建角色列表。
        // 原来写在渲染循环里，会在 GLThread 上调用 CharacterData 的名字查询方法，
        // 而游戏初始化期间 CharacterData 内部字典还是 null → 访问 dic+0x10 → SIGSEGV。
        if ((g_needCharListUpdate || !g_charListReady) && g_memoryLobbyData && CharacterDataReady()) {
            g_needCharListUpdate = false;
            UpdateCharacterList();
        }
        // 公告闸门：正文变了就拦，确认过才放行（完整模式才弹，迷你模式不拦）
        if (g_showIdList && !g_minimized) DrawIdListPopup();
    if (g_noticeGateOn && !g_minimized) DrawNoticeGate();
        else DrawMainWindow();
        // 消散粒子画在最顶层，缩窗后依然可见
        DrawMiniParticles(ImGui::GetForegroundDrawList());
    } else if (g_showIcon) {
        DrawFloatingIcon();
    }
}

bool Android_LoadFont()
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->TexDesiredWidth = 4096;

    ImFontConfig font_cfg;
    font_cfg.FontDataOwnedByAtlas = false;
    font_cfg.OversampleH = 1;
    font_cfg.OversampleV = 1;

    static const ImWchar ranges[] = {
        0x0020, 0x00FF,
        0x2000, 0x206F,
        0x3000, 0x30FF,
        0x31F0, 0x31FF,
        0x4E00, 0x9FFF,
        0xFF00, 0xFFEF,
        0,
    };

    // 字体：25px 是原工程验证过的尺寸；38px 会让 2 万多个汉字字形的图集超出
    // GL_MAX_TEXTURE_SIZE，导致纹理创建失败甚至崩溃，所以保持 25。
    ImFont* font = io.Fonts->AddFontFromMemoryTTF((void*)Window_data, Window_size, 25.0f,
                                                  &font_cfg, ranges);
    if (font == NULL) return false;

    // 强制构建图集，确认尺寸在 GL 允许范围内
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    if (!pixels || w <= 0 || h <= 0) return false;

    GLint maxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    if (maxTex > 0 && (w > maxTex || h > maxTex)) {
        LOGE("font atlas %dx%d 超出 GL_MAX_TEXTURE_SIZE %d，放弃加载字体", w, h, (int)maxTex);
        io.Fonts->Clear();
        return false;
    }
    LOGD("font atlas %dx%d (max %d)", w, h, (int)maxTex);
    return true;
}

extern "C" JNIEXPORT void JNICALL init(JNIEnv* env, jclass cls)
{
    if (!g_vm && env) env->GetJavaVM(&g_vm);

    if (g_Initialized) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = NULL;
    ImGui::StyleColorsLight();
    ImGui_ImplAndroid_Init();
    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        LOGE("ImGui_ImplOpenGL3_Init 失败，UI 不可用");
        ImGui::DestroyContext();
        return;
    }
    ImGui::GetStyle().ScaleAllSizes(2.2f);
    ImGui::GetStyle().ItemSpacing = ImVec2(10, 12);
    // 字号整体调大 15%（渲染期缩放，不重建字体图集，规避 GL_MAX_TEXTURE_SIZE）
    io.FontGlobalScale = 1.15f;

    bool fontOk = Android_LoadFont();
    if (!fontOk) {
        LOGE("字体加载失败，UI 不可用（游戏不受影响）");
        // 仍然允许继续，只是没有中文；但为了不崩，这里直接不启用渲染
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplAndroid_Shutdown();
        ImGui::DestroyContext();
        return;
    }

    g_Initialized = true;
    g_renderReady = true;

    // 上下文准备好之后再启动注入线程（避免两边抢着初始化）
    pthread_t tid;
    pthread_create(&tid, nullptr, main_thread, nullptr);
}

extern "C" JNIEXPORT void JNICALL resize(JNIEnv* env, jclass clazz, jint width, jint height)
{
    glWidth = (int)width;
    glHeight = (int)height;
    glViewport(0, 0, width, height);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename = NULL;
    io.DisplaySize = ImVec2((float)width, (float)height);
}

extern "C" JNIEXPORT void JNICALL step(JNIEnv* env, jclass clazz)
{
    // 渲染线程与游戏共用；任何异常状态都直接跳过本帧，绝不把游戏带崩
    if (!g_Initialized || !g_renderReady) return;
    if (glWidth < 16 || glHeight < 16) return;

    // 字号设置即时生效：基准 1.15 × 用户百分比（50%~150%）
    {
        float pct = (float)Config.ui.fontScalePercent;
        if (pct < 50.0f) pct = 50.0f;
        if (pct > 150.0f) pct = 150.0f;
        ImGuiIO& io = ImGui::GetIO();
        float target = 1.15f * pct / 100.0f;
        if (fabsf(io.FontGlobalScale - target) > 0.001f) io.FontGlobalScale = target;
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(glWidth, glHeight);

    // ===== 补捕获：DOWN/UP 落在同一渲染帧内的快速点击 =====
    // ImGui 的 MouseClicked 是 NewFrame 里比较 MouseDown 前后值算的边沿，
    // 快速点击（模拟器/PC 上常见）在 NewFrame 时 MouseDown 已回 0 → 整次点击丢失。
    // 这里在 NewFrame 之前把它补回来，让本帧所有控件（红绿灯、按钮、导航）都能命中。
    static bool s_tapInjected = false;
    static bool s_tapPrevDown = false;
    {
        float tx = 0, ty = 0;
        if (TakeTap(&tx, &ty)) {
            ImGuiIO& tio = ImGui::GetIO();
            s_tapPrevDown = tio.MouseDown[0];   // 记下真实状态，画完要还原
            tio.MousePos = ImVec2(tx, ty);
            tio.MouseDown[0] = true;
            s_tapInjected = true;
        } else {
            s_tapInjected = false;
        }
    }

    ImGui::NewFrame();
    RenderOverlay();
    ImGui::Render();

    // 注入的按下状态用完即还原成真实值（不能直接置 false，
    // 否则用户真实按住时会被误判为已松开）
    if (s_tapInjected) {
        ImGui::GetIO().MouseDown[0] = s_tapPrevDown;
        s_tapInjected = false;
    }
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

extern "C" JNIEXPORT void JNICALL imgui_Shutdown(JNIEnv* env, jclass clazz)
{
    if (!g_Initialized) return;
    g_renderReady = false;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplAndroid_Shutdown();
    ImGui::DestroyContext();
    g_Initialized = false;
}

extern "C" JNIEXPORT void JNICALL MotionEventClick(JNIEnv* env, jclass clazz,
                                                   jboolean down, jfloat PosX, jfloat PosY)
{
    ImGuiIO& io = ImGui::GetIO();
    io.MouseDown[0] = down;
    io.MousePos = ImVec2(PosX, PosY);

    // 关键：记录「本帧发生过按下」。
    // ImGui 的 IsMouseClicked() 是靠 NewFrame 时比较 MouseDown 前后值算出来的边沿，
    // 如果一次点击的 DOWN 和 UP 落在同一个渲染帧里（PC/模拟器上点得快时会这样），
    // 到 NewFrame 时 MouseDown 已经是 0，IsMouseClicked 永远是 false ——
    // 表现就是「点了红绿灯没反应，面板缩不小」。
    // 这里自己埋一个 pending 标记，渲染时消费一次，保证任何速度的点击都不会丢。
    //
    // 严重 bug 修复：Java 侧把 ACTION_MOVE 也当成 down=true 传进来
    // （MainActivity 里写的是 action != ACTION_UP）。原来这里只看 down，
    // 结果手指一移动就每帧注入一次点击 → 按钮被反复触发
    // （实测日志里「目标角色 ID 设为 10000」刷了十几条）。
    // 现在只在 上抬→按下 的边沿置位一次。
    static bool s_prevDown = false;
    if (down && !s_prevDown) {
        g_tapPending = true;
        g_tapX = PosX;
        g_tapY = PosY;
        g_tapAt = TapNowMs();
    }
    s_prevDown = down;
}

extern "C" JNIEXPORT void JNICALL setLogPath(JNIEnv* env, jclass clazz, jstring path)
{
    g_nativeLogPath[0] = 0;
    if (!path) return;
    const char* p = env->GetStringUTFChars(path, nullptr);
    if (p) {
        strncpy(g_nativeLogPath, p, sizeof(g_nativeLogPath) - 1);
        g_nativeLogPath[sizeof(g_nativeLogPath) - 1] = 0;
        env->ReleaseStringUTFChars(path, p);
    }
    LOGI("native log path = %s", g_nativeLogPath);
}

extern "C" JNIEXPORT void JNICALL setBridge(JNIEnv* env, jclass clazz, jobject obj)
{
    // 兜底：如果 linker 没走 JNI_OnLoad，这里也能拿到 JavaVM
    if (!g_vm && env) env->GetJavaVM(&g_vm);

    if (g_bridge) {
        env->DeleteGlobalRef(g_bridge);
        g_bridge = nullptr;
    }
    g_mOnInjected = nullptr;
    g_mOnToggle = nullptr;
    if (!obj) return;

    g_bridge = env->NewGlobalRef(obj);
    if (!g_bridge) return;

    jclass c = env->GetObjectClass(g_bridge);
    if (!c) return;
    g_mOnInjected = env->GetMethodID(c, "onInjected", "(II)V");
    g_mOnToggle = env->GetMethodID(c, "onToggle", "(Z)V");
    g_mPostToMain = env->GetMethodID(c, "postToMain", "(I)V");
    g_mNoticeRefresh = env->GetMethodID(c, "refreshNotice", "(Z)V");
    g_mBgRefresh = env->GetMethodID(c, "refreshBg", "(Z)V");
    g_mOpenUrl = env->GetMethodID(c, "openUrl", "(Ljava/lang/String;)V");
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(c);
    LOGD("bridge bound: onInjected=%p onToggle=%p", (void*)g_mOnInjected, (void*)g_mOnToggle);

    // 如果 native 侧早就注完了但当时桥还没绑上，这里补发一次
    if (g_lastInjectOk >= 0 && g_mOnInjected) {
        env->CallVoidMethod(g_bridge, g_mOnInjected, (jint)g_lastInjectOk, (jint)g_lastInjectTotal);
        if (env->ExceptionCheck()) env->ExceptionClear();
        g_lastInjectOk = -1;
    }
}

extern "C" JNIEXPORT void JNICALL setRemoteNotice(JNIEnv* env, jclass clazz, jstring body){
    if (!body) return;
    const char* p = env->GetStringUTFChars(body, nullptr);
    if (!p) return;
    std::string s(p);
    env->ReleaseStringUTFChars(body, p);
    s = NoticeNormalize(s);
    if (s.empty()) {
        g_noticePending = false;
        return;
    }
    NoticeWrite(OBFUSCATE("azusa_notice_cache.txt"), s);
    {
        std::lock_guard<std::mutex> lk(g_noticeMx);
        g_noticeText = s;
    }
    g_noticePending = false;

    // 拉到新内容立刻重判：跟已确认指纹不同就重新拦一次。
    // 面板开着也要拦 —— 闸门是整屏覆盖，会直接盖住面板，
    // 保证"没确认过的新公告不给进面板"。确认指纹按当前显示的正文算，
    // 所以拦下来的那一次点确认后不会再弹。
    NoticeLoadAckOnce();
    std::string ack;
    {
        std::lock_guard<std::mutex> lk(g_noticeMx);
        ack = g_noticeAckHash;
    }
    g_noticeGateOn = (NoticeHashHex(s) != ack);
    LOGI("公告已更新 %zu 字节，闸门=%d", s.size(), (int)g_noticeGateOn);
}

// ---
// 这里直接在新纹理里拷贝，不阻塞渲染线程。
static std::mutex g_bgMx;
static int   g_newBgW = 0, g_newBgH = 0;
static bool  g_newBgReady = false;
static std::vector<unsigned char> g_newBgPixels;

extern "C" JNIEXPORT void JNICALL setRemoteBg(JNIEnv* env, jclass clazz,
                                              jint w, jint h, jbyteArray rgba){
    if (!rgba || w <= 0 || h <= 0) return;
    jsize len = env->GetArrayLength(rgba);
    if (len != (jsize)(w * h * 4)) return;
    jbyte* src = env->GetByteArrayElements(rgba, nullptr);
    if (!src) return;
    {
        std::lock_guard<std::mutex> lk(g_bgMx);
        g_newBgPixels.assign((unsigned char*)src, (unsigned char*)src + len);
        g_newBgW = (int)w;
        g_newBgH = (int)h;
        g_newBgReady = true;
    }
    env->ReleaseByteArrayElements(rgba, src, JNI_ABORT);
    LOGI("收到远程背景图 %dx%d", (int)w, (int)h);
}

// 渲染循环里调用：把新背景图应用到渲染状态（GL 操作必须在 GL 线程）
static void ApplyPendingBg() {
    if (!g_newBgReady) return;
    std::vector<unsigned char> px;
    int w = 0, h = 0;
    {
        std::lock_guard<std::mutex> lk(g_bgMx);
        px.swap(g_newBgPixels);
        w = g_newBgW; h = g_newBgH;
        g_newBgReady = false;
    }
    if (px.empty() || w <= 0 || h <= 0) return;
    void* tex = MakeTexture(px.data(), w, h);
    if (!tex) return;
    if (g_bgTex) {
        GLuint old = (GLuint)(uintptr_t)g_bgTex;
        glDeleteTextures(1, &old);
    }
    g_bgTex = tex;
    g_bgImgW = w;
    g_bgImgH = h;
    DownsampleToSmall(px.data(), w, h);   // 换图后模糊底图也要跟着换
    BakeBlurFromSmall();
    LOGI("背景图已应用 %dx%d（模糊底图已重建 %dx%d）", w, h, g_blurW, g_blurH);
}

extern "C" JNIEXPORT void JNICALL ToggleUI(JNIEnv* env, jclass clazz)
{
    KaiToggleUI();
}

extern "C" JNIEXPORT jboolean JNICALL IsUIOpen(JNIEnv* env, jclass clazz)
{
    return g_uiOpen ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL setRemoteNotice(JNIEnv* env, jclass clazz, jstring body);

// 由 Java Bridge.postToMain 在 UnityMain（Android 主线程）回调
extern "C" JNIEXPORT void JNICALL doAction(JNIEnv* env, jclass clazz, jint what)
{
    if (!g_vm && env) env->GetJavaVM(&g_vm);
    switch (what) {
        default:
            break;
    }
}

extern "C" JNIEXPORT jstring JNICALL getWindowRect(JNIEnv* env, jclass clazz)
{
    char result[256];
    // 全屏 → 胶囊 过渡期（transitioning && 曾经全屏）保持全屏触摸层：
    // 玩家缩窗的那次点击还没抬起（UP 通常 100~200ms 后），
    // 若此时触摸层已缩小，UP 会泄露给游戏 → 游戏收到孤立 UP → 误判点击 → 退出。
    // 过渡动画约几百 ms，足够吞掉这次点击的完整事件流。
    const bool shrinking = g_minimized && g_island.transitioning;
    if (g_uiOpen && !g_minimized && !shrinking) {
        // 完整面板打开：整屏接管触摸
        snprintf(result, sizeof(result), "0|0|%d|%d", glWidth, glHeight);
    } else if (shrinking) {
        // 缩窗过渡期：仍整屏吞触摸，等动画结束（下一轮询读到 transitioning=false）
        snprintf(result, sizeof(result), "0|0|%d|%d", glWidth, glHeight);
    } else if (g_minimized || (g_uiOpen && g_island.state == STATE_MINIMIZED)) {
        // 灵动岛迷你模式：只让胶囊区域接收触摸（展开/拖拽余量）
        const float pad = 26.0f;
        int x = (int)(g_island.curX - pad), y = (int)(g_island.curY - pad);
        int w = (int)(g_island.curW + pad * 2), h = (int)(g_island.curH + pad * 2);
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > glWidth) w = glWidth - x;
        if (y + h > glHeight) h = glHeight - y;
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        snprintf(result, sizeof(result), "%d|%d|%d|%d", x, y, w, h);
    } else if (g_showIcon) {
        // 图标模式：只让图标附近区域接收触摸（留一点拖拽余量）
        const float pad = 30.0f;
        int x = (int)(g_iconPos.x - pad), y = (int)(g_iconPos.y - pad);
        int w = (int)(ICON_SIZE + pad * 2), h = (int)(ICON_SIZE + pad * 2);
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > glWidth) w = glWidth - x;
        if (y + h > glHeight) h = glHeight - y;
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        snprintf(result, sizeof(result), "%d|%d|%d|%d", x, y, w, h);
    } else {
        // 完全隐藏：触摸层尺寸 0，所有触摸透传给游戏
        snprintf(result, sizeof(result), "0|0|0|0");
    }
    return env->NewStringUTF(result);
}

int register_GLES3JNIView(JNIEnv* env)
{
    jclass clazz = env->FindClass("com/kai/lobby/GLES3JNIView");
    if (clazz == nullptr) {
        // 不打印异常详情（会污染 log），只清掉
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_WARN, "NEKO",
                            "FindClass(GLES3JNIView) failed in JNI_OnLoad, rely on exported symbols");
        return JNI_FALSE;
    }
    static const JNINativeMethod methods[] = {
        {"init", "()V", reinterpret_cast<void*>(init)},
        {"resize", "(II)V", reinterpret_cast<void*>(resize)},
        {"step", "()V", reinterpret_cast<void*>(step)},
        {"imgui_Shutdown", "()V", reinterpret_cast<void*>(imgui_Shutdown)},
        {"MotionEventClick", "(ZFF)V", reinterpret_cast<void*>(MotionEventClick)},
        {"getWindowRect", "()Ljava/lang/String;", reinterpret_cast<void*>(getWindowRect)},
        {"setBridge", "(Ljava/lang/Object;)V", reinterpret_cast<void*>(setBridge)},
        {"setLogPath", "(Ljava/lang/String;)V", reinterpret_cast<void*>(setLogPath)},
        {"ToggleUI", "()V", reinterpret_cast<void*>(ToggleUI)},
        {"IsUIOpen", "()Z", reinterpret_cast<void*>(IsUIOpen)},
        {"doAction", "(I)V", reinterpret_cast<void*>(doAction)},
    };
    jint methodCount = sizeof(methods) / sizeof(methods[0]);
    jint rc = env->RegisterNatives(clazz, methods, methodCount);
    if (rc < 0) {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_WARN, "NEKO",
                            "RegisterNatives failed rc=%d, rely on exported symbols", (int)rc);
        return JNI_FALSE;
    }
    __android_log_print(ANDROID_LOG_INFO, "NEKO", "RegisterNatives OK (%d methods)", (int)methodCount);
    return JNI_TRUE;
}

// ============================================================================
//  名字修饰导出（Java_com_kai_lobby_GLES3JNIView_*）
//  LSPosed 模块里 libNeko.so 由自定义 linker dlopen，JNI_OnLoad 中 FindClass
//  大概率找不到模块的类 → RegisterNatives 失败 → 返回 JNI_ERR → System.load 抛
//  UnsatisfiedLinkError。这里额外提供按符号名解析的入口，ART 首次调用时自己绑定，
//  完全不依赖 JNI_OnLoad 的注册结果。
//  注意：Java 名里的 '_' 要转义成 "_1"（imgui_Shutdown → imgui_1Shutdown）
// ============================================================================
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_init(JNIEnv* e, jclass c) { init(e, c); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_resize(JNIEnv* e, jclass c, jint w, jint h) { resize(e, c, w, h); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_step(JNIEnv* e, jclass c) { step(e, c); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_imgui_1Shutdown(JNIEnv* e, jclass c) { imgui_Shutdown(e, c); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_MotionEventClick(JNIEnv* e, jclass c, jboolean d, jfloat x, jfloat y) { MotionEventClick(e, c, d, x, y); }
extern "C" JNIEXPORT jstring JNICALL Java_com_kai_lobby_GLES3JNIView_getWindowRect(JNIEnv* e, jclass c) { return getWindowRect(e, c); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_setBridge(JNIEnv* e, jclass c, jobject o) { setBridge(e, c, o); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_setLogPath(JNIEnv* e, jclass c, jstring p) { setLogPath(e, c, p); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_ToggleUI(JNIEnv* e, jclass c) { ToggleUI(e, c); }
extern "C" JNIEXPORT jboolean JNICALL Java_com_kai_lobby_GLES3JNIView_IsUIOpen(JNIEnv* e, jclass c) { return IsUIOpen(e, c); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_doAction(JNIEnv* e, jclass c, jint w) { doAction(e, c, w); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_setRemoteNotice(JNIEnv* e, jclass c, jstring b) { setRemoteNotice(e, c, b); }
extern "C" JNIEXPORT void JNICALL Java_com_kai_lobby_GLES3JNIView_setRemoteBg(JNIEnv* e, jclass c, jint w, jint h, jbyteArray a) { setRemoteBg(e, c, w, h, a); }

// JNI_OnLoad 永远返回成功：加载失败会连累 System.load 抛异常，
// 而符号导出已足够让 ART 解析 native 方法。
extern "C" JNIEXPORT jint JNICALL __attribute__((visibility("default")))
JNI_OnLoad(JavaVM* vm, void* reserved)
{
    g_vm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK && env != nullptr) {
        register_GLES3JNIView(env);   // 尽力注册，失败也不影响
    }
    __android_log_print(ANDROID_LOG_INFO, "NEKO", "JNI_OnLoad ok (vm=%p)", (void*)vm);
    return JNI_VERSION_1_6;
}
