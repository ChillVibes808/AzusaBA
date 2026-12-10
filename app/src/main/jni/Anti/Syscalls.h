#pragma once

#include <cstdint>
#include <sys/syscall.h>
#include <linux/mman.h>
#include <linux/fcntl.h>
#include <asm/unistd.h>

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif

#ifndef MAP_FAILED
#define MAP_FAILED ((void*)-1)
#endif

// --- ASM System Call Macros ---

#if defined(__aarch64__)
    static __inline__ __attribute__((always_inline)) long anti_raw_syscall(long number, long a1 = 0, long a2 = 0, long a3 = 0, long a4 = 0, long a5 = 0, long a6 = 0) {
        long ret;
        register long x8 __asm__("x8") = number;
        register long x0 __asm__("x0") = a1; register long x1 __asm__("x1") = a2;
        register long x2 __asm__("x2") = a3; register long x3 __asm__("x3") = a4;
        register long x4 __asm__("x4") = a5; register long x5 __asm__("x5") = a6;
        __asm__ __volatile__ ("svc #0" : "=r"(x0) : "r"(x8), "0"(x0), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    ret = x0;
    return ret;
}

static __inline__ __attribute__((always_inline)) int sys_getpid() {
    return (int)anti_raw_syscall(__NR_getpid);
}

static __inline__ __attribute__((always_inline)) int sys_gettid() {
    return (int)anti_raw_syscall(__NR_gettid);
}

static __inline__ __attribute__((always_inline)) ssize_t sys_readlinkat(int dirfd, const char *pathname, char *buf, size_t bufsiz) {
    return (ssize_t)anti_raw_syscall(__NR_readlinkat, dirfd, (long)pathname, (long)buf, bufsiz);
}

static __inline__ __attribute__((always_inline)) int sys_tgkill(int tgid, int tid, int sig) {
    return (int)anti_raw_syscall(__NR_tgkill, tgid, tid, sig);
}

static __inline__ __attribute__((always_inline)) void sys_exit(int status) {
    anti_raw_syscall(__NR_exit, status);
}
#elif defined(__arm__)
    static __inline__ __attribute__((always_inline)) long anti_raw_syscall(long number, long a1 = 0, long a2 = 0, long a3 = 0, long a4 = 0, long a5 = 0, long a6 = 0) {
        long ret;
        register long r7 __asm__("r7") = number;
        register long r0 __asm__("r0") = a1; register long r1 __asm__("r1") = a2;
        register long r2 __asm__("r2") = a3; register long r3 __asm__("r3") = a4;
        register long r4 __asm__("r4") = a5; register long r5 __asm__("r5") = a6;
        __asm__ __volatile__ ("svc #0" : "=r"(r0) : "r"(r7), "0"(r0), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory", "cc");
        ret = r0;
        return ret;
    }
#else
    static __inline__ __attribute__((always_inline)) long anti_raw_syscall(long number, long a1 = 0, long a2 = 0, long a3 = 0, long a4 = 0, long a5 = 0, long a6 = 0) {
        return -1;
    }
#endif

// --- Syscall Wrappers ---

static inline int sys_openat(int dirfd, const char *pathname, int flags, int mode = 0) {
    return (int)anti_raw_syscall(__NR_openat, (long)dirfd, (long)pathname, (long)flags, (long)mode);
}

static inline int sys_close(int fd) {
    return (int)anti_raw_syscall(__NR_close, (long)fd);
}

static inline long sys_read(int fd, void *buf, size_t count) {
    return anti_raw_syscall(__NR_read, (long)fd, (long)buf, (long)count);
}

static inline long sys_write(int fd, const void *buf, size_t count) {
    return anti_raw_syscall(__NR_write, (long)fd, (long)buf, (long)count);
}

static inline off_t sys_lseek(int fd, off_t offset, int whence) {
    return (off_t)anti_raw_syscall(__NR_lseek, (long)fd, (long)offset, (long)whence);
}

static inline void* sys_mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset) {
    long ret = anti_raw_syscall(__NR_mmap, (long)addr, (long)length, (long)prot, (long)flags, (long)fd, (long)offset);
    if ((unsigned long)ret > (unsigned long)-4096UL) return (void*)-1;
    return (void*)ret;
}

static inline int sys_munmap(void *addr, size_t length) {
    return (int)anti_raw_syscall(__NR_munmap, (long)addr, (long)length);
}

static inline int sys_mprotect(void *addr, size_t length, int prot) {
    long ret = anti_raw_syscall(__NR_mprotect, (long)addr, (long)length, (long)prot);
    if ((unsigned long)ret > (unsigned long)-4096UL) return -1;
    return ret;
}

static inline void* sys_mremap(void *old_address, size_t old_size, size_t new_size, int flags, void *new_address = nullptr) {
    long ret = anti_raw_syscall(__NR_mremap, (long)old_address, (long)old_size, (long)new_size, (long)flags, (long)new_address);
    if ((unsigned long)ret > (unsigned long)-4096UL) return (void*)-1;
    return (void*)ret;
}
/*
static inline long sys_readlinkat(int dirfd, const char *pathname, char *buf, size_t bufsiz) {
    return anti_raw_syscall(__NR_readlinkat, (long)dirfd, (long)pathname, (long)buf, (long)bufsiz);
}
*/
static inline long sys_pread64(int fd, void *buf, size_t count, off_t offset) {
    return anti_raw_syscall(__NR_pread64, (long)fd, (long)buf, (long)count, (long)offset);
}
/*
static inline int sys_getpid() {
    return (int)anti_raw_syscall(__NR_getpid);
}
*/
// --- Libc Replacement Functions ---

static inline size_t sys_strlen(const char *s) {
    const char *sc;
    for (sc = s; *sc != '\0'; ++sc);
    return sc - s;
}

static inline int sys_strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

static inline int sys_strncmp(const char *s1, const char *s2, size_t n) {
    if (n == 0) return 0;
    while (n-- > 0 && *s1 && *s1 == *s2) {
        if (n == 0 || *s1 == '\0') return 0;
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

static inline char* sys_strcpy(char *dest, const char *src) {
    char *ret = dest;
    while ((*dest++ = *src++));
    return ret;
}

static inline char* sys_strncpy(char *dest, const char *src, size_t n) {
    char *ret = dest;
    while (n > 0 && *src) {
        *dest++ = *src++;
        n--;
    }
    while (n > 0) {
        *dest++ = 0;
        n--;
    }
    return ret;
}

static inline char* sys_strchr(const char *s, int c) {
    while (*s != (char)c) {
        if (!*s++) return nullptr;
    }
    return (char *)s;
}

static inline char* sys_strstr(const char *haystack, const char *needle) {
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

static inline void* sys_memcpy(void *dest, const void *src, size_t n) {
    char *d = (char *)dest;
    const char *s = (const char *)src;
    while (n--) *d++ = *s++;
    return dest;
}

static inline void* sys_memset(void *s, int c, size_t n) {
    unsigned char *p = (unsigned char *)s;
    while (n--) *p++ = (unsigned char)c;
    return s;
}

static inline void* sys_memmove(void *dest, const void *src, size_t n) {
    char *d = (char *)dest;
    const char *s = (const char *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        const char *lasts = s + (n-1);
        char *lastd = d + (n-1);
        while (n--) *lastd-- = *lasts--;
    }
    return dest;
}

static inline int sys_itoa(int value, char* str, int base) {
    char *ptr = str, *ptr1 = str, tmp_char;
    int tmp_value;
    if (base < 2 || base > 36) { *str = '\0'; return 0; }
    do {
        tmp_value = value;
        value /= base;
        *ptr++ = "0123456789abcdefghijklmnopqrstuvwxyz"[tmp_value - (value * base)];
    } while (value);
    if (tmp_value < 0) *ptr++ = '-';
    *ptr-- = '\0';
    while (ptr1 < ptr) {
        tmp_char = *ptr;
        *ptr--= *ptr1;
        *ptr1++ = tmp_char;
    }
    return 0;
}

static inline uintptr_t sys_strtoul_hex(const char *nptr, char **endptr) {
    const char *s = nptr;
    unsigned long acc;
    int c;
    unsigned long cutoff;
    int neg = 0, any, cutlim;
    do {
        c = *s++;
    } while (c == ' ' || c == '\t');
    if (c == '-') {
        neg = 1;
        c = *s++;
    } else if (c == '+')
        c = *s++;
    if (c == '0' && (*s == 'x' || *s == 'X')) {
        c = s[1];
        s += 2;
    }
    cutoff = (unsigned long)0xFFFFFFFFFFFFFFFF;
    cutlim = cutoff % 16;
    cutoff /= 16;
    for (acc = 0, any = 0;; c = *s++) {
        if (c >= '0' && c <= '9') c -= '0';
        else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
        else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
        else break;
        if (any < 0 || acc > cutoff || (acc == cutoff && c > cutlim))
            any = -1;
        else {
            any = 1;
            acc *= 16;
            acc += c;
        }
    }
    if (any < 0) {
        acc = (unsigned long)0xFFFFFFFFFFFFFFFF;
    } else if (neg)
        acc = -acc;
    if (endptr != 0) *endptr = (char *)(any ? s - 1 : nptr);
    return (uintptr_t)acc;
}

static inline unsigned long sys_strtoul_dec(const char *nptr, char **endptr) {
    const char *s = nptr;
    unsigned long acc;
    int c;
    unsigned long cutoff;
    int neg = 0, any, cutlim;
    do {
        c = *s++;
    } while (c == ' ' || c == '\t');
    if (c == '-') {
        neg = 1;
        c = *s++;
    } else if (c == '+')
        c = *s++;
    cutoff = (unsigned long)0xFFFFFFFFFFFFFFFF;
    cutlim = cutoff % 10;
    cutoff /= 10;
    for (acc = 0, any = 0;; c = *s++) {
        if (c >= '0' && c <= '9') c -= '0';
        else break;
        if (any < 0 || acc > cutoff || (acc == cutoff && c > cutlim))
            any = -1;
        else {
            any = 1;
            acc *= 10;
            acc += c;
        }
    }
    if (any < 0) {
        acc = (unsigned long)0xFFFFFFFFFFFFFFFF;
    } else if (neg)
        acc = -acc;
    if (endptr != 0) *endptr = (char *)(any ? s - 1 : nptr);
    return acc;
}

static inline char* sys_strcat(char *dest, const char *src) {
    char *ret = dest;
    while (*dest) dest++;
    while ((*dest++ = *src++));
    return ret;
}

// Helper for map parsing
struct AntiFileScanner {
    int fd;
    char buffer[4096];
    int buf_len;
    int buf_pos;

    AntiFileScanner(const char* path) {
        fd = sys_openat(AT_FDCWD, path, O_RDONLY);
        buf_len = 0;
        buf_pos = 0;
    }

    ~AntiFileScanner() {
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
