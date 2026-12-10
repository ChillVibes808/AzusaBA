#pragma once

#include <elf.h>
#include <vector>
#include <string>
#include <algorithm>
#include <map>
#include <set>
#include <cstdint>
#include <signal.h>
#include <unwind.h>

#include "Syscalls.h"
#include "SeccompHook.h"
#include "ShadowHook.h"
#include "il2cppApi/il2cpp-api-functions.h"
#include "libs/dobby.h"
#include "Includes/Logger.h"
#include "common.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#ifndef MREMAP_MAYMOVE
#define MREMAP_MAYMOVE 1
#endif
#ifndef MREMAP_FIXED
#define MREMAP_FIXED 2
#endif

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif
#define PAGE_START(addr) ((addr) & ~(PAGE_SIZE - 1))
#define PAGE_END(addr)   (((addr) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))
/*
// Forward declarations for types usually in dlfcn.h/link.h
struct dl_phdr_info {
    void* dlpi_addr;
    const char* dlpi_name;
    const ElfW(Phdr)* dlpi_phdr;
    short dlpi_phnum;
};
struct Dl_info {
    const char *dli_fname;
    void       *dli_fbase;
    const char *dli_sname;
    void       *dli_saddr;
};
*/
#ifndef RTLD_NOW
#define RTLD_NOW 2
#endif
#ifndef RTLD_NOLOAD
#define RTLD_NOLOAD 4
#endif

// Helper to avoid realpath
static bool IsSameFile(int fd, const char* path) {
    char buf1[PATH_MAX];
    char buf2[PATH_MAX];
    char fd_path[64];
    
    // Get path of fd
    sys_strcpy(fd_path, "/proc/self/fd/");
    char num[16];
    sys_itoa(fd, num, 10);
    sys_strcat(fd_path, num);
    
    int len1 = sys_readlinkat(AT_FDCWD, fd_path, buf1, sizeof(buf1)-1);
    if (len1 <= 0) return false;
    buf1[len1] = 0;

    // Get path of target (resolve symlinks if possible, or just compare)
    // If path starts with /proc/self/ or /proc/PID/, we can just compare string?
    // But readlink on /proc/self/maps returns /proc/PID/maps.
    // So comparing buf1 with path might fail if path is /proc/self/maps.
    
    // Let's resolve 'path' if it is a symlink.
    int len2 = sys_readlinkat(AT_FDCWD, path, buf2, sizeof(buf2)-1);
    if (len2 > 0) {
        buf2[len2] = 0;
        return sys_strcmp(buf1, buf2) == 0;
    } else {
        // path might not be a symlink, so compare directly
        return sys_strcmp(buf1, path) == 0;
    }
}

class MemoryHide {
public:
    static inline std::map<std::string, uintptr_t> g_decoys;
    static inline std::map<uintptr_t, uintptr_t> g_page_decoys;
    static inline std::vector<MapEntry> g_backup_maps;
    static inline std::vector<std::pair<uintptr_t, uintptr_t>> g_self_ranges;
    static inline std::vector<std::pair<uintptr_t, uintptr_t>> g_trampoline_ranges;
    static inline std::string self_module_name;
    static inline std::string pid_str;
    static inline std::string real_status_path;
    static inline std::string real_maps_path;
    static inline std::string real_smaps_path;
    static inline std::map<int, struct sigaction> g_fake_sigactions;
    static inline bool g_seccomp_installed = false;
    using BacktraceFn = int (*)(void**, int);
    using BacktraceSymbolsFn = char** (*)(void* const*, int);
    using BacktraceSymbolsFdFn = void (*)(void* const*, int, int);
    using UnwindBacktraceFn = _Unwind_Reason_Code (*)(_Unwind_Trace_Fn, void*);
    using UnwindGetIpFn = _Unwind_Ptr (*)(struct _Unwind_Context*);
    using UnwindGetIpInfoFn = _Unwind_Ptr (*)(struct _Unwind_Context*, int*);

