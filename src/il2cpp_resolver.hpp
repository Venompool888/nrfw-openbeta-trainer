#pragma once

#include "memory_engine.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace nrfw {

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
