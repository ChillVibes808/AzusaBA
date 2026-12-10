#pragma once

#include "Includes.h"

extern uintptr_t UE4;

namespace Tools
{
    bool vm_ptr_read(uintptr_t address,void* result,size_t len);
    std::string vm_str_ptr(uintptr_t address, int max_len);
    template <typename T>
    T Read(uintptr_t address)
    {
        T buffer{};
        vm_ptr_read(address, &buffer, sizeof(T));
        return buffer;
    }
    uintptr_t GetBaseAddress(const char *name);
    uintptr_t GetEndAddress(const char *name);
    int getMemPermission(uintptr_t address);
    bool editMemProt(uintptr_t address, int prot);
}