#pragma once

#include <unistd.h>
#include <sys/types.h>
#include <cstdint>
#include <cstddef>
#include <fcntl.h>

// ARM64 system call numbers
#ifndef __NR_openat
#define __NR_openat 56
#endif
#ifndef __NR_close
#define __NR_close 57
#endif
#ifndef __NR_read
#define __NR_read 63
#endif
#ifndef __NR_write
#define __NR_write 64
#endif
#ifndef __NR_lseek
#define __NR_lseek 62
#endif
#ifndef __NR_munmap
#define __NR_munmap 215
#endif
#ifndef __NR_mmap
#define __NR_mmap 222
#endif
#ifndef __NR_mprotect
#define __NR_mprotect 226
#endif
#ifndef __NR_mincore
#define __NR_mincore 232
#endif
#ifndef __NR_madvise
#define __NR_madvise 233
#endif
#ifndef __NR_getpid
#define __NR_getpid 172
#endif
#ifndef __NR_process_vm_readv
#define __NR_process_vm_readv 270
#endif
#ifndef __NR_process_vm_writev
#define __NR_process_vm_writev 271
#endif

#define FORCE_INLINE __attribute__((always_inline)) static inline

#ifdef __aarch64__

FORCE_INLINE long raw_syscall(long __number, long __arg1 = 0, long __arg2 = 0, long __arg3 = 0, long __arg4 = 0, long __arg5 = 0, long __arg6 = 0) {
    long __res;
    register long __x0 __asm__("x0") = __arg1;
    register long __x1 __asm__("x1") = __arg2;
    register long __x2 __asm__("x2") = __arg3;
    register long __x3 __asm__("x3") = __arg4;
    register long __x4 __asm__("x4") = __arg5;
    register long __x5 __asm__("x5") = __arg6;
    register long __x8 __asm__("x8") = __number;
    __asm__ __volatile__ (
        "svc 0"
        : "=r"(__x0)
        : "r"(__x8), "0"(__x0), "r"(__x1), "r"(__x2), "r"(__x3), "r"(__x4), "r"(__x5)
        : "memory", "cc"
    );
    __res = __x0;
    return __res;
}

#else

// Fallback for non-arm64 (compilation compatibility)
FORCE_INLINE long raw_syscall(long __number, long __arg1 = 0, long __arg2 = 0, long __arg3 = 0, long __arg4 = 0, long __arg5 = 0, long __arg6 = 0) {
    return syscall(__number, __arg1, __arg2, __arg3, __arg4, __arg5, __arg6);
}

#endif

// --- System Call Wrappers ---

FORCE_INLINE int sys_openat(int dirfd, const char *pathname, int flags, mode_t mode) {
    return (int)raw_syscall(__NR_openat, (long)dirfd, (long)pathname, (long)flags, (long)mode);
}

FORCE_INLINE int sys_open(const char *pathname, int flags, mode_t mode) {
    return sys_openat(AT_FDCWD, pathname, flags, mode);
}

FORCE_INLINE ssize_t sys_read(int fd, void *buf, size_t count) {
    return (ssize_t)raw_syscall(__NR_read, (long)fd, (long)buf, (long)count);
}

FORCE_INLINE ssize_t sys_write(int fd, const void *buf, size_t count) {
    return (ssize_t)raw_syscall(__NR_write, (long)fd, (long)buf, (long)count);
}

FORCE_INLINE int sys_close(int fd) {
    return (int)raw_syscall(__NR_close, (long)fd);
}

FORCE_INLINE off_t sys_lseek(int fd, off_t offset, int whence) {
    return (off_t)raw_syscall(__NR_lseek, (long)fd, (long)offset, (long)whence);
}

FORCE_INLINE int sys_mincore(void *addr, size_t length, unsigned char *vec) {
    return (int)raw_syscall(__NR_mincore, (long)addr, (long)length, (long)vec);
}

FORCE_INLINE int sys_mprotect(void *addr, size_t len, int prot) {
    return (int)raw_syscall(__NR_mprotect, (long)addr, (long)len, (long)prot);
}

FORCE_INLINE int sys_munmap(void *addr, size_t len) {
    return (int)raw_syscall(__NR_munmap, (long)addr, (long)len);
}

