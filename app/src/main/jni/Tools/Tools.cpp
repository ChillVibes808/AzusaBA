#include "Tools.h"
#include <unistd.h>
#include <sys/uio.h>
#include <vector>
#include "Syscalls.h"

uintptr_t UE4 = 0;

ssize_t process_v(pid_t __pid, const struct iovec *__local_iov, unsigned long __local_iov_count, const struct iovec *__remote_iov, unsigned long __remote_iov_count, unsigned long __flags, bool iswrite) {
    if (iswrite) {
        return sys_process_vm_writev(__pid, __local_iov, __local_iov_count, __remote_iov, __remote_iov_count, __flags);
    } else {
        return sys_process_vm_readv(__pid, __local_iov, __local_iov_count, __remote_iov, __remote_iov_count, __flags);
    }
}

bool pvm(void *address, void *buffer, size_t size, pid_t target_pid,bool iswrite) {
	struct iovec local[1];
	struct iovec remote[1];
	local[0].iov_base = buffer;
	local[0].iov_len = size;
	remote[0].iov_base = address;
	remote[0].iov_len = size;
	if (target_pid < 0)
	{
		return false;
	}
	ssize_t bytes = process_v(target_pid, local, 1, remote, 1, 0, iswrite);
	return bytes == size;
}

//读取内存
bool Tools::vm_ptr_read(uintptr_t address,void* result,size_t len) {
    sys_memcpy(result, reinterpret_cast<void *>(address), len);
    return true;
}

std::string Tools::vm_str_ptr(uintptr_t address, int max_len) {
    std::vector<char> chars(max_len);
    if (!vm_ptr_read(address, chars.data(), max_len))
        return "";

    std::string str = "";
    for (size_t i = 0; i < chars.size(); i++)
    {
        if (chars[i] == '\0')
            break;
        str.push_back(chars[i]);
    }

    chars.clear();
    chars.shrink_to_fit();

    if (str.size() > 0 && (int)str[0] == 0 && str.size() == 1)
        return "";

    return str;
}

// Simple hex parser: returns true if parsed, updates endptr
static bool parse_hex(const char* str, uintptr_t* out_val, char** endptr) {
    char* p;
    *out_val = sys_strtoul_hex(str, &p);
    if (endptr) *endptr = p;
    return p != str;
}

uintptr_t Tools::GetBaseAddress(const char *name) {
    uintptr_t base = 0;
    char line[512];

    FileScanner scanner("/proc/self/maps");
    if (!scanner.isValid()) return 0;

    while (scanner.readLine(line, sizeof(line))) {
        // Line format: 7b88d9c000-7b88da1000 r-xp 00000000 b3:19 2853 /system/lib/libc.so
        uintptr_t start, end;
        char* p = line;
        
        // Parse start
        start = sys_strtoul_hex(p, &p);
        if (*p != '-') continue;
        p++; // skip '-'
        
        // Parse end
        end = sys_strtoul_hex(p, &p);
        if (*p != ' ') continue;
        
        // Skip perms, offset, dev, inode to get to path
        // Scan for /
        while (*p && *p != '/') p++;
        
        if (*p == '/') {
            // Check basename
            const char* path = p;
            // Trim newline at end
            char* nl = p;
            while (*nl && *nl != '\n') nl++;
            *nl = 0;
            
            if (sys_strcmp(sys_basename(path), name) == 0) {
                base = start;
                break;
            }
        }
    }

    return base;
}

uintptr_t Tools::GetEndAddress(const char *name) {
    uintptr_t end = 0;
    char line[512];

    FileScanner scanner("/proc/self/maps");
    if (!scanner.isValid()) return 0;

    while (scanner.readLine(line, sizeof(line))) {
        uintptr_t tmpStart, tmpEnd;
        char* p = line;
        
        tmpStart = sys_strtoul_hex(p, &p);
        if (*p != '-') continue;
        p++;
        tmpEnd = sys_strtoul_hex(p, &p);
        if (*p != ' ') continue;
        
        while (*p && *p != '/') p++;
        
        if (*p == '/') {
            char* nl = p;
            while (*nl && *nl != '\n') nl++;
            *nl = 0;
            
            if (sys_strcmp(sys_basename(p), name) == 0) {
                end = tmpEnd;
            } else {
                if (end) break;
            }
        }
    }

    return end;
}

bool Tools::editMemProt(uintptr_t address, int prot) {
    uintptr_t page_start = (address) & (~(PAGE_SIZE - 1));
    return sys_mprotect((void *) page_start, PAGE_SIZE, prot) != -1;
}

int Tools::getMemPermission(uintptr_t address) {
    char line[512];
    FileScanner scanner("/proc/self/maps");
    if (!scanner.isValid()) return 0;

    while (scanner.readLine(line, sizeof(line))) {
        uintptr_t start, end;
        char* p = line;
        
        start = sys_strtoul_hex(p, &p);
        if (*p != '-') continue;
        p++;
        end = sys_strtoul_hex(p, &p);
        if (*p != ' ') continue;
        p++; // skip space
        
        // Now at perms
        char* perms = p;
        
        if (start <= address && address < end) {
            int prot = 0;
            if (perms[0] == 'r') prot |= PROT_READ;
            if (perms[1] == 'w') prot |= PROT_WRITE;
            if (perms[2] == 'x') prot |= PROT_EXEC;
            return prot;
        }
    }
    return 0;
}
