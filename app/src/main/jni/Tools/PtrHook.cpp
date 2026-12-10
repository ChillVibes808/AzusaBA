#include "PtrHook.h"
#include "HookUtils.h"
#include "../Includes/Logger.h"
#include <sys/mman.h>
#include <unistd.h>
#include <cstring>

namespace PtrHook {

    bool Write(uintptr_t addr, const void* data, size_t len) {
        if (addr == 0 || data == nullptr || len == 0) return false;

        size_t page_size = sysconf(_SC_PAGE_SIZE);
        uintptr_t page_start = addr & ~(page_size - 1);
        
        // Add PROT_WRITE
        if (mprotect((void*)page_start, page_size, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
            // Try just READ | WRITE if EXEC fails (though unlikely for code pages usually we need EXEC if we execute)
            // But here we are writing. If it's a data segment, PROT_EXEC might not be needed.
            // But if it's text, we need to restore EXEC later.
            // Let's assume we want RWX to be safe for both code and data patching.
             if (mprotect((void*)page_start, page_size, PROT_READ | PROT_WRITE) != 0) {
                 LOGE("PtrHook::Write mprotect RW failed");
                 return false;
             }
        }

        memcpy((void*)addr, data, len);

        // Restore PROT_EXEC if it was likely code, or just leave it RWX?
        // Usually good practice to restore to RX, but we don't know original state easily without parsing maps.
        // For simple hooks, leaving it RWX or RX is often okay.
        // Let's set it to RX (Read + Exec) which covers most cases for code/vtables.
        mprotect((void*)page_start, page_size, PROT_READ | PROT_EXEC);
        
        // Flush instruction cache if we wrote code
        __builtin___clear_cache((char*)addr, (char*)addr + len);

        return true;
    }

    uintptr_t AllocExec(size_t size) {
        void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) {
            LOGE("PtrHook::AllocExec failed");
            return 0;
        }
        return (uintptr_t)p;
    }

    uintptr_t Patch(uintptr_t ptr_addr, uintptr_t target_addr) {
        uintptr_t original = 0;
        if (ptr_addr == 0) return 0;

        // Read original
        original = *(uintptr_t*)ptr_addr;

        // Write new
        if (!Write(ptr_addr, &target_addr, sizeof(target_addr))) {
            LOGE("PtrHook::Patch failed to write to %p", (void*)ptr_addr);
            return 0;
        }

        LOGI("PtrHook::Patch success: *%p = %p (was %p)", (void*)ptr_addr, (void*)target_addr, (void*)original);
        return original;
    }

    uintptr_t CreateTrampoline(const std::string& asm_code) {
        std::vector<unsigned char> bytes = HookUtils::Assemble(asm_code);
        if (bytes.empty()) {
            LOGE("PtrHook::CreateTrampoline failed to assemble code");
            return 0;
        }

        uintptr_t addr = AllocExec(bytes.size());
        if (addr == 0) return 0;

        if (!Write(addr, bytes.data(), bytes.size())) {
             LOGE("PtrHook::CreateTrampoline failed to write code to allocated memory");
             munmap((void*)addr, bytes.size());
             return 0;
        }
        
        LOGI("PtrHook::CreateTrampoline created at %p (size: %zu)", (void*)addr, bytes.size());
        return addr;
    }

    uintptr_t InstallTemplate(uintptr_t ptr_addr, uintptr_t orig_func_addr, uintptr_t call_point, const std::string& payload_asm) {
        // Base template derived from PTR_HOOK/MemoryHack.cpp
        // Note: We handle call_point check. If call_point is 0, we might want to skip check,
        // but to keep strict template compatibility, let's assume user provides it or we patch it to pass.
        
        std::string asm_template;
        
        if (call_point != 0) {
            asm_template = R"(
                start:
                    ldr     x16, _call_point
                    cmp     x16, x30
                    b.ne    return

                hackcode:
                    stp     x29, x30, [sp,#-0x10]!
                    ldr     x16, _orig_func_addr
                    blr     x16
                    ldp     x29, x30, [sp], #0x10

                    // --- User Payload Start ---
                    {}
                    // --- User Payload End ---

                return:
                    ldr     x16, _orig_func_addr
                    br      x16

                _call_point:
                    {}
                _orig_func_addr:
                    {}
            )";
            
            // Format: payload, call_point_hex, orig_func_hex
            asm_template = fmt::format(asm_template, 
                payload_asm, 
                HookUtils::Data2Hex(call_point), 
                HookUtils::Data2Hex(orig_func_addr)
            );
        } else {
            // No call_point check, just execute hackcode
             asm_template = R"(
                start:
                    stp     x29, x30, [sp,#-0x10]!
                    ldr     x16, _orig_func_addr
                    blr     x16
                    ldp     x29, x30, [sp], #0x10

                    // --- User Payload Start ---
                    {}
                    // --- User Payload End ---
                    
                    ret

                _orig_func_addr:
                    {}
            )";
             asm_template = fmt::format(asm_template, 
                payload_asm, 
                HookUtils::Data2Hex(orig_func_addr)
            );
        }

        uintptr_t trampoline = CreateTrampoline(asm_template);
        if (trampoline) {
            return Patch(ptr_addr, trampoline);
        }
        return 0;
    }
}
