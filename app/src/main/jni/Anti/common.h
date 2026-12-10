#pragma once

#include <string>
#include <cstdint>

struct MapEntry {
    uintptr_t start, end;
    int perms;
    long offset;
    int dev_major, dev_minor;
    long inode;
    std::string pathname;
};
