#pragma once

#include <cstdint>
#include <string>
#include <sstream>
#include <iomanip>
#include <sys/mman.h>

#include "Syscalls.h"
#include "fmt/format.h"
/*
using __int8 = char;
using __int16 = short;
using __int64 = long long;
*/
using _BYTE = int8_t;
using _WORD = int16_t;
using _DWORD = int32_t;
using _QWORD = int64_t;

#define ASM_MOV(__reg) ({       \
    uintptr_t __val;            \
    asm __volatile__ (          \
        "mov %0, " #__reg ";"   \
        : "=r" (__val)          \
        :                       \
        :                       \
    );                          \
    __val;                      \
})

#define ASM_LDR(__reg, __off) ({               \
    uintptr_t __val;                           \
    asm __volatile__ (                         \
        "ldr %0, [" #__reg ", #" #__off "];"   \
        : "=r" (__val)                         \
        :                                      \
        : "memory"                             \
    );                                         \
    __val;                                     \
})

#define ASM_LDR(__reg) ({                      \
    uintptr_t __val;                           \
    asm __volatile__ (                         \
        "ldr %0, [" #__reg "];"                \
        : "=r" (__val)                         \
        :                                      \
        : "memory"                             \
    );                                         \
    __val;                                     \
})

#define ASM_LDR_ADDR(__addr, __off) ({         \
    uintptr_t __val;                           \
    asm __volatile__ (                         \
        "ldr %0, [%1, #" #__off "];"           \
        : "=r" (__val)                         \
        : "r" (__addr)                         \
        : "memory"                             \
    );                                         \
    __val;                                     \
})

#define ASM_LDR_ADDR(__addr) ({                \
    uintptr_t __val;                           \
    asm __volatile__ (                         \
        "ldr %0, [%1];"                        \
        : "=r" (__val)                         \
        : "r" (__addr)                         \
        : "memory"                             \
    );                                         \
    __val;                                     \
})

#define CALL_FUNC(address, fn_ret_t, fn_args_t...) \
    ((fn_ret_t (*)(fn_args_t)) (address))

extern const char* getRegs;
extern const char* setRegs;

namespace HookUtils {

    std::vector<unsigned char> Assemble(const std::string& asmcode);

    template< typename T >
    inline std::string Data2Hex(const T& data) {
        std::string out = ".BYTE ";
        for (int i = 0; i < sizeof(T); ++i) {
            if (i > 0) out += ", ";
            out += fmt::format("0x{:02X}", reinterpret_cast<const uint8_t*>(&data)[i]);
        }

        size_t remainder = sizeof(T) % 4;
        int fill_size = (remainder == 0) ? 0 : (4 - remainder);
        for (int i = 0; i < fill_size; ++i) {
            out += ", 0x00";
        }
        return out;
    }

    inline std::string Data2Hex(const std::string& str) {
        std::string out = ".BYTE ";
        for (size_t i = 0; i < str.size(); ++i) {
            if (i > 0) out += ", ";
            out += fmt::format("0x{:02X}", static_cast<uint8_t>(str[i]));
        }

        size_t remainder = str.size() % 4;
        int fill_size = (remainder == 0) ? 4 : (4 - remainder);
        for (int i = 0; i < fill_size; ++i) {
            out += ", 0x00";
        }
        return out;
    }

    inline std::string Data2Hex(const char* str) {
        return Data2Hex(std::string(str));
    }

    template<typename T>
    inline std::string Data2Str(T data, int w = 0, bool hex = true, bool uppercase = true) {
        std::stringstream ss;
        hex ? ss << std::hex : ss << std::dec;
        uppercase ? ss << std::uppercase : ss << std::nouppercase;
        if (w > 0) ss << std::setw(w) << std::setfill('0');
        ss << data;
        return ss.str();
    }

    template<int64_t v>
    int64_t Return() {
        return v;
    }

    void NOP_RET();

    inline uintptr_t x_mmap(size_t __size) {
        return (uintptr_t)sys_mmap(nullptr, __size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    
}