    static inline int (*orig_openat)(int, const char*, int, ...) = nullptr;
    static inline int (*orig_prctl)(int, unsigned long, unsigned long, unsigned long, unsigned long) = nullptr;
    static inline int (*orig_dl_iterate_phdr)(int (*)(struct dl_phdr_info*, size_t, void*), void*) = nullptr;
    static inline int (*orig_dladdr)(const void*, Dl_info*) = nullptr;
    static inline int (*orig_sigaction)(int, const struct sigaction*, struct sigaction*) = nullptr;
    static inline BacktraceFn orig_backtrace = nullptr;
    static inline BacktraceSymbolsFn orig_backtrace_symbols = nullptr;
    static inline BacktraceSymbolsFdFn orig_backtrace_symbols_fd = nullptr;
    static inline UnwindBacktraceFn orig_unwind_backtrace = nullptr;
    static inline UnwindGetIpFn orig_unwind_get_ip = nullptr;
    static inline UnwindGetIpInfoFn orig_unwind_get_ip_info = nullptr;

    static void AddUniqueRange(std::vector<std::pair<uintptr_t, uintptr_t>>& ranges, uintptr_t start, uintptr_t end) {
        if (start >= end) return;
        for (const auto& range : ranges) {
            if (range.first == start && range.second == end) return;
        }
        ranges.push_back({start, end});
    }

    static bool IsAddressInRanges(uintptr_t addr, const std::vector<std::pair<uintptr_t, uintptr_t>>& ranges) {
        for (const auto& range : ranges) {
            if (addr >= range.first && addr < range.second) return true;
        }
        return false;
    }

    static bool ShouldHideBacktraceAddress(uintptr_t addr) {
        return IsAddressInRanges(addr, g_self_ranges) || IsAddressInRanges(addr, g_trampoline_ranges);
    }

    static uintptr_t SanitizeBacktraceAddress(uintptr_t addr) {
        if (addr == 0) return 0;
        if (ShouldHideBacktraceAddress(addr)) return 0;
        return addr;
    }

    static size_t CompactSanitizedBacktraceBuffer(void** buffer, size_t count) {
        if (!buffer || count == 0) return 0;
        size_t write_index = 0;
        for (size_t read_index = 0; read_index < count; ++read_index) {
            uintptr_t sanitized = SanitizeBacktraceAddress((uintptr_t)buffer[read_index]);
            if (sanitized != 0) {
                buffer[write_index++] = (void*)sanitized;
            }
        }
        size_t kept = write_index;
        while (write_index < count) {
            buffer[write_index++] = nullptr;
        }
        return kept;
    }

    static size_t CopySanitizedBacktraceBuffer(void* const* source, void** dest, size_t count) {
        if (!source || !dest || count == 0) return 0;
        size_t write_index = 0;
        for (size_t read_index = 0; read_index < count; ++read_index) {
            uintptr_t sanitized = SanitizeBacktraceAddress((uintptr_t)source[read_index]);
            if (sanitized != 0) {
                dest[write_index++] = (void*)sanitized;
            }
        }
        size_t kept = write_index;
        while (write_index < count) {
            dest[write_index++] = nullptr;
        }
        return kept;
    }

    static size_t SanitizedIl2CppBacktrace(Il2CppMethodPointer* buffer, size_t maxSize) {
        if (!buffer || maxSize == 0) return 0;
        size_t depth = 0;
#if defined(__aarch64__)
        uintptr_t reg_x29;
        __asm__ __volatile__("mov %0, x29" : "=r"(reg_x29));
        while (reg_x29) {
            uintptr_t call_point = *(uintptr_t*)(reg_x29 + sizeof(uintptr_t));
            uintptr_t sanitized = SanitizeBacktraceAddress(call_point);
            if (sanitized != 0) {
                buffer[depth++] = reinterpret_cast<Il2CppMethodPointer>(sanitized);
                if (depth >= maxSize) return depth;
            }

            uintptr_t next_x29 = *(uintptr_t*)reg_x29;
            if (!next_x29 || next_x29 <= reg_x29 || (next_x29 & 0x7) ||
                !(next_x29 > 0x10000 && next_x29 < 0x100000000000ULL)) {
                break;
            }
            reg_x29 = next_x29;
        }
#endif
        return depth;
    }

    static void InstallIl2CppBacktraceOverride() {
        if (il2cpp_override_stack_backtrace) {
            il2cpp_override_stack_backtrace(SanitizedIl2CppBacktrace);
        }
    }

    static int My_backtrace(void** buffer, int size) {
        if (!orig_backtrace) return 0;
        int depth = orig_backtrace(buffer, size);
        if (depth <= 0 || !buffer) return depth;
        return (int)CompactSanitizedBacktraceBuffer(buffer, (size_t)depth);
    }

