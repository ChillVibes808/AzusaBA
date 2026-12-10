//
// Created by Perfare on 2020/7/4.
//

#ifndef ZYGISK_IL2CPPDUMPER_IL2CPP_DUMP_H
#define ZYGISK_IL2CPPDUMPER_IL2CPP_DUMP_H


#include <stdint.h>

struct Il2CppMetadataField
{
    uint32_t offset;
    uint32_t typeIndex;
    const char* name;
    bool isStatic;
};

namespace Il2CppDumper {
     enum Il2CppMetadataTypeFlags
     {
         kNone = 0,
         kValueType = 1 << 0,
         kArray = 1 << 1,
         kArrayRankMask = 0xFFFF0000
     };
}
struct Il2CppMetadataType
{
     Il2CppDumper::Il2CppMetadataTypeFlags flags;
     Il2CppMetadataField* fields;
     uint32_t fieldCount;
     uint32_t staticsSize;
     uint8_t* statics;
     uint32_t baseOrElementTypeIndex;
     char* name;
     const char* assemblyName;
     uint64_t typeInfoAddress;
     uint32_t size;
 };

struct Il2CppMetadataSnapshot
{
    uint32_t typeCount;
    Il2CppMetadataType* types;
};

struct Il2CppManagedMemorySection
{
    uint64_t sectionStartAddress;
    uint32_t sectionSize;
    uint8_t* sectionBytes;
};

struct Il2CppManagedHeap
{
    uint32_t sectionCount;
    Il2CppManagedMemorySection* sections;
};

struct Il2CppStacks
{
    uint32_t stackCount;
    Il2CppManagedMemorySection* stacks;
};

struct NativeObject
{
    uint32_t gcHandleIndex;
    uint32_t size;
    uint32_t instanceId;
    uint32_t classId;
    uint32_t referencedNativeObjectIndicesCount;
    uint32_t* referencedNativeObjectIndices;
};

struct Il2CppGCHandles
{
    uint32_t trackedObjectCount;
    uint64_t* pointersToObjects;
};

struct Il2CppRuntimeInformation
{
    uint32_t pointerSize;
    uint32_t objectHeaderSize;
    uint32_t arrayHeaderSize;
    uint32_t arrayBoundsOffsetInHeader;
    uint32_t arraySizeOffsetInHeader;
    uint32_t allocationGranularity;
};

struct Il2CppManagedMemorySnapshot
{
    Il2CppManagedHeap heap;
    Il2CppStacks stacks;
    Il2CppMetadataSnapshot metadata;
    Il2CppGCHandles gcHandles;
    Il2CppRuntimeInformation runtimeInformation;
    void* additionalUserInformation;
};

#include "il2cpp-class.h"
#include <string>

extern uint64_t il2cpp_base;

void il2cpp_api_init(void *handle);

void il2cpp_dump(const char *outDir);

std::string Il2CppStringToStdString(Il2CppString* str);


#endif //ZYGISK_IL2CPPDUMPER_IL2CPP_DUMP_H
