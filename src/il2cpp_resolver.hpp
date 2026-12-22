// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "memory_engine.hpp"
#include "moonknight_venompool_provenance.hpp"

#include <cstdint>
#include <initializer_list>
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
    bool IsInitialized() const noexcept { return moonknightResolverInitialized_; }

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

    // Reads Il2CppClass::byval_arg.data (+0x20) and byval_arg.type (+0x2A).
    bool GetClassByValType(
        const ProcessMemory& proc,
        uintptr_t klass,
        uintptr_t& outData,
        uint8_t& outTypeEnum) const;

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

    // Match non-generic overloads by ordered IL2CPP type codes, in addition to arity.
    bool FindMethodWithParamType(
        const ProcessMemory& proc,
        uintptr_t klass,
        const char* methodName,
        int32_t expectedParamCount,
        std::initializer_list<uint8_t> paramTypes,
        Il2CppMethodDesc& out) const;

    // Match non-generic overloads by ordered IL2CPP type codes and optional byval_arg.data handles
    // (0 skips the data check for primitives like bool).
    bool FindMethodWithParamSpecs(
        const ProcessMemory& proc,
        uintptr_t klass,
        const char* methodName,
        int32_t expectedParamCount,
        std::initializer_list<uint8_t> paramTypes,
        std::initializer_list<uintptr_t> paramTypeData,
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

    // Only direct function exports can be used as a call target.
    bool FindExportRva(
        const ProcessMemory& proc,
        uintptr_t moduleBase,
        const char* exportName,
        uint32_t& outRva) const;

private:
    bool moonknightResolverInitialized_ = false;
    uintptr_t moonknightAssembliesBegin_ = 0;
    uintptr_t venompoolAssembliesEnd_ = 0;
    uintptr_t venompoolTypeInfoTablePtr_ = 0;
};

} // namespace nrfw