    static char** My_backtrace_symbols(void* const* buffer, int size) {
        if (!orig_backtrace_symbols) return nullptr;
        if (!buffer || size <= 0) return orig_backtrace_symbols(buffer, size);

        void* stack_buffer[128];
        void** sanitized_buffer = stack_buffer;
        std::vector<void*> heap_buffer;
        if ((size_t)size > (sizeof(stack_buffer) / sizeof(stack_buffer[0]))) {
            heap_buffer.resize((size_t)size);
            sanitized_buffer = heap_buffer.data();
        }

        int sanitized_size = (int)CopySanitizedBacktraceBuffer(buffer, sanitized_buffer, (size_t)size);
        return orig_backtrace_symbols(sanitized_buffer, sanitized_size);
    }

    static void My_backtrace_symbols_fd(void* const* buffer, int size, int fd) {
        if (!orig_backtrace_symbols_fd) return;
        if (!buffer || size <= 0) {
            orig_backtrace_symbols_fd(buffer, size, fd);
            return;
        }

        void* stack_buffer[128];
        void** sanitized_buffer = stack_buffer;
        std::vector<void*> heap_buffer;
        if ((size_t)size > (sizeof(stack_buffer) / sizeof(stack_buffer[0]))) {
            heap_buffer.resize((size_t)size);
            sanitized_buffer = heap_buffer.data();
        }

        int sanitized_size = (int)CopySanitizedBacktraceBuffer(buffer, sanitized_buffer, (size_t)size);
        orig_backtrace_symbols_fd(sanitized_buffer, sanitized_size, fd);
    }

    struct UnwindTraceCallbackData {
        _Unwind_Trace_Fn user_callback;
        void* user_data;
    };

    static _Unwind_Reason_Code SanitizingUnwindTraceCallback(struct _Unwind_Context* context, void* arg) {
        auto* callback_data = (UnwindTraceCallbackData*)arg;
        if (!callback_data || !callback_data->user_callback) return _URC_NO_REASON;

        uintptr_t ip = 0;
        if (orig_unwind_get_ip_info) {
            int ip_before_instruction = 0;
            ip = (uintptr_t)orig_unwind_get_ip_info(context, &ip_before_instruction);
        } else if (orig_unwind_get_ip) {
            ip = (uintptr_t)orig_unwind_get_ip(context);
        }

        if (ip != 0 && ShouldHideBacktraceAddress(ip)) return _URC_NO_REASON;
        return callback_data->user_callback(context, callback_data->user_data);
    }

    static _Unwind_Reason_Code My_unwind_backtrace(_Unwind_Trace_Fn trace, void* trace_argument) {
        if (!orig_unwind_backtrace) return _URC_END_OF_STACK;
        if (!trace || (!orig_unwind_get_ip && !orig_unwind_get_ip_info)) {
            return orig_unwind_backtrace(trace, trace_argument);
        }

        UnwindTraceCallbackData callback_data = {trace, trace_argument};
        return orig_unwind_backtrace(SanitizingUnwindTraceCallback, &callback_data);
    }

    static void InstallNativeBacktraceHooks(void* handle_libc) {
        if (!handle_libc) return;

        if (!orig_unwind_get_ip) {
            orig_unwind_get_ip = (UnwindGetIpFn)dlsym(handle_libc, "_Unwind_GetIP");
        }
        if (!orig_unwind_get_ip_info) {
            orig_unwind_get_ip_info = (UnwindGetIpInfoFn)dlsym(handle_libc, "_Unwind_GetIPInfo");
        }

        auto install_optional_hook = [&](const char* symbol, void* replacement, void** original) {
            void* target = dlsym(handle_libc, symbol);
            if (target) {
                InstallHook((uintptr_t)target, replacement, original, 0);
            }
        };

        install_optional_hook("backtrace", (void*)My_backtrace, (void**)&orig_backtrace);
        install_optional_hook("backtrace_symbols", (void*)My_backtrace_symbols, (void**)&orig_backtrace_symbols);
        install_optional_hook("backtrace_symbols_fd", (void*)My_backtrace_symbols_fd, (void**)&orig_backtrace_symbols_fd);
        if (orig_unwind_get_ip || orig_unwind_get_ip_info) {
            install_optional_hook("_Unwind_Backtrace", (void*)My_unwind_backtrace, (void**)&orig_unwind_backtrace);
        }
    }

