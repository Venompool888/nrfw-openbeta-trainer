#pragma once

#include "memory_engine.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace nrfw {

struct Il2CppMethodDesc {
    uintptr_t methodInfo = 0;
    uintptr_t methodPointer = 0;
    uint16_t slot = 0xFFFF;
    uint8_t paramCount = 0;
};

// Patch-resilient external IL2CPP resolver for Unity 6 (metadata v39).
// Parses GameAssembly.dll's remote PE Export Directory to locate s_Assemblies
// and s_TypeInfoDefinitionTable with zero hardcoded game RVAs.
class Il2CppResolver {
public:
    void Reset() noexcept;
    bool IsInitialized() const noexcept { return initialized_; }

    // Resolves s_Assemblies and s_TypeInfoDefinitionTable from GameAssembly.dll exports.
    bool Initialize(const ProcessMemory& proc, const ModuleInfo& gameAssembly);

    // Locates an Il2CppClass* by image filename (e.g. "__forsaken.dll"), namespace, and class name.
    // Pass empty imageName to scan all loaded assemblies.
    uintptr_t FindClass(
        const ProcessMemory& proc,
        const char* imageName,
        const char* namespaceName,
        const char* className) const;

    // Reads Il2CppClass::static_fields (+0xB8).
    bool GetStaticFields(const ProcessMemory& proc, uintptr_t klass, uintptr_t& outStaticFields) const;

    // Resolves a field's offset from Il2CppClass::fields (+0x80, stride 0x20),
    // optionally walking parent classes (+0x58).
    bool GetFieldOffset(
        const ProcessMemory& proc,
        uintptr_t klass,
        const char* fieldName,
        int32_t& outOffset,
        bool walkParents = true) const;

    // Locates a MethodInfo* by name and optional parameter count (-1 = any).
    bool FindMethod(
        const ProcessMemory& proc,
        uintptr_t klass,
        const char* methodName,
        int32_t expectedParamCount,
        Il2CppMethodDesc& out) const;

    // Computes an Il2CppClass vtable slot address (+0x138 + slot * 0x10) and reads its current pointer.
    // When expectedMethodInfo != 0, also verifies VirtualInvokeData::method (+0x08) == expectedMethodInfo.
    bool ResolveVtableSlotAddr(
        const ProcessMemory& proc,
        uintptr_t klass,
        uint16_t slot,
        uintptr_t& outSlotAddr,
        uintptr_t& outCurrentPtr,
        uintptr_t expectedMethodInfo = 0) const;

    // Reads Quantum.ComponentTypeId._reverseStringLookup (Dictionary<string, int>)
    // into a name -> ComponentTypeId map.
    bool ReadComponentTypeIds(
        const ProcessMemory& proc,
        uintptr_t componentTypeIdClass,
        std::unordered_map<std::string, int32_t>& outMap) const;

private:
    bool FindExportRva(
        const ProcessMemory& proc,
        uintptr_t moduleBase,
        const char* exportName,
        uint32_t& outRva) const;

    bool initialized_ = false;
    uintptr_t pAssembliesBegin_ = 0;
    uintptr_t pAssembliesEnd_ = 0;
    uintptr_t pTypeInfoTablePtr_ = 0;
};

} // namespace nrfw
