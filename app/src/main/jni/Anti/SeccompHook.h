#pragma once

#include <sys/syscall.h>
#include <linux/seccomp.h>
#include <linux/filter.h>
#include <linux/audit.h>
#include <linux/signal.h>
#include <sys/ptrace.h>
#include <sys/ucontext.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h> 
#include <linux/prctl.h>
#include <signal.h>
#include <cerrno>

#include <vector>
#include <string>
#include <map>
#include <atomic>

#include "Includes/Logger.h"
#include "common.h"
#include "ShadowHook.h"
#include "Syscalls.h"

#ifndef __NR_memfd_create
#if defined(__aarch64__)
#define __NR_memfd_create 279
#define __NR_openat2 437
#define __NR_rt_sigaction 134
#define __NR_rt_sigprocmask 135
#elif defined(__arm__)
#define __NR_memfd_create 385
#define __NR_openat2 437
#define __NR_rt_sigaction 174
#define __NR_rt_sigprocmask 175
#endif
#endif

#ifndef __NR_readlinkat
#if defined(__aarch64__)
#define __NR_readlinkat 78
#define __NR_newfstatat 79
#define __NR_faccessat 48
#elif defined(__arm__)
#define __NR_readlinkat 332
#define __NR_newfstatat 334
#define __NR_faccessat 333
#endif
#endif
#ifndef __NR_mincore
#if defined(__aarch64__)
#define __NR_mincore 232
#elif defined(__arm__)
#define __NR_mincore 219
#endif
#endif
#ifndef __NR_fstat
#if defined(__aarch64__)
#define __NR_fstat 80
#elif defined(__arm__)
#define __NR_fstat 108
#endif
#endif
#ifndef __NR_pread64
#if defined(__aarch64__)
#define __NR_pread64 67
#define __NR_readv 65
#define __NR_preadv 69
#define __NR_process_vm_readv 270
#elif defined(__arm__)
#define __NR_pread64 180
#define __NR_readv 146
#define __NR_preadv 361
#define __NR_process_vm_readv 376
#endif
#endif
#ifndef __NR_futex
#if defined(__aarch64__)
#define __NR_futex 98
#elif defined(__arm__)
#define __NR_futex 240
#endif
#endif
#ifndef __NR_fstat64
#if defined(__arm__)
#define __NR_fstat64 197
#define __NR_fstatat64 327
#endif
#endif
#ifndef __NR_clock_gettime
#if defined(__aarch64__)
#define __NR_clock_gettime 113
#elif defined(__arm__)
#define __NR_clock_gettime 265
#endif
#endif
#ifndef __NR_getdents64
#if defined(__aarch64__)
#define __NR_getdents64 61
#elif defined(__arm__)
#define __NR_getdents64 217
#endif
#endif

#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

class SeccompHook {
public:
    static inline std::map<std::string, uintptr_t> g_decoys;
    static inline std::map<uintptr_t, uintptr_t> g_page_decoys;
    static inline std::map<std::string, std::string> g_real_paths;
    static inline std::vector<std::pair<uintptr_t, uintptr_t>> g_hidden_ranges;
    static inline std::vector<struct MapEntry> g_backup_maps;
    static inline std::string g_self_module_name;

    struct HookBackup {
        uint8_t original_bytes[20];
        size_t size;
    };
    static inline std::map<uintptr_t, HookBackup> g_hook_origbytes;
    static constexpr int MAX_HIDDEN_TIDS = 8;
    static inline std::atomic<pid_t> g_hidden_tids[MAX_HIDDEN_TIDS] = {};

    static void AddHiddenTid(pid_t tid) {
        for (int i = 0; i < MAX_HIDDEN_TIDS; i++) {
            pid_t expected = 0;
            if (g_hidden_tids[i].compare_exchange_strong(expected, tid, std::memory_order_release, std::memory_order_relaxed)) return;
        }
    }
    static void RemoveHiddenTid(pid_t tid) {
        for (int i = 0; i < MAX_HIDDEN_TIDS; i++) {
            pid_t expected = tid;
            if (g_hidden_tids[i].compare_exchange_strong(expected, 0, std::memory_order_release, std::memory_order_relaxed)) return;
        }
    }
    static bool IsHiddenTid(pid_t tid) {
        for (int i = 0; i < MAX_HIDDEN_TIDS; i++) {
            if (g_hidden_tids[i].load(std::memory_order_acquire) == tid) return true;
        }
        return false;
    }
    static bool HasHiddenTids() {
        for (int i = 0; i < MAX_HIDDEN_TIDS; i++) {
            if (g_hidden_tids[i].load(std::memory_order_acquire) != 0) return true;
        }
        return false;
    }

