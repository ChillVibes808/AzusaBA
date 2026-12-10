#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace PtrHook {

    // Helper: Write memory with protection handling
    bool Write(uintptr_t addr, const void* data, size_t len);

    // Helper: Allocate executable memory (RWX)
    uintptr_t AllocExec(size_t size);

    // Core: Replace a pointer at ptr_addr with target_addr
    // Returns the original pointer value
    uintptr_t Patch(uintptr_t ptr_addr, uintptr_t target_addr);

    // Advanced: Compile assembly to machine code, allocate memory for it, and return the address
    // Requires HookUtils
    uintptr_t CreateTrampoline(const std::string& asm_code);

    /**
     * @brief Installs a template-based hook similar to PTR_HOOK's MemoryHack.
     * 
     * This template implements the following logic:
     * 1. Checks if the caller (x30) matches `call_point`.
     * 2. If valid, calls the original function.
     * 3. Executes custom assembly (payload) to modify return values/registers.
     * 4. If invalid, jumps directly to the original function.
     * 
     * @param ptr_addr Address of the pointer to be hooked (e.g., vtable entry).
     * @param orig_func_addr Address of the original function.
     * @param call_point The expected return address (x30) of the caller. If 0, the check is skipped.
     * @param payload_asm Custom assembly code to execute after calling the original function.
     *                    Example: "ldr s0, _Val \n ret \n _Val: .float 999.0"
     * @return uintptr_t The original pointer value (or 0 on failure).
     */
    uintptr_t InstallTemplate(uintptr_t ptr_addr, uintptr_t orig_func_addr, uintptr_t call_point, const std::string& payload_asm);
}