FORCE_INLINE void* sys_mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset) {
    return (void*)raw_syscall(__NR_mmap, (long)addr, (long)length, (long)prot, (long)flags, (long)fd, (long)offset);
}

FORCE_INLINE pid_t sys_getpid() {
    return (pid_t)raw_syscall(__NR_getpid);
}

FORCE_INLINE ssize_t sys_process_vm_readv(pid_t pid, const struct iovec *lvec, unsigned long liovcnt, const struct iovec *rvec, unsigned long riovcnt, unsigned long flags) {
    return (ssize_t)raw_syscall(__NR_process_vm_readv, (long)pid, (long)lvec, (long)liovcnt, (long)rvec, (long)riovcnt, (long)flags);
}

FORCE_INLINE ssize_t sys_process_vm_writev(pid_t pid, const struct iovec *lvec, unsigned long liovcnt, const struct iovec *rvec, unsigned long riovcnt, unsigned long flags) {
    return (ssize_t)raw_syscall(__NR_process_vm_writev, (long)pid, (long)lvec, (long)liovcnt, (long)rvec, (long)riovcnt, (long)flags);
}

// --- Libc Replacements ---

FORCE_INLINE char* sys_strcpy(char *dest, const char *src) {
    char *ret = dest;
    while ((*dest++ = *src++));
    return ret;
}

FORCE_INLINE char* sys_strstr(const char *haystack, const char *needle) {
    if (!*needle) return (char*)haystack;
    for (; *haystack; haystack++) {
        if (*haystack == *needle) {
            const char *h = haystack;
            const char *n = needle;
            while (*h && *n && *h == *n) {
                h++;
                n++;
            }
            if (!*n) return (char*)haystack;
        }
    }
    return nullptr;
}

FORCE_INLINE size_t sys_strlen(const char *s) {
    const char *sc;
    for (sc = s; *sc != '\0'; ++sc);
    return sc - s;
}

FORCE_INLINE int sys_strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

FORCE_INLINE int sys_strncmp(const char *s1, const char *s2, size_t n) {
    if (n == 0) return 0;
    while (n-- && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    if (n == (size_t)-1) return 0; // reached end of n
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

FORCE_INLINE void* sys_memcpy(void *dest, const void *src, size_t n) {
    char *d = (char *)dest;
    const char *s = (const char *)src;
    while (n--) *d++ = *s++;
    return dest;
}

FORCE_INLINE void* sys_memset(void *s, int c, size_t n) {
    unsigned char *p = (unsigned char *)s;
    while (n--) *p++ = (unsigned char)c;
    return s;
}

FORCE_INLINE int sys_isspace(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

FORCE_INLINE int sys_isdigit(int c) {
    return c >= '0' && c <= '9';
}

static inline const char* sys_basename(const char* path) {
    const char* base = path;
    while (*path) {
        if (*path++ == '/') {
            base = path;
        }
    }
    return base;
}

// Helper for map parsing
struct FileScanner {
    int fd;
    char buffer[4096];
    int buf_len;
    int buf_pos;

    FileScanner(const char* path) {
        fd = sys_openat(AT_FDCWD, path, O_RDONLY, 0);
        buf_len = 0;
        buf_pos = 0;
    }

    ~FileScanner() {
        if (fd >= 0) sys_close(fd);
    }

    bool isValid() { return fd >= 0; }

    bool readLine(char* out_buf, size_t max_len) {
        if (fd < 0) return false;
        size_t out_pos = 0;
        while (out_pos < max_len - 1) {
            if (buf_pos >= buf_len) {
                buf_len = sys_read(fd, buffer, sizeof(buffer));
                buf_pos = 0;
                if (buf_len <= 0) break;
            }
            char c = buffer[buf_pos++];
            out_buf[out_pos++] = c;
            if (c == '\n') break;
        }
        out_buf[out_pos] = 0;
        return out_pos > 0;
    }
};

static inline unsigned long sys_strtoul_hex(const char *nptr, char **endptr) {
    unsigned long result = 0;
    const char *p = nptr;
    while (sys_isspace(*p)) p++;
    if (*p == '0' && (*(p+1) == 'x' || *(p+1) == 'X')) p += 2;
    while (*p) {
        char c = *p;
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        if (v == -1) break;
        result = result * 16 + v;
        p++;
    }
    if (endptr) *endptr = (char*)p;
    return result;
}
