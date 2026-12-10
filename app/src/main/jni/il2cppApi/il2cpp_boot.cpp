// 精简版 il2cpp 启动器：只保留 API 解析 + 初始化 + 线程附加
// 原 il2cpp_dump.cpp 中的 CS 转储逻辑整块移除（依赖 utf8.h 的异常路径，且本模块不需要）
#include "il2cpp_dump.h"
#include "il2cpp-api-functions.h"
#include "../Includes/Logger.h"
#include <dlfcn.h>
#include <unistd.h>
#include <cinttypes>

uint64_t il2cpp_base = 0;

void il2cpp_api_init(void *handle) {
    LOGI("il2cpp_handle: %p", handle);

    il2cpp_api_init();

    if (il2cpp_domain_get_assemblies) {
        Dl_info dlInfo;
        if (dladdr((void *)il2cpp_domain_get_assemblies, &dlInfo))
            il2cpp_base = (uint64_t)dlInfo.dli_fbase;
    } else if (il2cpp_capture_memory_snapshot) {
        Dl_info dlInfo;
        if (dladdr((void *)il2cpp_capture_memory_snapshot, &dlInfo))
            il2cpp_base = (uint64_t)dlInfo.dli_fbase;
    }
    LOGI("il2cpp_base: %" PRIx64, il2cpp_base);

    while (!il2cpp_is_vm_thread(nullptr)) sleep(1);

    Il2CppDomain* domain = il2cpp_domain_get();
    il2cpp_thread_attach(domain);
}
