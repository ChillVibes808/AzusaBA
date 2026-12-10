#ifndef UTILS
#define UTILS
#include <iostream>
// #include <stdio.h>
#include <string>
#include <unistd.h>
#include <stdint.h>
#include <inttypes.h>

#include <vector>
#include <map>
#include <chrono>
#include <fstream>
#include <thread>

#include <pthread.h>
#include <dirent.h>
#include <libgen.h>

#include <sys/stat.h>
// #include <sys/mman.h>
#include <sys/uio.h>

#include <fcntl.h>

#include <jni.h>
#include <android/log.h>
#include "Logger.h"
#include "../Tools/Syscalls.h"

typedef unsigned long DWORD;
static uintptr_t libBase;

bool isGameLibLoaded = false;

DWORD findLibrary(const char *library) {
    char buffer[1024] = {0};
    DWORD address = 0;

    FileScanner scanner(OBFUSCATE("/proc/self/maps"));
    if (!scanner.isValid()) {
        // perror(OBFUSCATE("fopen")); // No perror available
        return 0;
    }

    while (scanner.readLine(buffer, sizeof(buffer))) {
        if (sys_strstr(buffer, library)) {
            char* p;
            address = (DWORD) sys_strtoul_hex(buffer, &p);
            return address;
        }
    }

    return address;
}

DWORD getAbsoluteAddress(const char *libraryName, DWORD relativeAddr) {
    libBase = findLibrary(libraryName);
    if (libBase == 0)
        return 0;
    return (reinterpret_cast<DWORD>(libBase + relativeAddr));
}


bool isLibraryLoaded(const char *libraryName) {
    //isGameLibLoaded = true;
    char line[512] = {0};
    
    FileScanner scanner(OBFUSCATE("/proc/self/maps"));
    if (scanner.isValid()) {
        while (scanner.readLine(line, sizeof(line))) {
            if (sys_strstr(line, libraryName)) {
                isGameLibLoaded = true;
                return true;
            }
        }
    }
    return false;
}

#endif