    static int GetFakeStatusFD() {
        return SeccompHook::GetFakeStatusFD_SyscallLevel();
    }

    static int My_openat(int dirfd, const char *pathname, int flags, int mode) {
        if (pathname) {
            char full_path[PATH_MAX];
            if (dirfd == AT_FDCWD) {
                sys_strcpy(full_path, pathname);
            } else {
                char fd_path[64];
                sys_strcpy(fd_path, "/proc/self/fd/");
                char num[16];
                sys_itoa(dirfd, num, 10);
                sys_strcat(fd_path, num);
                int len = sys_readlinkat(AT_FDCWD, fd_path, full_path, sizeof(full_path)-1);
                if (len > 0) {
                    full_path[len] = 0;
                    sys_strcat(full_path, "/");
                    sys_strcat(full_path, pathname);
                } else {
                    full_path[0] = 0;
                }
            }
            
            if (full_path[0]) {
                 char link_target[PATH_MAX];
                 int len = sys_readlinkat(AT_FDCWD, full_path, link_target, sizeof(link_target)-1);
                 const char* final_path = full_path;
                 if (len > 0) {
                     link_target[len] = 0;
                     final_path = link_target;
                 }
                 
                 if (sys_strcmp(final_path, real_maps_path.c_str()) == 0) return SeccompHook::GetFakeMapsFD(false);
                 if (sys_strcmp(final_path, real_smaps_path.c_str()) == 0) return SeccompHook::GetFakeMapsFD(true);
                 if (sys_strcmp(final_path, real_status_path.c_str()) == 0) return GetFakeStatusFD();
                 // Block access to hidden entries in /proc/self/map_files/
                 if (sys_strstr(full_path, "/map_files/") && SeccompHook::IsHiddenMapFile(full_path)) {
                     errno = ENOENT;
                     return -1;
                 }
            }
        }
        return orig_openat(dirfd, pathname, flags, mode);
    }
    
    static int My_prctl(int option, unsigned long arg2, unsigned long arg3, unsigned long arg4, unsigned long arg5) {
        if (option == PR_GET_SECCOMP) return 2;
        if (option == PR_SET_SECCOMP) { return 0; }
        return orig_prctl(option, arg2, arg3, arg4, arg5);
    }

    static int My_sigaction(int signum, const struct sigaction* act, struct sigaction* oldact) {
        if (oldact) {
            if (g_fake_sigactions.count(signum)) {
                sys_memcpy(oldact, &g_fake_sigactions[signum], sizeof(struct sigaction));
            } else {
                if (!orig_sigaction) return -1;
                int ret = orig_sigaction(signum, nullptr, oldact);
                if (ret == 0) {
                    if (signum == SIGSEGV || signum == SIGSYS || signum == SIGILL) {
                         sys_memset(oldact, 0, sizeof(struct sigaction));
                         oldact->sa_handler = SIG_DFL;
                    }
                }
                if (ret != 0) return ret;
            }
        }
        if (act) {
            g_fake_sigactions[signum] = *act;
            if (signum == SIGSEGV) { ShadowHook::SetAppSignalHandler(SIGSEGV, act); return 0; }
            else if (signum == SIGILL) { ShadowHook::SetAppSignalHandler(SIGILL, act); return 0; }
            else if (signum == SIGSYS) { SeccompHook::SetAppSignalHandler(act); return 0; }
        }
        if (!act) return 0; 
        return orig_sigaction(signum, act, oldact);
    }

    struct CallbackData { int (*user_callback)(struct dl_phdr_info*, size_t, void*); void *user_data; };

    static int ProxyCallback(struct dl_phdr_info *info, size_t size, void *data) {
        CallbackData *cb_data = (CallbackData *)data;
        if (info && info->dlpi_name) {
            if (!self_module_name.empty() && sys_strstr(info->dlpi_name, self_module_name.c_str())) return 0;
            for (auto const &[name_key, decoy_addr] : g_decoys) {
                if (sys_strstr(info->dlpi_name, name_key.c_str())) {
                    if (decoy_addr != 0) {
                        struct dl_phdr_info decoy_info = *info;
                        decoy_info.dlpi_addr = (unsigned long long)decoy_addr;
                        decoy_info.dlpi_name = info->dlpi_name;
                        uintptr_t offset = (uintptr_t)info->dlpi_phdr - (uintptr_t)info->dlpi_addr;
                        decoy_info.dlpi_phdr = (const ElfW(Phdr)*)(decoy_addr + offset);
                        int ret = cb_data->user_callback(&decoy_info, size, cb_data->user_data);
                        if (ret != 0) return ret;
                    }
                    struct dl_phdr_info real_info = *info;
                    real_info.dlpi_name = ""; 
                    return cb_data->user_callback(&real_info, size, cb_data->user_data);
                }
            }
        }
        return cb_data->user_callback(info, size, cb_data->user_data);
    }