    static inline pid_t g_pid;
    static inline char g_pid_str_buf[32];
    static inline char g_pid_status_path_buf[64];
    static inline char g_pid_maps_path_buf[64];
    static inline char g_pid_smaps_path_buf[64];
    static inline char g_pid_task_path_buf[64];
    
    static inline struct sigaction g_app_sigaction_sys = {0};

    static void SetAppSignalHandler(const struct sigaction* act) {
        if (act) sys_memcpy(&g_app_sigaction_sys, act, sizeof(struct sigaction));
        else sys_memset(&g_app_sigaction_sys, 0, sizeof(struct sigaction));
    }

#if defined(__aarch64__)
    static __inline__ __attribute__((always_inline)) long sys_call_asm(long number, long a1 = 0, long a2 = 0, long a3 = 0, long a4 = 0, long a5 = 0, long a6 = 0) {
        long ret;
        register long x8 __asm__("x8") = number;
        register long x0 __asm__("x0") = a1; register long x1 __asm__("x1") = a2;
        register long x2 __asm__("x2") = a3; register long x3 __asm__("x3") = a4;
        register long x4 __asm__("x4") = a5; register long x5 __asm__("x5") = a6;
        __asm__ __volatile__ ("svc #0" : "=r"(x0) : "r"(x8), "0"(x0), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
        ret = x0;
        return ret;
    }
#elif defined(__arm__)
    static __inline__ __attribute__((always_inline)) long sys_call_asm(long number, long a1 = 0, long a2 = 0, long a3 = 0, long a4 = 0, long a5 = 0, long a6 = 0) {
        long ret;
        register long r7 __asm__("r7") = number;
        register long r0 __asm__("r0") = a1; register long r1 __asm__("r1") = a2;
        register long r2 __asm__("r2") = a3; register long r3 __asm__("r3") = a4;
        register long r4 __asm__("r4") = a5; register long r5 __asm__("r5") = a6;
        __asm__ __volatile__ ("svc #0" : "=r"(r0) : "r"(r7), "0"(r0), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory", "cc");
        ret = r0;
        return ret;
    }
#endif

    static constexpr int SECMAGIC = 0x12345678;

    static void advance_pc(ucontext_t* ctx) {
#if defined(__aarch64__)
        ctx->uc_mcontext.pc += 4;
#elif defined(__arm__)
        if (ctx->uc_mcontext.arm_cpsr & (1 << 5)) ctx->uc_mcontext.arm_pc += 2;
        else ctx->uc_mcontext.arm_pc += 4;
#endif
    }
    
    static int GetFakeStatusFD_SyscallLevel() {
        int fd = anti_raw_syscall(__NR_memfd_create, (long)"fake_status", MFD_CLOEXEC, 0, 0, 0, SECMAGIC);
        if (fd < 0) return -1;
        int real_fd = anti_raw_syscall(__NR_openat, AT_FDCWD, (long)"/proc/self/status", O_RDONLY, 0, 0, SECMAGIC);
        if (real_fd >= 0) {
            char buf[4096];
            long n = anti_raw_syscall(__NR_read, real_fd, (long)buf, sizeof(buf) - 1, 0, 0, SECMAGIC);
            anti_raw_syscall(__NR_close, real_fd, 0, 0, 0, 0, SECMAGIC);
            if (n > 0) {
                buf[n] = 0;
                char* pos = sys_strstr(buf, "Seccomp_filters:");
                if (pos) {
                    char* end = sys_strchr(pos, '\n');
                    if(end) {
                        const char* replacement = "Seccomp_filters:\t1";
                        size_t replacement_len = 18; 
                        sys_memmove(pos + replacement_len, end, sys_strlen(end) + 1);
                        sys_memcpy(pos, replacement, replacement_len);
                    }
                }
                anti_raw_syscall(__NR_write, fd, (long)buf, sys_strlen(buf), 0, 0, SECMAGIC);
            }
        }
        anti_raw_syscall(__NR_lseek, fd, 0, SEEK_SET, 0, 0, SECMAGIC);
        return fd;
    }

    static void SanitizeBuffer(void* buffer, uintptr_t remote_addr, size_t size) {
        if (!buffer || size == 0) return;
        uintptr_t read_start = remote_addr;
        uintptr_t read_end = remote_addr + size;
        for (const auto& hidden_range : g_hidden_ranges) {
            uintptr_t overlap_start = (read_start > hidden_range.first) ? read_start : hidden_range.first;
            uintptr_t overlap_end = (read_end < hidden_range.second) ? read_end : hidden_range.second;
            if (overlap_start < overlap_end) {
                if (g_page_decoys.count(hidden_range.first)) {
                    uintptr_t decoy_page_addr = g_page_decoys[hidden_range.first];
                    void* source_in_decoy = (void*)(decoy_page_addr + (overlap_start - hidden_range.first));
                    void* dest_in_buffer = (void*)((uintptr_t)buffer + (overlap_start - read_start));
                    size_t overlap_size = overlap_end - overlap_start;
                    sys_memcpy(dest_in_buffer, source_in_decoy, overlap_size);
                } else {
                    for (const auto& backed_map : g_backup_maps) {
                        if (overlap_start >= backed_map.start && overlap_start < backed_map.end) {
                            for (const auto& [name, decoy_base] : g_decoys) {
                                if (backed_map.pathname.find(name) != std::string::npos) {
                                    uintptr_t module_base = 0;
                                    for (const auto& bm : g_backup_maps) {
                                        if (bm.pathname.find(name) != std::string::npos) {
                                            module_base = bm.start;
                                            break;
                                        }
                                    }
                                    if (module_base > 0) {
                                        uintptr_t offset_in_module = overlap_start - module_base;
                                        void* source_in_decoy = (void*)(decoy_base + offset_in_module);
                                        void* dest_in_buffer = (void*)((uintptr_t)buffer + (overlap_start - read_start));
                                        size_t overlap_size = overlap_end - overlap_start;
                                        sys_memcpy(dest_in_buffer, source_in_decoy, overlap_size);
                                    }
                                }
                            }
                            break;
                        }
                    }
                }
            }
        }
        // Restore original bytes at Dobby hook entry points (precise per-hook backup)
        // This runs AFTER hidden-range sanitization so it takes precedence for patched bytes
        for (const auto& [hook_addr, backup] : g_hook_origbytes) {
            uintptr_t hook_end = hook_addr + backup.size;
            uintptr_t overlap_start = (read_start > hook_addr) ? read_start : hook_addr;
            uintptr_t overlap_end = (read_end < hook_end) ? read_end : hook_end;
            if (overlap_start < overlap_end) {
                void* dest = (void*)((uintptr_t)buffer + (overlap_start - read_start));
                const void* src = (const void*)(backup.original_bytes + (overlap_start - hook_addr));
                sys_memcpy(dest, src, overlap_end - overlap_start);
            }
        }
    }
    
    static uintptr_t ParseHex(const char*& p) {
        uintptr_t val = 0;
        while(*p) {
            char c = *p;
            if (c >= '0' && c <= '9') val = (val << 4) | (c - '0');
            else if (c >= 'a' && c <= 'f') val = (val << 4) | (c - 'a' + 10);
            else break;
            p++;
        }
        return val;
    }
    
    static void ProcessAndWriteLine(int out_fd, char* line) {
        uintptr_t start = 0, end = 0;
        const char* p = line;
        if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')) {
             const char* temp = p; start = ParseHex(temp);
             if (*temp == '-') { temp++; end = ParseHex(temp); }
             else { start = 0; end = 0; }
        }
        if (start != 0) {
            for (const auto& range : g_hidden_ranges) {
                if (start >= range.first && start < range.second) return;
            }
            for (const auto& [name, decoy_addr] : g_decoys) {
                if (start >= decoy_addr && start < decoy_addr + 0x20000000) return;
            }
            for (const auto& [page_start, decoy_addr] : g_page_decoys) {
                if (start == decoy_addr) return;
            }
        }
        sys_call_asm(__NR_write, out_fd, (long)line, sys_strlen(line), 0, 0, SECMAGIC);
    }

    static void GenerateSanitizedMapsToFD(int out_fd, bool is_smaps) {
        const char* path = is_smaps ? "/proc/self/smaps" : "/proc/self/maps";
        int in_fd = sys_call_asm(__NR_openat, AT_FDCWD, (long)path, O_RDONLY | O_CLOEXEC, 0, 0, SECMAGIC);
        if (in_fd < 0) return;
        char buf[1024], line[512];
        int line_pos = 0;
        while(true) {
            long nread = sys_call_asm(__NR_read, in_fd, (long)buf, sizeof(buf), 0, 0, SECMAGIC);
            if (nread <= 0) break;
            for(int i = 0; i < nread; i++) {
                if (buf[i] == '\n') {
                    if (line_pos < sizeof(line) -1) line[line_pos++] = '\n';
                    line[line_pos] = '\0';
                    ProcessAndWriteLine(out_fd, line);
                    line_pos = 0;
                } else if (line_pos < sizeof(line) - 1) {
                    line[line_pos++] = buf[i];
                }
            }
        }
        if (line_pos > 0) { line[line_pos] = '\0'; ProcessAndWriteLine(out_fd, line); }
        sys_call_asm(__NR_close, in_fd, 0, 0, 0, 0, SECMAGIC);
    }
    
    static int GetFakeMapsFD(bool is_smaps) {
        int fd = sys_call_asm(__NR_memfd_create, (long)(is_smaps ? "fake_smaps" : "fake_maps"), MFD_CLOEXEC, 0, 0, 0, SECMAGIC);
        if (fd >= 0) {
            GenerateSanitizedMapsToFD(fd, is_smaps);
            sys_call_asm(__NR_lseek, fd, 0, SEEK_SET, 0, 0, SECMAGIC);
        }
        return fd;
    }

    // Check if a /proc/self/map_files/<start>-<end> path corresponds to a hidden memory range
    static bool IsHiddenMapFile(const char* pathname) {
        const char* mf = sys_strstr(pathname, "/map_files/");
        if (!mf) return false;
        const char* addr_str = mf + 11;
        char* endptr;
        uintptr_t start = sys_strtoul_hex(addr_str, &endptr);
        if (!endptr || *endptr != '-') return false;
        endptr++;
        uintptr_t end = sys_strtoul_hex(endptr, &endptr);
        if (start >= end) return false;
        for (const auto& range : g_hidden_ranges) {
            if (start < range.second && end > range.first) return true;
        }
        return false;
    }

    // Check if a path references a hidden module
    static bool IsPathHidden(const char* pathname) {
        if (!pathname || g_self_module_name.empty()) return false;
        return sys_strstr(pathname, g_self_module_name.c_str()) != nullptr;
    }

    static bool PathEqualsOrSlash(const char* pathname, const char* expected) {
        if (!pathname || !expected) return false;
        if (sys_strcmp(pathname, expected) == 0) return true;
        size_t expected_len = sys_strlen(expected);
        return sys_strncmp(pathname, expected, expected_len) == 0 &&
               pathname[expected_len] == '/' &&
               pathname[expected_len + 1] == '\0';
    }

    static bool IsSelfMapsPath(const char* pathname) {
        return PathEqualsOrSlash(pathname, "/proc/self/maps") ||
               PathEqualsOrSlash(pathname, g_pid_maps_path_buf);
    }

    static bool IsSelfSmapsPath(const char* pathname) {
        return PathEqualsOrSlash(pathname, "/proc/self/smaps") ||
               PathEqualsOrSlash(pathname, g_pid_smaps_path_buf);
    }

    static bool IsSelfStatusPath(const char* pathname) {
        return PathEqualsOrSlash(pathname, "/proc/self/status") ||
               PathEqualsOrSlash(pathname, g_pid_status_path_buf);
    }

    static bool IsSelfTaskDirPath(const char* pathname) {
        return PathEqualsOrSlash(pathname, "/proc/self/task") ||
               PathEqualsOrSlash(pathname, g_pid_task_path_buf);
    }

    // Kernel dirent64 layout for getdents64 filtering
    struct anti_linux_dirent64 {
        uint64_t d_ino;
        int64_t  d_off;
        uint16_t d_reclen;
        uint8_t  d_type;
        char     d_name[];
    };

    // Filter hidden TID entries from getdents64 buffer (/proc/*/task/ directories)
    static long FilterTaskDirents(char* buf, long size) {
        char* src = buf;
        char* dst = buf;
        char* end = buf + size;
        while (src < end) {
            auto* d = (anti_linux_dirent64*)src;
            if (d->d_reclen == 0 || src + d->d_reclen > end) break;
            bool hide = false;
            char* endptr;
            unsigned long tid = sys_strtoul_dec(d->d_name, &endptr);
            if (endptr != d->d_name && *endptr == '\0') {
                if (IsHiddenTid((pid_t)tid)) hide = true;
            }
            if (!hide) {
                if (dst != src) sys_memmove(dst, src, d->d_reclen);
                dst += d->d_reclen;
            }
            src += d->d_reclen;
        }
        return (long)(dst - buf);
    }

    static long EmulateSelfProcessVmReadv(pid_t pid,
                                          const struct iovec* local_iov, unsigned long liovcnt,
                                          const struct iovec* remote_iov, unsigned long riovcnt,
                                          unsigned long flags) {
        if (flags != 0) return -EINVAL;
        if (pid != g_pid) return -EPERM;
        if (!local_iov || !remote_iov) return -EFAULT;
        if (liovcnt == 0 || riovcnt == 0) return 0;
        if (liovcnt > 1024 || riovcnt > 1024) return -EINVAL;

        unsigned long li = 0, ri = 0;
        size_t l_off = 0, r_off = 0;
        size_t total = 0;

        while (li < liovcnt && ri < riovcnt) {
            const struct iovec* l = &local_iov[li];
            const struct iovec* r = &remote_iov[ri];

            if (l_off >= l->iov_len) { li++; l_off = 0; continue; }
            if (r_off >= r->iov_len) { ri++; r_off = 0; continue; }

            if ((l->iov_base == nullptr && l->iov_len != 0) ||
                (r->iov_base == nullptr && r->iov_len != 0)) {
                return total > 0 ? (long)total : -EFAULT;
            }

            size_t l_avail = l->iov_len - l_off;
            size_t r_avail = r->iov_len - r_off;
            size_t chunk = l_avail < r_avail ? l_avail : r_avail;
            if (chunk == 0) {
                if (l_avail == 0) { li++; l_off = 0; }
                if (r_avail == 0) { ri++; r_off = 0; }
                continue;
            }

            uintptr_t remote_addr = (uintptr_t)r->iov_base + r_off;
            void* local_buf = (void*)((uintptr_t)l->iov_base + l_off);
            sys_memmove(local_buf, (const void*)remote_addr, chunk);
            SanitizeBuffer(local_buf, remote_addr, chunk);

            total += chunk;
            l_off += chunk;
            r_off += chunk;
        }

        return (long)total;
    }

    static void SigSysHandler(int sig, siginfo_t* info, void *context) {
        ucontext_t *ctx = (ucontext_t *)context;
#if defined(__aarch64__)
        int syscall_nr = ctx->uc_mcontext.regs[8];
        long arg0=ctx->uc_mcontext.regs[0], arg1=ctx->uc_mcontext.regs[1], arg2=ctx->uc_mcontext.regs[2];
        long arg3=ctx->uc_mcontext.regs[3], arg4=ctx->uc_mcontext.regs[4], arg5=ctx->uc_mcontext.regs[5];
#elif defined(__arm__)
        int syscall_nr = ctx->uc_mcontext.arm_r7;
        long arg0=ctx->uc_mcontext.arm_r0, arg1=ctx->uc_mcontext.arm_r1, arg2=ctx->uc_mcontext.arm_r2;
        long arg3=ctx->uc_mcontext.arm_r3, arg4=ctx->uc_mcontext.arm_r4, arg5=ctx->uc_mcontext.arm_r5;
#endif

        if (syscall_nr == __NR_rt_sigaction) {
            int signum = (int)arg0;
            const struct sigaction* act = (const struct sigaction*)arg1;
            struct sigaction* oldact = (struct sigaction*)arg2;

            if (signum == SIGSEGV || signum == SIGSYS || signum == SIGILL) {
                if (oldact) {
                    sys_memset(oldact, 0, sizeof(struct sigaction));
                    oldact->sa_handler = SIG_DFL;
                }
                if (act) {
                    if (signum == SIGSEGV || signum == SIGILL) ShadowHook::SetAppSignalHandler(signum, act);
                    else if (signum == SIGSYS) SeccompHook::SetAppSignalHandler(act);
                }
                // Fake Success
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = 0;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = 0;
#endif
                advance_pc(ctx); return;
            } else {
                long ret = anti_raw_syscall(__NR_rt_sigaction, arg0, arg1, arg2, arg3, 0, SECMAGIC);
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = ret;
#endif
                advance_pc(ctx); return;
            }
        }

        if (syscall_nr == __NR_rt_sigprocmask) {
            int how = (int)arg0;
            sigset_t* set = (sigset_t*)arg1;
            sigset_t* oldset = (sigset_t*)arg2;
            size_t sigsetsize = (size_t)arg3;

            // Strict check before memory access to prevent segfault in handler
            if (set && (how == SIG_BLOCK || how == SIG_SETMASK) && sigsetsize <= sizeof(sigset_t)) {
                sigset_t safe_set;
                sys_memcpy(&safe_set, set, sigsetsize);
                sigdelset(&safe_set, SIGSEGV);
                sigdelset(&safe_set, SIGSYS);
                sigdelset(&safe_set, SIGILL);
                long ret = anti_raw_syscall(__NR_rt_sigprocmask, how, (long)&safe_set, (long)oldset, sigsetsize, 0, SECMAGIC);
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = ret;
#endif
                advance_pc(ctx); return;
            } else {
                long ret = anti_raw_syscall(__NR_rt_sigprocmask, arg0, arg1, arg2, arg3, 0, SECMAGIC);
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = ret;
#endif
                advance_pc(ctx); return;
            }
        }

        if (syscall_nr == __NR_openat || syscall_nr == __NR_openat2) {
            const char* pathname = (const char*)arg1;
            if (pathname) {
                if (IsSelfMapsPath(pathname) || IsSelfSmapsPath(pathname)) {
                    int fd = GetFakeMapsFD(IsSelfSmapsPath(pathname));
#if defined(__aarch64__)
                    ctx->uc_mcontext.regs[0] = fd;
#elif defined(__arm__)
                    ctx->uc_mcontext.arm_r0 = fd;
#endif
                    advance_pc(ctx); return;
                }
                if (IsSelfStatusPath(pathname)) {
                    int fd = GetFakeStatusFD_SyscallLevel();
#if defined(__aarch64__)
                    ctx->uc_mcontext.regs[0] = fd;
#elif defined(__arm__)
                    ctx->uc_mcontext.arm_r0 = fd;
#endif
                    advance_pc(ctx); return;
                }
                // Block access to hidden entries in /proc/self/map_files/
                if (IsHiddenMapFile(pathname)) {
#if defined(__aarch64__)
                    ctx->uc_mcontext.regs[0] = -ENOENT;
#elif defined(__arm__)
                    ctx->uc_mcontext.arm_r0 = -ENOENT;
#endif
                    advance_pc(ctx); return;
                }
            }
        }

        // faccessat(dirfd, pathname, mode, flags) — block access checks for hidden modules
        if (syscall_nr == __NR_faccessat) {
            const char* pathname = (const char*)arg1;
            if (pathname && (IsPathHidden(pathname) || IsHiddenMapFile(pathname))) {
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = -ENOENT;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = -ENOENT;
#endif
                advance_pc(ctx); return;
            }
        }
        
        if (syscall_nr == __NR_prctl) {
            if ((int)arg0 == PR_GET_SECCOMP) {
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = 2;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = 2;
#endif
                advance_pc(ctx); return;
            }
            if ((int)arg0 == PR_SET_SECCOMP) {
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = 0;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = 0;
#endif
                advance_pc(ctx); return;
            }
        }

        // mincore(addr, length, vec) — fake resident status for hidden ranges
        if (syscall_nr == __NR_mincore) {
            long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
            if (ret == 0 && arg2 != 0) {
                uintptr_t query_start = (uintptr_t)arg0;
                size_t query_len = (size_t)arg1;
                unsigned char* vec = (unsigned char*)arg2;
                size_t num_pages = (query_len + PAGE_SIZE - 1) / PAGE_SIZE;
                for (size_t i = 0; i < num_pages; ++i) {
                    uintptr_t page_addr = query_start + i * PAGE_SIZE;
                    for (const auto& range : g_hidden_ranges) {
                        if (page_addr >= range.first && page_addr < range.second) {
                            vec[i] |= 1; // mark as resident
                            break;
                        }
                    }
                }
            }
#if defined(__aarch64__)
            ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
            ctx->uc_mcontext.arm_r0 = ret;
#endif
            advance_pc(ctx); return;
        }

        // process_vm_readv(pid, local_iov, liovcnt, remote_iov, riovcnt, flags)
        // args: arg0=pid, arg1=local_iov, arg2=liovcnt, arg3=remote_iov, arg4=riovcnt
        if (syscall_nr == __NR_process_vm_readv) {
            long ret = EmulateSelfProcessVmReadv((pid_t)arg0,
                                                (const struct iovec*)arg1, (unsigned long)arg2,
                                                (const struct iovec*)arg3, (unsigned long)arg4,
                                                (unsigned long)arg5);
#if defined(__aarch64__)
            ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
            ctx->uc_mcontext.arm_r0 = ret;
#endif
            advance_pc(ctx); return;
        }

        if (syscall_nr == __NR_pread64 || syscall_nr == __NR_readv || syscall_nr == __NR_preadv) {
            char fd_path[64], link_buf[256];
            sys_strcpy(fd_path, "/proc/self/fd/");
            char num[16];
            sys_itoa(arg0, num, 10);
            sys_strcat(fd_path, num);
            
            long len = sys_call_asm(__NR_readlinkat, AT_FDCWD, (long)fd_path, (long)link_buf, sizeof(link_buf)-1, 0, SECMAGIC);
            if (len > 0) {
                link_buf[len] = '\0';
                bool is_mem = false;
                if (len >= 4 && sys_strcmp(link_buf + len - 4, "/mem") == 0) {
                    if (sys_strstr(link_buf, "/proc/")) is_mem = true;
                }
                if (is_mem) {
                    long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
                    if (ret > 0) {
                        if (syscall_nr == __NR_pread64) {
                            SanitizeBuffer((void*)arg1, (uintptr_t)arg3, ret);
                        } else {
                            int iovcnt = (int)arg2;
                            struct iovec* iov = (struct iovec*)arg1;
                            off_t base_offset = (syscall_nr == __NR_preadv) ? (off_t)arg3 : 0;
                            size_t total_read = ret;
                            for (int i = 0; i < iovcnt && total_read > 0; ++i) {
                                size_t bytes_to_sanitize = (size_t)total_read < iov[i].iov_len ? (size_t)total_read : iov[i].iov_len;
                                SanitizeBuffer(iov[i].iov_base, base_offset, bytes_to_sanitize);
                                if (syscall_nr == __NR_preadv) base_offset += bytes_to_sanitize;
                                total_read -= bytes_to_sanitize;
                            }
                        }
                    }
#if defined(__aarch64__)
                    ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
                    ctx->uc_mcontext.arm_r0 = ret;
#endif
                    advance_pc(ctx); return;
                }
            }
        }

        if (syscall_nr == __NR_readlinkat) {
            // Block readlinkat on hidden map_files entries
            const char* rl_pathname = (const char*)arg1;
            if (rl_pathname && IsHiddenMapFile(rl_pathname)) {
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = -ENOENT;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = -ENOENT;
#endif
                advance_pc(ctx); return;
            }

            long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
            if (ret > 0 && arg2 != 0 && (size_t)arg3 > 0) {
                char* buf = (char*)arg2;
                size_t bufsiz = (size_t)arg3;
                if (ret < bufsiz) buf[ret] = '\0'; else buf[bufsiz - 1] = '\0';
                if (sys_strstr(buf, "fake_maps")) { const char* new_path = "/proc/self/maps"; sys_strncpy(buf, new_path, bufsiz - 1); ret = sys_strlen(new_path); }
                else if (sys_strstr(buf, "fake_smaps")) { const char* new_path = "/proc/self/smaps"; sys_strncpy(buf, new_path, bufsiz - 1); ret = sys_strlen(new_path); }
                // Hide self module path from fd/exe readlinkat results
                else if (IsPathHidden(buf)) { ret = -ENOENT; }
            }
#if defined(__aarch64__)
            ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
            ctx->uc_mcontext.arm_r0 = ret;
#endif
            advance_pc(ctx); return;
        }

        if (syscall_nr == __NR_fstat || syscall_nr == __NR_newfstatat
#if defined(__arm__)
            || syscall_nr == __NR_fstat64 || syscall_nr == __NR_fstatat64
#endif
        ) {
            bool is_fake = false;
            if (syscall_nr == __NR_fstat
#if defined(__arm__)
                || syscall_nr == __NR_fstat64
#endif
            ) {
                char fd_path[64], link_buf[256];
                sys_strcpy(fd_path, "/proc/self/fd/");
                char num[16];
                sys_itoa(arg0, num, 10);
                sys_strcat(fd_path, num);
                
                long len = sys_call_asm(__NR_readlinkat, AT_FDCWD, (long)fd_path, (long)link_buf, sizeof(link_buf) - 1, 0, SECMAGIC);
                if (len > 0) { link_buf[len] = '\0'; if (sys_strstr(link_buf, "fake_")) is_fake = true; }
            }
            if (is_fake) {
                long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
                if (ret == 0) {
                    void* buf = nullptr;
                    bool is_stat64 = false;
                    if (syscall_nr == __NR_fstat) { buf = (void*)arg1; }
                    else if (syscall_nr == __NR_newfstatat) { buf = (void*)arg2; }
#if defined(__arm__)
                    else if (syscall_nr == __NR_fstat64) { buf = (void*)arg1; is_stat64 = true; }
                    else if (syscall_nr == __NR_fstatat64) { buf = (void*)arg2; is_stat64 = true; }
#endif
                    if (buf) {
#if defined(__arm__)
                        if (is_stat64) { struct stat64* sb = (struct stat64*)buf; sb->st_size = 0; sb->st_mode = S_IFREG | 0444; }
                        else { struct stat* sb = (struct stat*)buf; sb->st_size = 0; sb->st_mode = S_IFREG | 0444; }
#else
                        struct stat* sb = (struct stat*)buf; sb->st_size = 0; sb->st_mode = S_IFREG | 0444;
#endif
                    }
                }
#if defined(__aarch64__)
                ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
                ctx->uc_mcontext.arm_r0 = ret;
#endif
                advance_pc(ctx); return;
            }
        }

        // getdents64 — filter hidden thread TIDs from /proc/self/task/ listing
        if (syscall_nr == __NR_getdents64) {
            long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
            if (ret > 0 && HasHiddenTids()) {
                char fd_path[64], link_buf[256];
                sys_strcpy(fd_path, "/proc/self/fd/");
                char num[16];
                sys_itoa(arg0, num, 10);
                sys_strcat(fd_path, num);
                long len = sys_call_asm(__NR_readlinkat, AT_FDCWD, (long)fd_path, (long)link_buf, sizeof(link_buf)-1, 0, SECMAGIC);
                if (len > 0) {
                    link_buf[len] = '\0';
                    if (IsSelfTaskDirPath(link_buf)) {
                        ret = FilterTaskDirents((char*)arg1, ret);
                    }
                }
            }
#if defined(__aarch64__)
            ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
            ctx->uc_mcontext.arm_r0 = ret;
#endif
            advance_pc(ctx); return;
        }

        long ret = sys_call_asm(syscall_nr, arg0, arg1, arg2, arg3, arg4, SECMAGIC);
#if defined(__aarch64__)
        ctx->uc_mcontext.regs[0] = ret;
#elif defined(__arm__)
        ctx->uc_mcontext.arm_r0 = ret;
#endif
        advance_pc(ctx);
    }

    static void Install(const std::map<std::string, uintptr_t>& decoys, int (*orig_sigaction_func)(int, const struct sigaction*, struct sigaction*)) {
        g_pid = getpid();
        snprintf(g_pid_str_buf, sizeof(g_pid_str_buf), "%d", g_pid);
        snprintf(g_pid_status_path_buf, sizeof(g_pid_status_path_buf), "/proc/%d/status", g_pid);
        snprintf(g_pid_maps_path_buf, sizeof(g_pid_maps_path_buf), "/proc/%d/maps", g_pid);
        snprintf(g_pid_smaps_path_buf, sizeof(g_pid_smaps_path_buf), "/proc/%d/smaps", g_pid);
        snprintf(g_pid_task_path_buf, sizeof(g_pid_task_path_buf), "/proc/%d/task", g_pid);
        g_decoys = decoys;
        
        struct sigaction sa = {};
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        sa.sa_sigaction = SigSysHandler;
        
        if (orig_sigaction_func) {
            orig_sigaction_func(SIGSYS, &sa, NULL);
        } else {
            sys_call_asm(__NR_rt_sigaction, SIGSYS, (long)&sa, 0, sizeof(sigset_t), 0, 0);
        }

        struct sock_filter filter[] = {
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[5])),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SECMAGIC, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),

            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),

            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_clock_gettime, 0, 1), BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_futex, 0, 1),         BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),

            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_openat, 0, 1),      BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_openat2, 0, 1),     BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_prctl, 0, 1),       BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_readlinkat, 0, 1),  BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_newfstatat, 0, 1),  BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_fstat, 0, 1),       BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_faccessat, 0, 1),   BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_mincore, 0, 1),     BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_pread64, 0, 1),     BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_readv, 0, 1),       BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_preadv, 0, 1),      BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_process_vm_readv, 0, 1), BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_rt_sigaction, 0, 1),BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_rt_sigprocmask, 0, 1),BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_getdents64, 0, 1),  BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),

#if defined(__arm__)
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_fstat64, 0, 1),     BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_fstatat64, 0, 1),   BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_TRAP),
#endif
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        };
        
        struct sock_fprog prog = { (unsigned short)(sizeof(filter)/sizeof(filter[0])), filter };
        
        if (sys_call_asm(__NR_prctl, PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0, SECMAGIC) == 0) {
            if (sys_call_asm(__NR_prctl, PR_SET_SECCOMP, SECCOMP_MODE_FILTER, (long)&prog, 0, 0, SECMAGIC) != 0) {
                LOGD("Failed to install Seccomp filter");
            }
        }
    }
};