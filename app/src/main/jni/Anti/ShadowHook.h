#pragma once

#include <sys/types.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <cstdint>
#include <vector>
#include <atomic>
#include <pthread.h>
#include <dlfcn.h>

#include "libs/dobby.h"
#include "Syscalls.h"

#define MAX_SHADOW_PAGES 32
#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

#define SVC_0_INSTRUCTION 0xD4000001

struct ShadowEntry {
    uintptr_t original_start;
    uintptr_t diff;
    bool used;
    uintptr_t trampoline_base;
    size_t trampoline_offset;
    uintptr_t fake_return_addr;
};

#if defined(__aarch64__)
extern "C" __attribute__((noinline, used)) uintptr_t ShadowHookPopCallStackReturnAddress();
extern "C" __attribute__((naked, noinline, used)) void ShadowHookCallStackBridgeArm64();
#elif defined(__arm__)
extern "C" __attribute__((noinline, used)) uintptr_t ShadowHookPopCallStackReturnAddress();
#endif

class ShadowHook {
public:
    static inline struct sigaction g_app_sigaction_segv = {0};
    static inline struct sigaction g_app_sigaction_ill = {0};
    static inline uintptr_t g_callstack_bridge_page = 0;
    static inline uintptr_t g_callstack_bridge = 0;
    static inline size_t g_callstack_bridge_size = 0;
    static constexpr size_t kMaxForgedCallstackDepth = 128;
    struct ForgedReturnStackTls {
        size_t size;
        uintptr_t entries[kMaxForgedCallstackDepth];
    };
    static inline pthread_key_t g_forged_return_stack_key = 0;
    static inline bool g_forged_return_stack_key_initialized = false;

    static void SetAppSignalHandler(int sig, const struct sigaction* act) {
        if (sig == SIGSEGV) {
            if (act) sys_memcpy(&g_app_sigaction_segv, act, sizeof(struct sigaction));
            else sys_memset(&g_app_sigaction_segv, 0, sizeof(struct sigaction));
        } else if (sig == SIGILL) {
            if (act) sys_memcpy(&g_app_sigaction_ill, act, sizeof(struct sigaction));
            else sys_memset(&g_app_sigaction_ill, 0, sizeof(struct sigaction));
        }
    }