    static int My_dl_iterate_phdr(int (*callback)(struct dl_phdr_info*, size_t, void*), void *data) {
        if (!orig_dl_iterate_phdr) return 0;
        CallbackData cb_data = {callback, data};
        return orig_dl_iterate_phdr(ProxyCallback, &cb_data);
    }

    static int My_dladdr(const void *addr, Dl_info *info) {
        if (!orig_dladdr) return 0;
        uintptr_t uaddr = (uintptr_t)addr;
        if (ShouldHideBacktraceAddress(uaddr)) {
            if (info) sys_memset(info, 0, sizeof(Dl_info));
            return 0;
        }
        int ret = orig_dladdr(addr, info);
        if (ret != 0 && info && info->dli_fname) {
             for (auto const &[name, decoy_base] : g_decoys) {
                 if (sys_strstr(info->dli_fname, name.c_str())) {
                     info->dli_fbase = (void*)decoy_base; return 1;
                 }
             }
        }
        for (const auto& map : g_backup_maps) {
            if (uaddr >= map.start && uaddr < map.end) {
                for (auto const &[name, decoy_base] : g_decoys) {
                     if (sys_strstr(map.pathname.c_str(), name.c_str())) {
                         info->dli_fname = SeccompHook::g_real_paths[name].c_str();
                         info->dli_fbase = (void*)decoy_base;
                         info->dli_sname = nullptr; info->dli_saddr = nullptr;
                         return 1;
                     }
                }
            }
        }
        return ret;
    }

    static std::vector<MapEntry> ParseMaps() {
        std::vector<MapEntry> entries;
        AntiFileScanner scanner("/proc/self/maps");
        if (!scanner.isValid()) return entries;

        char line[1024];
        while (scanner.readLine(line, sizeof(line))) {
            MapEntry entry;
            char *p = line;
            char *endptr;
            
            entry.start = (uintptr_t)sys_strtoul_hex(p, &endptr);
            if (p == endptr) continue;
            p = endptr;
            if (*p == '-') p++;

            entry.end = (uintptr_t)sys_strtoul_hex(p, &endptr);
            if (p == endptr) continue;
            p = endptr;
            while (*p == ' ') p++;

            char perms[5];
            int i = 0;
            while (*p && *p != ' ' && i < 4) perms[i++] = *p++;
            perms[i] = 0;
            while (*p == ' ') p++;

            entry.perms = 0;
            if (perms[0] == 'r') entry.perms |= PROT_READ;
            if (perms[1] == 'w') entry.perms |= PROT_WRITE;
            if (perms[2] == 'x') entry.perms |= PROT_EXEC;

            entry.offset = (long)sys_strtoul_hex(p, &endptr);
            p = endptr;
            while (*p == ' ') p++;

            entry.dev_major = (int)sys_strtoul_hex(p, &endptr);
            p = endptr;
            if (*p == ':') p++;
            entry.dev_minor = (int)sys_strtoul_hex(p, &endptr);
            p = endptr;
            while (*p == ' ') p++;

            entry.inode = (long)sys_strtoul_dec(p, &endptr);
            p = endptr;
            while (*p == ' ') p++;

            while (*p == ' ') p++;
            char *path_start = p;
            while (*p && *p != '\n') p++;
            *p = 0;
            entry.pathname = path_start;

            entries.push_back(entry);
        }
        return entries;
    }

