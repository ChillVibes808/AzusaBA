#pragma once

#include <cstddef>
#include <cstdint>
#include <dlfcn.h>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

#include "HookUtils.h"
#include "../Includes/Logger.h"

class StackBackTrace {
private:
    StackBackTrace() = default;

public:
    static StackBackTrace* instance() {
        static StackBackTrace g_instance;
        return &g_instance;
    }

    auto Print(int maxDepth = 99, bool useCache = false, const std::function<void(int, uintptr_t, const Dl_info&)>& callback = nullptr)
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        LOGI("[StackBackTrace]");

        uintptr_t reg_x29 = ASM_LDR_ADDR(ASM_LDR(x29));
        int depth = 0;
        while (1) {
            uintptr_t call_point = *(uintptr_t*)(reg_x29 + 0x8);

            Dl_info dl_info;
            if (useCache && visitedAddresses.find(call_point) != visitedAddresses.end()) {
                dl_info = visitedAddresses[call_point];
            } else {
                if (dladdr((const void*)call_point, &dl_info)) {
                    if (useCache) {
                        visitedAddresses.emplace(call_point, dl_info);
                    }
                } else {
                    return;
                }
            }

            if (callback == nullptr) {
                LOGI("    #%s    %s    %s",
                    HookUtils::Data2Str(depth, 2, false).c_str(),
                    HookUtils::Data2Str(call_point - (uintptr_t)dl_info.dli_fbase, 10).c_str(),
                    dl_info.dli_fname ? StackBackTrace::trim(dl_info.dli_fname).c_str() : "UNKNOWN");
            } else {
                callback(depth, call_point, dl_info);
            }

            depth++;
            if (depth > maxDepth) {
                return;
            }

            reg_x29 = *(uintptr_t*)reg_x29;
            if (!reg_x29 || (reg_x29 & 0x7) || !(reg_x29 > 0x10000 && reg_x29 < 0x100000000000)) {
                return;
            }
        }
    }

    static std::string trim(const std::string& str) {
        size_t pos = str.find_last_of("/");
        if (pos != std::string::npos) {
            return str.substr(pos + 1);
        }
        return str;
    }

private:
    std::mutex m_mutex;
    std::unordered_map<uintptr_t, Dl_info> visitedAddresses;
};