    static void SetFakeReturnAddress(uintptr_t target_addr, uintptr_t fake_addr) {
        if (!g_initialized) return;
        uintptr_t page_start = target_addr & g_page_mask;
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_SHADOW_PAGES; ++i) {
            if (g_entries[i].used && g_entries[i].original_start == page_start) {
                g_entries[i].fake_return_addr = fake_addr;
                break;
            }
        }
        pthread_mutex_unlock(&g_lock);
    }

    static void Init() {
        if (g_initialized) return;
        
        long page_size = PAGE_SIZE;
        g_page_mask = ~(page_size - 1);
        g_page_size = (size_t)page_size;

        struct sigaction sa;
        sys_memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = SignalHandler;
        
        sigfillset(&sa.sa_mask);
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART | SA_NODEFER;
        
        if (sigaction(SIGSEGV, &sa, &g_old_sa) != 0) {
            LOGE("Failed to register SIGSEGV handler");
            return;
        }
        
        struct sigaction sa_ill;
        sys_memset(&sa_ill, 0, sizeof(sa_ill));
        sa_ill.sa_sigaction = SignalHandler;
        sa_ill.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART | SA_NODEFER;
        sigfillset(&sa_ill.sa_mask);
        if (sigaction(SIGILL, &sa_ill, nullptr) != 0) {
            LOGE("Failed to register SIGILL handler");
        }
        
        g_initialized = true;
        LOGD("ShadowHook Initialized (Direct SVC mode)");
    }
    static void DestroyForgedReturnStackTls(void* ptr) {
        if (ptr) {
            sys_munmap(ptr, g_page_size ? g_page_size : (size_t)PAGE_SIZE);
        }
    }

    static bool InitForgedReturnStackTls() {
        if (g_forged_return_stack_key_initialized) return true;
        if (pthread_key_create(&g_forged_return_stack_key, DestroyForgedReturnStackTls) != 0) {
            LOGE("Failed to create forged return stack TLS key");
            return false;
        }
        g_forged_return_stack_key_initialized = true;
        return true;
    }

    static ForgedReturnStackTls* GetForgedReturnStackTls(bool create_if_missing) {
        if (!g_forged_return_stack_key_initialized && !InitForgedReturnStackTls()) return nullptr;
        auto* stack = (ForgedReturnStackTls*)pthread_getspecific(g_forged_return_stack_key);
        if (!stack && create_if_missing) {
            size_t alloc_size = g_page_size ? g_page_size : (size_t)PAGE_SIZE;
            void* mem = sys_mmap(nullptr, alloc_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (mem == MAP_FAILED) {
                LOGE("Failed to allocate forged return stack TLS");
                return nullptr;
            }
            sys_memset(mem, 0, alloc_size);
            if (pthread_setspecific(g_forged_return_stack_key, mem) != 0) {
                sys_munmap(mem, alloc_size);
                LOGE("Failed to attach forged return stack TLS");
                return nullptr;
            }
            stack = (ForgedReturnStackTls*)mem;
        }
        return stack;
    }
    static bool InitCallStackForgery() {
        if (g_callstack_bridge != 0) return true;
        if (!InitForgedReturnStackTls()) return false;
#if defined(__aarch64__)
        uintptr_t bridge = (uintptr_t)&ShadowHookCallStackBridgeArm64;
#elif defined(__arm__)
        return false;
#else
        return false;
#endif
        size_t page_size = g_page_size ? g_page_size : (size_t)PAGE_SIZE;
        g_callstack_bridge_page = bridge & ~(page_size - 1);
        g_callstack_bridge = bridge;
        g_callstack_bridge_size = page_size;
        return true;
    }

    static uintptr_t GetCallStackBridgePage() { return g_callstack_bridge_page; }
    static size_t GetCallStackBridgeSize() { return g_callstack_bridge_size; }

    static bool PushForgedReturnAddress(uintptr_t real_return_addr) {
        auto* stack = GetForgedReturnStackTls(true);
        if (!stack) return false;
        if (stack->size >= kMaxForgedCallstackDepth) return false;
        stack->entries[stack->size++] = real_return_addr;
        return true;
    }

    static uintptr_t PopForgedReturnAddress() {
        auto* stack = GetForgedReturnStackTls(false);
        if (!stack || stack->size == 0) return 0;
        return stack->entries[--stack->size];
    }

    static void ForgeCallStack(RegisterContext* ctx, uintptr_t fake_return_addr) {
#if defined(__aarch64__)
        // Keep the real return address in a per-thread shadow stack and redirect
        // LR to a bridge thunk. This avoids clobbering any callee-saved register.
        if (PushForgedReturnAddress(ctx->lr)) {
            ctx->lr = fake_return_addr;
        }
#elif defined(__arm__)
        ctx->general.regs.r10 = ctx->lr;
        ctx->lr = (uint32_t)fake_return_addr;
#endif
    }
    
    static void DobbyCallStackForgeryCallback(RegisterContext* ctx, const HookEntryInfo* info) {
        (void)info;
        if (g_callstack_bridge == 0 && !InitCallStackForgery()) {
            return;
        }
        if (g_callstack_bridge != 0) {
             ForgeCallStack(ctx, g_callstack_bridge);
        }
    }

    static void ForgeCallStackInSignalHandler(ucontext_t* ctx, uintptr_t fake_return_addr) {
#if defined(__aarch64__)
        if (PushForgedReturnAddress(ctx->uc_mcontext.regs[30])) {
            ctx->uc_mcontext.regs[30] = fake_return_addr;
        }
#elif defined(__arm__)
        ctx->uc_mcontext.arm_r10 = ctx->uc_mcontext.arm_lr;
        ctx->uc_mcontext.arm_lr = (uint32_t)fake_return_addr;
#endif
    }

    static uintptr_t Setup(void* target_func) {
        if (!g_initialized) Init();
        if (!g_initialized) return 0;

        pthread_mutex_lock(&g_lock);

        uintptr_t addr = (uintptr_t)target_func;
        uintptr_t page_start = addr & g_page_mask;

        for (int i = 0; i < MAX_SHADOW_PAGES; ++i) {
            if (g_entries[i].used && g_entries[i].original_start == page_start) {
                pthread_mutex_unlock(&g_lock);
                return addr + g_entries[i].diff;
            }
        }

        int slot = -1;
        for (int i = 0; i < MAX_SHADOW_PAGES; ++i) {
            if (!g_entries[i].used) { slot = i; break; }
        }
        if (slot == -1) {
            pthread_mutex_unlock(&g_lock);
            LOGE("Max shadow pages limit reached!");
            return 0;
        }

        void* shadow_mem = AllocateNear((void*)page_start, g_page_size);
        if (!shadow_mem) {
            LOGD("Near allocation failed, falling back to random allocation.");
            shadow_mem = sys_mmap(nullptr, g_page_size * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }

        if (shadow_mem == MAP_FAILED) {
            pthread_mutex_unlock(&g_lock);
            LOGE("Failed to allocate shadow memory.");
            return 0;
        }

        sys_mprotect((void*)page_start, g_page_size, PROT_READ | PROT_EXEC);
        memcpy(shadow_mem, (void*)page_start, g_page_size);
        memset((void*)((uintptr_t)shadow_mem + g_page_size), 0, g_page_size);

        uintptr_t trampoline_base = (uintptr_t)shadow_mem + g_page_size;
        size_t trampoline_offset = 0;

        SmartPatch((uintptr_t)page_start, (uintptr_t)shadow_mem, g_page_size, trampoline_base, &trampoline_offset);

        sys_mprotect(shadow_mem, g_page_size * 2, PROT_READ | PROT_EXEC);

        g_entries[slot].original_start = page_start;
        g_entries[slot].diff = (uintptr_t)shadow_mem - page_start;
        g_entries[slot].trampoline_base = trampoline_base;
        g_entries[slot].trampoline_offset = trampoline_offset;
        __sync_synchronize(); 
        __atomic_store_n(&g_entries[slot].used, true, __ATOMIC_RELEASE); 

        if (sys_mprotect((void*)page_start, g_page_size, PROT_READ) != 0) {
            LOGE("Failed to set PROT_READ on original page.");
            g_entries[slot].used = false;
            sys_munmap(shadow_mem, g_page_size * 2);
            pthread_mutex_unlock(&g_lock);
            return 0;
        }

        pthread_mutex_unlock(&g_lock);
        return (uintptr_t)shadow_mem + (addr - page_start);
    }
    
    static void InstallShadowHook(uintptr_t target_addr, void* my_func, void** old_func_ptr) {
        if (target_addr == 0) { LOGD("Failed to find target address for hook"); return; }
        uintptr_t shadow_addr = ShadowHook::Setup((void*)target_addr);
        if (shadow_addr == 0) { LOGD("Failed to setup Shadow Page"); return; }
        DobbyHook((void*)shadow_addr, my_func, old_func_ptr);
        LOGD("Hook installed: Real=%lx -> Shadow=%lx", target_addr, shadow_addr);
    }
    
private:
    static ShadowEntry g_entries[MAX_SHADOW_PAGES];
    static uintptr_t g_page_mask;
    static size_t g_page_size;
    static pthread_mutex_t g_lock;
    static bool g_initialized;
    static struct sigaction g_old_sa;
    
    static bool CheckCondition(int cond, uint64_t pstate) {
        int N = (pstate >> 31) & 1; int Z = (pstate >> 30) & 1;
        int C = (pstate >> 29) & 1; int V = (pstate >> 28) & 1;
        switch (cond) {
            case 0x0: return Z == 1; case 0x1: return Z == 0; case 0x2: return C == 1; case 0x3: return C == 0;
            case 0x4: return N == 1; case 0x5: return N == 0; case 0x6: return V == 1; case 0x7: return V == 0;
            case 0x8: return C == 1 && Z == 0; case 0x9: return C == 0 || Z == 1; case 0xA: return N == V;
            case 0xB: return N != V; case 0xC: return Z == 0 && N == V; case 0xD: return Z == 1 || N != V;
            case 0xE: return true; default: return true;
        }
    }

    static bool HandleInstructionFallback(ucontext_t* ctx, uint32_t insn, uintptr_t orig_pc, uintptr_t shadow_pc, uintptr_t shadow_base, size_t size, uintptr_t orig_base) {
        auto redirect_if_needed = [&](uintptr_t target) {
            if (target >= orig_base && target < (orig_base + size)) ctx->uc_mcontext.pc = target - orig_base + shadow_base;
            else ctx->uc_mcontext.pc = target;
        };
#if defined(__aarch64__)
        if ((insn & 0xFC000000) == 0x14000000 || (insn & 0xFC000000) == 0x94000000) { // B / BL
            int32_t imm26 = insn & 0x03FFFFFF;
            if (imm26 & 0x02000000) imm26 |= 0xFC000000;
            uintptr_t target = orig_pc + (imm26 << 2);
            if ((insn & 0x80000000)) ctx->uc_mcontext.regs[30] = shadow_pc + 4;
            redirect_if_needed(target); return true;
        }
        if ((insn & 0x9F000000) == 0x90000000) { // ADRP
             int32_t immlo = (insn >> 29) & 0x3; int32_t immhi = (insn >> 5) & 0x7FFFF;
             int64_t imm = ((immhi << 2) | immlo) << 12; if (imm & 0x100000000) imm |= 0xFFFFFFFF00000000;
             int rd = insn & 0x1F; ctx->uc_mcontext.regs[rd] = (orig_pc & ~0xFFF) + imm; ctx->uc_mcontext.pc += 4; return true;
        }
        if ((insn & 0x9F000000) == 0x10000000) { // ADR
             int32_t immlo = (insn >> 29) & 0x3; int32_t immhi = (insn >> 5) & 0x7FFFF;
             int64_t imm = ((immhi << 2) | immlo); if (imm & 0x100000) imm |= 0xFFFFFFFFFFE00000;
             int rd = insn & 0x1F; ctx->uc_mcontext.regs[rd] = orig_pc + imm; ctx->uc_mcontext.pc += 4; return true;
        }
        if ((insn & 0x3F000000) == 0x18000000 || (insn & 0x3F000000) == 0x1C000000) { // LDR Literal
             int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
             uintptr_t target = orig_pc + (imm19 << 2); int rt = insn & 0x1F; int opc = (insn >> 30) & 0x3;
             if (opc == 0) ctx->uc_mcontext.regs[rt] = *(uint32_t*)target;
             else if (opc == 1) ctx->uc_mcontext.regs[rt] = *(uint64_t*)target;
             else if (opc == 2) ctx->uc_mcontext.regs[rt] = (int64_t)(*(int32_t*)target);
             ctx->uc_mcontext.pc += 4; return true;
        }
        if ((insn & 0xFF000000) == 0x54000000) { // B.cond
            int cond = (insn) & 0xF;
            if (CheckCondition(cond, ctx->uc_mcontext.pstate)) {
                int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
                redirect_if_needed(orig_pc + (imm19 << 2));
            } else { ctx->uc_mcontext.pc += 4; }
            return true;
        }
        if ((insn & 0x7E000000) == 0x34000000) { // CBZ/CBNZ
             int op = (insn >> 24) & 1; int sf = (insn >> 31) & 1; int rt = insn & 0x1F;
             uint64_t val = (rt == 31) ? 0 : ctx->uc_mcontext.regs[rt]; if (!sf) val &= 0xFFFFFFFF;
             bool match = (val == 0); if (op == 1) match = !match;
             if (match) {
                 int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
                 redirect_if_needed(orig_pc + (imm19 << 2));
             } else { ctx->uc_mcontext.pc += 4; }
             return true;
        }
        if ((insn & 0x7E000000) == 0x36000000) { // TBZ/TBNZ
             int op = (insn >> 24) & 1; int b5 = (insn >> 31) & 1; int b40 = (insn >> 19) & 0x1F;
             int bit = (b5 << 5) | b40; int rt = insn & 0x1F;
             uint64_t val = (rt == 31) ? 0 : ctx->uc_mcontext.regs[rt];
             bool bit_set = (val >> bit) & 1; bool match = !bit_set; if (op == 1) match = !match;
             if (match) {
                 int32_t imm14 = (insn >> 5) & 0x3FFF; if (imm14 & 0x2000) imm14 |= 0xFFFFC000;
                 redirect_if_needed(orig_pc + (imm14 << 2));
             } else { ctx->uc_mcontext.pc += 4; }
             return true;
        }
#endif
        return false;
    }

    static void SignalHandler(int sig, siginfo_t* info, void* ucontext) {
        ucontext_t* ctx = (ucontext_t*)ucontext;
#if defined(__aarch64__)
        uintptr_t pc = ctx->uc_mcontext.pc;
#elif defined(__arm__)
        uintptr_t pc = ctx->uc_mcontext.arm_pc;
#else
        ForwardSignal(sig, info, ucontext); return;
#endif
        uintptr_t page = pc & g_page_mask;
        for (int i = 0; i < MAX_SHADOW_PAGES; ++i) {
            if (__atomic_load_n(&g_entries[i].used, __ATOMIC_ACQUIRE)) {
                if (g_entries[i].original_start == page) {
#if defined(__aarch64__)
                    ctx->uc_mcontext.pc = pc + g_entries[i].diff;
#elif defined(__arm__)
                    ctx->uc_mcontext.arm_pc = pc + g_entries[i].diff;
#endif
                    return;
                }
                uintptr_t shadow_start = g_entries[i].original_start + g_entries[i].diff;
                if (page == shadow_start && sig == SIGILL) {
                     uintptr_t orig_pc = pc - g_entries[i].diff;
                     uint32_t insn = *(uint32_t*)orig_pc;
                     if (HandleInstructionFallback(ctx, insn, orig_pc, pc, shadow_start, g_page_size, g_entries[i].original_start)) return;
                }
            }
        }
        ForwardSignal(sig, info, ucontext);
    }

    static void ForwardSignal(int sig, siginfo_t* info, void* ucontext) {
        struct sigaction* target_sa = nullptr;

        if (sig == SIGSEGV && (g_app_sigaction_segv.sa_handler || g_app_sigaction_segv.sa_sigaction)) {
            target_sa = &g_app_sigaction_segv;
        } 
        else if (sig == SIGILL && (g_app_sigaction_ill.sa_handler || g_app_sigaction_ill.sa_sigaction)) {
            target_sa = &g_app_sigaction_ill;
        }
        else if (g_old_sa.sa_handler != SIG_DFL && g_old_sa.sa_handler != SIG_IGN) {
            target_sa = &g_old_sa;
        }

        if (target_sa) {
            if (target_sa->sa_flags & SA_SIGINFO) {
                if (target_sa->sa_sigaction) target_sa->sa_sigaction(sig, info, ucontext);
            } else {
                if (target_sa->sa_handler) target_sa->sa_handler(sig);
            }
        } else {
            signal(sig, SIG_DFL);
            raise(sig);
        }
    }

    static void* AllocateNear(void* hint_addr, size_t size) {
        uintptr_t addr = (uintptr_t)hint_addr; size_t alloc_size = size * 2;
        for (uintptr_t offset = 0; offset < 32 * 1024 * 1024; offset += 0x1000) {
             void* ptr = sys_mmap((void*)(addr + offset), alloc_size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
             if (ptr != MAP_FAILED) return ptr;
             if (offset > 0) {
                 ptr = sys_mmap((void*)(addr - offset), alloc_size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
                 if (ptr != MAP_FAILED) return ptr;
             }
        }
        for (uintptr_t offset = 32 * 1024 * 1024; offset < 128 * 1024 * 1024; offset += 0x1000) {
             void* ptr = sys_mmap((void*)(addr + offset), alloc_size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
             if (ptr != MAP_FAILED) return ptr;
             ptr = sys_mmap((void*)(addr - offset), alloc_size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
             if (ptr != MAP_FAILED) return ptr;
        }
        void* ptr = sys_mmap(hint_addr, alloc_size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        if (ptr != MAP_FAILED) {
            uintptr_t diff = (uintptr_t)ptr > addr ? (uintptr_t)ptr - addr : addr - (uintptr_t)ptr;
            if (diff < 2UL * 1024 * 1024 * 1024) return ptr; 
            sys_munmap(ptr, alloc_size);
        }
        return nullptr;
    }

    static bool IsInternalJump(uintptr_t target, uintptr_t base, size_t size) {
        return (target >= base) && (target < (base + size));
    }
    static uintptr_t GetPcRelativeTarget(uint32_t insn, uintptr_t pc) {
        if ((insn & 0x9F000000) == 0x90000000) { // ADRP
            int32_t immlo = (insn >> 29) & 0x3; int32_t immhi = (insn >> 5) & 0x7FFFF;
            int64_t imm = ((immhi << 2) | immlo) << 12; if (imm & 0x100000000) imm |= 0xFFFFFFFF00000000;
            return (pc & ~0xFFF) + imm;
        }
        if ((insn & 0x9F000000) == 0x10000000) { // ADR
            int32_t immlo = (insn >> 29) & 0x3; int32_t immhi = (insn >> 5) & 0x7FFFF;
            int64_t imm = ((immhi << 2) | immlo); if (imm & 0x100000) imm |= 0xFFFFFFFFFFE00000;
            return pc + imm;
        }
        if ((insn & 0xFC000000) == 0x14000000 || (insn & 0xFC000000) == 0x94000000) { // B/BL
            int32_t imm26 = insn & 0x03FFFFFF; if (imm26 & 0x02000000) imm26 |= 0xFC000000;
            return pc + (imm26 << 2);
        }
        if ((insn & 0x3F000000) == 0x18000000 || (insn & 0x3F000000) == 0x1C000000) { // LDR
            int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
            return pc + (imm19 << 2);
        }
        if ((insn & 0xFF000000) == 0x54000000) { // B.cond
            int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
            return pc + (imm19 << 2);
        }
        if ((insn & 0x7E000000) == 0x34000000) { // CBZ/CBNZ
            int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
            return pc + (imm19 << 2);
        }
        if ((insn & 0x7E000000) == 0x36000000) { // TBZ/TBNZ
            int32_t imm14 = (insn >> 5) & 0x3FFF; if (imm14 & 0x2000) imm14 |= 0xFFFFC000;
            return pc + (imm14 << 2);
        }
        return 0;
    }

    static void SmartPatch(uintptr_t orig_base, uintptr_t shadow_base, size_t size, uintptr_t trampoline_base, size_t* trampoline_offset) {
        uint32_t* code = (uint32_t*)shadow_base; size_t count = size / 4;
        std::vector<bool> is_data(count, false);
        for (size_t i = 0; i < count; ++i) {
            uint32_t insn = code[i]; uintptr_t orig_pc = orig_base + (i * 4);
            if ((insn & 0x3F000000) == 0x18000000 || (insn & 0x3F000000) == 0x1C000000) {
                int32_t imm19 = (insn >> 5) & 0x7FFFF; if (imm19 & 0x40000) imm19 |= 0xFFF80000;
                uintptr_t target = orig_pc + (imm19 << 2);
                if (target >= orig_base && target < (orig_base + size)) {
                    size_t target_idx = (target - orig_base) / 4;
                    bool needs_patch = false;
                    if (target_idx < count) {
                         uint32_t target_insn = code[target_idx]; uintptr_t target_pc = orig_base + (target_idx * 4);
                         uintptr_t target_target = GetPcRelativeTarget(target_insn, target_pc);
                         if (target_target != 0 && !IsInternalJump(target_target, orig_base, size)) needs_patch = true;
                    }
                    if (!needs_patch) {
                        if (target_idx < count) is_data[target_idx] = true;
                        int opc = (insn >> 30) & 0x3; bool is_simd = (insn & 0x04000000) != 0;
                        int data_words = 1; if (!is_simd) { if (opc == 1) data_words = 2; } else { if (opc == 1) data_words = 2; else if (opc == 2) data_words = 4; }
                        for (int k = 1; k < data_words && (target_idx + k) < count; ++k) is_data[target_idx + k] = true;
                    }
                }
            }
        }
        for (size_t i = 0; i < count; ++i) {
            if (is_data[i]) continue;
            uint32_t insn = code[i]; uintptr_t orig_pc = orig_base + (i * 4);
            uintptr_t target = GetPcRelativeTarget(insn, orig_pc);
            if (target != 0) {
                 if (!IsInternalJump(target, orig_base, size)) {
                     bool is_simd_ldr = ((insn & 0x3F000000) == 0x18000000 || (insn & 0x3F000000) == 0x1C000000) && ((insn & 0x04000000) != 0);
                     if (!is_simd_ldr) code[i] = 0x00000000; 
                 }
            }
        }
        __builtin___clear_cache((char*)shadow_base, (char*)shadow_base + size);
    }
};

ShadowEntry ShadowHook::g_entries[MAX_SHADOW_PAGES] = {0};
uintptr_t ShadowHook::g_page_mask = ~0xFFFUL;
size_t ShadowHook::g_page_size = 4096;
pthread_mutex_t ShadowHook::g_lock = PTHREAD_MUTEX_INITIALIZER;
bool ShadowHook::g_initialized = false;
struct sigaction ShadowHook::g_old_sa = {0};

#if defined(__aarch64__)
extern "C" __attribute__((noinline, used)) uintptr_t ShadowHookPopCallStackReturnAddress() {
    return ShadowHook::PopForgedReturnAddress();
}
extern "C" __attribute__((naked, noinline, used)) void ShadowHookCallStackBridgeArm64() {
    __asm__ __volatile__(
        "sub sp, sp, #0xc0\n"
        "stp x0, x1, [sp, #0x00]\n"
        "stp x2, x3, [sp, #0x10]\n"
        "stp x4, x5, [sp, #0x20]\n"
        "stp x6, x7, [sp, #0x30]\n"
        "stp q0, q1, [sp, #0x40]\n"
        "stp q2, q3, [sp, #0x60]\n"
        "stp q4, q5, [sp, #0x80]\n"
        "stp q6, q7, [sp, #0xa0]\n"
        "bl ShadowHookPopCallStackReturnAddress\n"
        "mov x16, x0\n"
        "ldp q6, q7, [sp, #0xa0]\n"
        "ldp q4, q5, [sp, #0x80]\n"
        "ldp q2, q3, [sp, #0x60]\n"
        "ldp q0, q1, [sp, #0x40]\n"
        "ldp x6, x7, [sp, #0x30]\n"
        "ldp x4, x5, [sp, #0x20]\n"
        "ldp x2, x3, [sp, #0x10]\n"
        "ldp x0, x1, [sp, #0x00]\n"
        "add sp, sp, #0xc0\n"
        "br x16\n"
    );
}
#elif defined(__arm__)
extern "C" __attribute__((noinline, used)) uintptr_t ShadowHookPopCallStackReturnAddress() {
    return ShadowHook::PopForgedReturnAddress();
}
#endif