    static bool RemapLibrary(const char *lib_name) {
        LOGD("Starting RemapLibrary for %s", lib_name);
        auto maps = ParseMaps();
        std::vector<MapEntry> target_entries;
        std::string full_path;
        for (const auto &entry : maps) {
            if (entry.pathname.find(lib_name) != std::string::npos) {
                target_entries.push_back(entry);
                if (full_path.empty()) full_path = entry.pathname;
            }
        }
        if (target_entries.empty()) { return false; }
        SeccompHook::g_real_paths[lib_name] = full_path;
        int fd = sys_openat(AT_FDCWD, full_path.c_str(), O_RDONLY);
        if (fd < 0) { return false; }
        
        ElfW(Ehdr) ehdr;
        if (sys_pread64(fd, &ehdr, sizeof(ehdr), 0) != sizeof(ehdr)) { sys_close(fd); return false; }
        size_t phdr_size = ehdr.e_phnum * ehdr.e_phentsize;
        auto phdr_buf = std::vector<char>(phdr_size);
        if (sys_pread64(fd, phdr_buf.data(), phdr_size, ehdr.e_phoff) != phdr_size) { sys_close(fd); return false; }
        
        uintptr_t min_vaddr = UINTPTR_MAX, max_vaddr = 0;
        const ElfW(Phdr) *phdr = (const ElfW(Phdr) *)phdr_buf.data();
        for (int i = 0; i < ehdr.e_phnum; ++i) {
            if (phdr[i].p_type == PT_LOAD) {
                if (phdr[i].p_vaddr < min_vaddr) min_vaddr = phdr[i].p_vaddr;
                if (phdr[i].p_vaddr + phdr[i].p_memsz > max_vaddr) max_vaddr = phdr[i].p_vaddr + phdr[i].p_memsz;
            }
        }
        min_vaddr &= ~(PAGE_SIZE - 1);
        max_vaddr = (max_vaddr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
        size_t total_size = max_vaddr - min_vaddr;

        void *decoy_base = sys_mmap(nullptr, total_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (decoy_base == MAP_FAILED) { sys_close(fd); return false; }
        
        for (int i = 0; i < ehdr.e_phnum; ++i) {
            if (phdr[i].p_type == PT_LOAD) {
                uintptr_t seg_start = (uintptr_t)decoy_base + (phdr[i].p_vaddr - min_vaddr);
                uintptr_t map_start = seg_start & ~(PAGE_SIZE - 1);
                uintptr_t offset = phdr[i].p_offset & ~(PAGE_SIZE - 1);
                uintptr_t padding = seg_start - map_start;
                size_t map_len = (phdr[i].p_filesz + padding + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
                sys_mmap((void*)map_start, map_len, PROT_READ, MAP_PRIVATE | MAP_FIXED, fd, offset);
            }
        }
        g_decoys[lib_name] = (uintptr_t)decoy_base;

        for (const auto &entry : target_entries) {
            size_t len = entry.end - entry.start;
            void *temp_addr = sys_mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
            if (temp_addr == MAP_FAILED) continue;
            sys_memcpy(temp_addr, (void*)entry.start, len);
            if (sys_mprotect(temp_addr, len, entry.perms) != 0) { sys_munmap(temp_addr, len); continue; }
            g_backup_maps.push_back(entry);
            SeccompHook::g_hidden_ranges.push_back({entry.start, entry.end});
            void* new_addr = sys_mremap(temp_addr, len, len, MREMAP_MAYMOVE | MREMAP_FIXED, (void*)entry.start);
            if (new_addr == MAP_FAILED) { sys_munmap(temp_addr, len); }
            else { if (entry.perms & PROT_EXEC) __builtin___clear_cache((char*)entry.start, (char*)entry.start + len); }
        }
        sys_close(fd);
        LOGD("RemapLibrary completed successfully");
        return true;
    }

    static void HideSystemHooks(const std::vector<std::pair<const char*, const char*>>& targets) {
        std::set<uintptr_t> pages_to_hide;
        for (const auto& target : targets) {
            void* handle = dlopen(target.first, RTLD_NOW | RTLD_NOLOAD);
            if (handle) {
                void* addr = dlsym(handle, target.second);
                if (addr) pages_to_hide.insert(PAGE_START((uintptr_t)addr));
                dlclose(handle);
            }
        }
        for (uintptr_t page_addr : pages_to_hide) {
            void* decoy_page = sys_mmap(nullptr, PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
            if (decoy_page == MAP_FAILED) continue;
            sys_memcpy(decoy_page, (void*)page_addr, PAGE_SIZE);
            sys_mprotect(decoy_page, PAGE_SIZE, PROT_READ);
            g_page_decoys[page_addr] = (uintptr_t)decoy_page;
            
            void* temp_page = sys_mmap(nullptr, PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_SHARED, -1, 0);
            if (temp_page == MAP_FAILED) { sys_munmap(decoy_page, PAGE_SIZE); continue; }
            sys_memcpy(temp_page, (void*)page_addr, PAGE_SIZE);
            sys_mprotect(temp_page, PAGE_SIZE, PROT_READ | PROT_EXEC);
            
            void* remapped_addr = sys_mremap(temp_page, PAGE_SIZE, PAGE_SIZE, MREMAP_MAYMOVE | MREMAP_FIXED, (void*)page_addr);
            if (remapped_addr == MAP_FAILED) {
                sys_munmap(decoy_page, PAGE_SIZE); sys_munmap(temp_page, PAGE_SIZE);
            } else {
                sys_mprotect(remapped_addr, PAGE_SIZE, PROT_READ | PROT_EXEC);
                __builtin___clear_cache((char*)page_addr, (char*)page_addr + PAGE_SIZE);
                SeccompHook::g_hidden_ranges.push_back({page_addr, page_addr + PAGE_SIZE});
            }
        }
    }

    static void HideSelf() {
        uintptr_t addr = (uintptr_t)&HideSelf;
        auto maps = ParseMaps();
        std::string self_path;
        for(const auto& entry : maps) {
            if (addr >= entry.start && addr < entry.end) {
                self_path = entry.pathname;
                break;
            }
        }
        
        if (!self_path.empty()) {
            size_t last_slash = self_path.find_last_of('/');
            if (last_slash != std::string::npos) self_module_name = self_path.substr(last_slash + 1);
            else self_module_name = self_path;
            
            // Collect all segments first, then remap (we're executing from this module)
            std::vector<MapEntry> self_entries;
            for(const auto& entry : maps) {
                if(entry.pathname == self_path) {
                    self_entries.push_back(entry);
                }
            }
            
            // Remap each segment: file-backed → anonymous MAP_SHARED
            // IMPORTANT: Do NOT write to any module globals (g_hidden_ranges etc.)
            // between memcpy snapshot and mremap — the remap would overwrite the
            // modification with the stale snapshot. Collect ranges on stack first.
            std::vector<std::pair<uintptr_t, uintptr_t>> ranges_to_hide;
            ranges_to_hide.reserve(self_entries.size());

            for(const auto& entry : self_entries) {
                size_t len = entry.end - entry.start;
                void* temp_addr = sys_mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
                if (temp_addr == MAP_FAILED) {
                    ranges_to_hide.push_back({entry.start, entry.end});
                    continue;
                }
                sys_memcpy(temp_addr, (void*)entry.start, len);
                if (sys_mprotect(temp_addr, len, entry.perms) != 0) {
                    sys_munmap(temp_addr, len);
                    ranges_to_hide.push_back({entry.start, entry.end});
                    continue;
                }
                ranges_to_hide.push_back({entry.start, entry.end});
                void* new_addr = sys_mremap(temp_addr, len, len, MREMAP_MAYMOVE | MREMAP_FIXED, (void*)entry.start);
                if (new_addr == MAP_FAILED) {
                    sys_munmap(temp_addr, len);
                } else {
                    if (entry.perms & PROT_EXEC)
                        __builtin___clear_cache((char*)entry.start, (char*)entry.start + len);
                }
            }

            // Now all remaps are done — safe to modify module globals
            for (const auto& range : ranges_to_hide) {
                AddUniqueRange(g_self_ranges, range.first, range.second);
                SeccompHook::g_hidden_ranges.push_back(range);
            }
        }
    }

    static void InstallHook(uintptr_t target_addr, void* my_func, void** old_func_ptr, bool shadow_hook) {
        static bool shadow_hook_init = false;
        // Track anonymous executable pages to detect Dobby trampoline allocations
        static std::set<uintptr_t> known_anon_exec_pages;
        static bool trampoline_tracking_init = false;

        if (shadow_hook) {
            if(!shadow_hook_init) { ShadowHook::Init(); shadow_hook_init = true; }
            ShadowHook::InstallShadowHook(target_addr, my_func, old_func_ptr);
        } else {
            // Snapshot existing anonymous executable pages before first DobbyHook
            if (!trampoline_tracking_init) {
                trampoline_tracking_init = true;
                auto pre_maps = ParseMaps();
                for (const auto& entry : pre_maps) {
                    if (entry.pathname.empty() && (entry.perms & PROT_EXEC))
                        known_anon_exec_pages.insert(entry.start);
                }
            }

            // Save original bytes at hook entry point before Dobby patches them
            uint8_t pre_bytes[20];
            sys_memcpy(pre_bytes, (void*)target_addr, sizeof(pre_bytes));

            DobbyHook((void*)target_addr, my_func, old_func_ptr);

            // Determine exact Dobby patch size and record original bytes
            {
                uint8_t post_bytes[20];
                sys_memcpy(post_bytes, (void*)target_addr, sizeof(post_bytes));
                size_t patch_size = 0;
                for (size_t i = 0; i < sizeof(pre_bytes); i++) {
                    if (pre_bytes[i] != post_bytes[i]) patch_size = i + 1;
                }
                if (patch_size > 0) {
                    SeccompHook::HookBackup backup;
                    sys_memcpy(backup.original_bytes, pre_bytes, sizeof(pre_bytes));
                    backup.size = patch_size;
                    SeccompHook::g_hook_origbytes[target_addr] = backup;
                }
            }

            // Scan for new anonymous executable pages (Dobby trampoline pages)
            auto post_maps = ParseMaps();
            for (const auto& entry : post_maps) {
                if (entry.pathname.empty() && (entry.perms & PROT_EXEC)) {
                    if (known_anon_exec_pages.insert(entry.start).second) {
                        AddUniqueRange(g_trampoline_ranges, entry.start, entry.end);
                        SeccompHook::g_hidden_ranges.push_back({entry.start, entry.end});
                    }
                }
            }
        }
    }

    static void Init() {
        ShadowHook::Init();

        char pid_buf[32];
        sys_itoa(sys_getpid(), pid_buf, 10);
        pid_str = pid_buf;

        real_status_path = "/proc/"; real_status_path += pid_str; real_status_path += "/status";
        real_maps_path = "/proc/"; real_maps_path += pid_str; real_maps_path += "/maps";
        real_smaps_path = "/proc/"; real_smaps_path += pid_str; real_smaps_path += "/smaps";
        
        HideSelf();
        RemapLibrary("libil2cpp.so");
        
        std::vector<std::pair<const char*, const char*>> sys_hooks_to_install = {
            {"libc.so", "openat"}, {"libc.so", "prctl"},
            {"libdl.so", "dladdr"}, {"libdl.so", "dl_iterate_phdr"},
            {"libc.so", "sigaction"},
            {"libc.so", "backtrace"}, {"libc.so", "backtrace_symbols"},
            {"libc.so", "backtrace_symbols_fd"}, {"libc.so", "_Unwind_Backtrace"}
        };
        
        HideSystemHooks(sys_hooks_to_install);

        void *handle_libc = dlopen("libc.so", RTLD_NOW | RTLD_NOLOAD);
        void *handle_libdl = dlopen("libdl.so", RTLD_NOW | RTLD_NOLOAD);
        if (handle_libc && handle_libdl) {
            InstallHook((uintptr_t)dlsym(handle_libc, "openat"), (void*)My_openat, (void**)&orig_openat, 0);
            InstallHook((uintptr_t)dlsym(handle_libc, "prctl"), (void*)My_prctl, (void**)&orig_prctl, 0);
            InstallHook((uintptr_t)dlsym(handle_libdl, "dladdr"), (void*)My_dladdr, (void**)&orig_dladdr, 0);
            InstallHook((uintptr_t)dlsym(handle_libdl, "dl_iterate_phdr"), (void*)My_dl_iterate_phdr, (void**)&orig_dl_iterate_phdr, 0);
            InstallHook((uintptr_t)dlsym(handle_libc, "sigaction"), (void*)My_sigaction, (void**)&orig_sigaction, 0);
            InstallNativeBacktraceHooks(handle_libc);
        }
        InstallIl2CppBacktraceOverride();
        if (handle_libc) dlclose(handle_libc);
        if (handle_libdl) dlclose(handle_libdl);
    }

    static void FinalizeSeccomp() {
        if (g_seccomp_installed) return;
        std::sort(SeccompHook::g_hidden_ranges.begin(), SeccompHook::g_hidden_ranges.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
        SeccompHook::g_backup_maps = g_backup_maps;
        SeccompHook::g_page_decoys = g_page_decoys;
        SeccompHook::g_self_module_name = self_module_name;
        SeccompHook::Install(g_decoys, orig_sigaction);
        g_seccomp_installed = true;
    }
};
