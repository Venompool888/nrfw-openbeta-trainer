// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#include "il2cpp_resolver.hpp"
#include "moonknight_venompool_provenance.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <algorithm>
#include <cstring>
#include <vector>

namespace nrfw {

namespace {

// Verified Unity 6 (IL2CPP metadata v39) struct offsets (docs/quantum-memory-spec.md Section 1.2)
constexpr size_t kOffAsmImage            = 0x00;
constexpr size_t kOffImageName           = 0x00;
constexpr size_t kOffImageTypeCount      = 0x18;
constexpr size_t kOffImageMetadataHandle = 0x28;

constexpr size_t kOffClassName           = 0x10; // +0x18 is namespaze (read together as 2 pointers)
constexpr size_t kOffClassByValArgData   = 0x20; // Il2CppType::data
constexpr size_t kOffClassByValArgType   = 0x2A; // Il2CppType::type enum
constexpr size_t kOffClassParent         = 0x58;
constexpr size_t kOffClassFields         = 0x80;
constexpr size_t kOffClassMethods        = 0x98;
constexpr size_t kOffClassStaticFields   = 0xB8;
constexpr size_t kOffClassMethodCount    = 0x120;
constexpr size_t kOffClassFieldCount     = 0x124;
constexpr size_t kOffClassVtable         = 0x138;
constexpr size_t kVtableEntryStride      = 0x10;
constexpr size_t kOffVtableSlotMethod    = 0x08;

constexpr size_t kOffMethodPointer       = 0x00;
constexpr size_t kOffMethodName          = 0x18;
constexpr size_t kOffMethodParameters    = 0x30; // const Il2CppType**
constexpr size_t kOffIl2CppTypeEnum      = 0x0A;
constexpr size_t kOffMethodSlot          = 0x50;
constexpr size_t kOffMethodParamCount    = 0x52;
constexpr size_t kOffMethodFlags2        = 0x53; // bit 0 = is_generic (verified via il2cpp_method_is_generic)

constexpr size_t kFieldInfoStride        = 0x20;
constexpr size_t kOffFieldName           = 0x00;
constexpr size_t kOffFieldOffset         = 0x18;

// System.Collections.Generic.Dictionary<string, int> & Il2CppString layouts
constexpr size_t kOffDictEntries         = 0x18;
constexpr size_t kOffDictCount           = 0x20;
constexpr size_t kOffArrayMaxLength      = 0x18;
constexpr size_t kOffArrayData           = 0x20;
constexpr size_t kOffStringLength        = 0x10;
constexpr size_t kOffStringChars         = 0x14;

#pragma pack(push, 1)
struct DictStringIntEntry {
    int32_t hashCode;
    int32_t next;
    uint64_t keyPtr;
    int32_t value;
    int32_t pad;
};
#pragma pack(pop)
static_assert(sizeof(DictStringIntEntry) == 0x18, "Unexpected Dictionary Entry stride");

bool ReadIl2CppStringAscii(const ProcessMemory& proc, uintptr_t strObj, std::string& out) {
    out.clear();
    if (!ProcessMemory::IsValidUserAddress(strObj)) {
        return false;
    }
    int32_t len = 0;
    if (!proc.Read<int32_t>(strObj + kOffStringLength, len) || len <= 0 || len > 256) {
        return false;
    }
    std::vector<uint16_t> chars(static_cast<size_t>(len), 0);
    if (!proc.ReadBytes(strObj + kOffStringChars, chars.data(), chars.size() * sizeof(uint16_t))) {
        return false;
    }
    out.reserve(static_cast<size_t>(len));
    for (uint16_t ch : chars) {
        if (ch == 0) {
            break;
        }
        out.push_back(ch < 0x80 ? static_cast<char>(ch) : '?');
    }
    return !out.empty();
}

} // namespace

void Il2CppResolver::Reset() noexcept {
    moonknightResolverInitialized_ = false;
    moonknightAssembliesBegin_ = 0;
    venompoolAssembliesEnd_ = 0;
    venompoolTypeInfoTablePtr_ = 0;
}

bool Il2CppResolver::FindExportRva(
    const ProcessMemory& proc,
    uintptr_t moduleBase,
    const char* exportName,
    uint32_t& outRva) const {
    outRva = 0;
    if (!ProcessMemory::IsValidUserAddress(moduleBase) || exportName == nullptr) {
        return false;
    }

    IMAGE_DOS_HEADER dos{};
    if (!proc.Read<IMAGE_DOS_HEADER>(moduleBase, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    if (dos.e_lfanew <= 0 || dos.e_lfanew > 0x10000) {
        return false;
    }

    IMAGE_NT_HEADERS64 nt{};
    if (!proc.Read<IMAGE_NT_HEADERS64>(moduleBase + static_cast<uintptr_t>(dos.e_lfanew), nt)) {
        return false;
    }
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return false;
    }

    const IMAGE_DATA_DIRECTORY& expDirInfo = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (expDirInfo.VirtualAddress == 0 || expDirInfo.Size < sizeof(IMAGE_EXPORT_DIRECTORY)) {
        return false;
    }

    IMAGE_EXPORT_DIRECTORY expDir{};
    if (!proc.Read<IMAGE_EXPORT_DIRECTORY>(moduleBase + expDirInfo.VirtualAddress, expDir)) {
        return false;
    }
    if (expDir.NumberOfNames == 0 || expDir.NumberOfNames > 65536 ||
        expDir.NumberOfFunctions == 0 || expDir.NumberOfFunctions > 65536) {
        return false;
    }

    std::vector<uint32_t> nameRvas(expDir.NumberOfNames);
    if (!proc.ReadBytes(
            moduleBase + expDir.AddressOfNames,
            nameRvas.data(),
            nameRvas.size() * sizeof(uint32_t))) {
        return false;
    }

    // Export name pointer table is sorted lexicographically; binary search first.
    int64_t lo = 0;
    int64_t hi = static_cast<int64_t>(expDir.NumberOfNames) - 1;
    int64_t foundIdx = -1;
    std::string curName;
    while (lo <= hi) {
        const int64_t mid = lo + (hi - lo) / 2;
        if (!proc.ReadCString(moduleBase + nameRvas[static_cast<size_t>(mid)], curName, 128)) {
            break;
        }
        const int cmp = std::strcmp(curName.c_str(), exportName);
        if (cmp == 0) {
            foundIdx = mid;
            break;
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }

    // Fallback linear scan if export table is not sorted.
    if (foundIdx < 0) {
        for (size_t i = 0; i < nameRvas.size(); ++i) {
            if (proc.ReadCString(moduleBase + nameRvas[i], curName, 128) &&
                curName == exportName) {
                foundIdx = static_cast<int64_t>(i);
                break;
            }
        }
    }
    if (foundIdx < 0) {
        return false;
    }

    uint16_t ordinal = 0;
    if (!proc.Read<uint16_t>(
            moduleBase + expDir.AddressOfNameOrdinals + static_cast<uintptr_t>(foundIdx) * sizeof(uint16_t),
            ordinal)) {
        return false;
    }
    if (ordinal >= expDir.NumberOfFunctions) {
        return false;
    }

    uint32_t funcRva = 0;
    if (!proc.Read<uint32_t>(
            moduleBase + expDir.AddressOfFunctions + static_cast<uintptr_t>(ordinal) * sizeof(uint32_t),
            funcRva)) {
        return false;
    }
    // A forwarded export names another DLL/symbol and isn't executable code.
    if (funcRva == 0 || funcRva >= nt.OptionalHeader.SizeOfImage ||
        (funcRva >= expDirInfo.VirtualAddress && funcRva - expDirInfo.VirtualAddress < expDirInfo.Size)) {
        return false;
    }

    outRva = funcRva;
    return true;
}

bool Il2CppResolver::Initialize(const ProcessMemory& proc, const ModuleInfo& gameAssembly) {
    Reset();
    if (!ProcessMemory::IsValidUserAddress(gameAssembly.base)) {
        return false;
    }

    // 1. Resolve s_Assemblies.begin / s_Assemblies.end from il2cpp_domain_get_assemblies
    uint32_t rvaGetAssemblies = 0;
    if (!FindExportRva(proc, gameAssembly.base, "il2cpp_domain_get_assemblies", rvaGetAssemblies)) {
        return false;
    }

    uint8_t asmCode[32]{};
    const uintptr_t addrGetAssemblies = gameAssembly.base + rvaGetAssemblies;
    if (!proc.ReadBytes(addrGetAssemblies, asmCode, sizeof(asmCode))) {
        return false;
    }
    // 48 8B 05 <dispEnd>   mov rax, [rip + dispEnd]
    // 48 2B 05 <dispBegin> sub rax, [rip + dispBegin]
    if (asmCode[0] != 0x48 || asmCode[1] != 0x8B || asmCode[2] != 0x05 ||
        asmCode[7] != 0x48 || asmCode[8] != 0x2B || asmCode[9] != 0x05) {
        return false;
    }
    int32_t dispEnd = 0;
    int32_t dispBegin = 0;
    std::memcpy(&dispEnd, asmCode + 3, sizeof(dispEnd));
    std::memcpy(&dispBegin, asmCode + 10, sizeof(dispBegin));

    const uintptr_t pEnd = static_cast<uintptr_t>(
        static_cast<int64_t>(addrGetAssemblies + 7) + dispEnd);
    const uintptr_t pBegin = static_cast<uintptr_t>(
        static_cast<int64_t>(addrGetAssemblies + 14) + dispBegin);

    uintptr_t asmBegin = 0;
    uintptr_t asmEnd = 0;
    if (!proc.ReadPointer(pBegin, asmBegin) || !proc.ReadPointer(pEnd, asmEnd)) {
        return false;
    }
    if (!ProcessMemory::IsValidUserAddress(asmBegin) || asmEnd <= asmBegin) {
        return false;
    }
    const size_t asmCount = (asmEnd - asmBegin) / sizeof(uintptr_t);
    if (asmCount == 0 || asmCount > 4096) {
        return false;
    }

    // 2. Resolve s_TypeInfoDefinitionTable from il2cpp_image_get_class
    uint32_t rvaImageGetClass = 0;
    if (!FindExportRva(proc, gameAssembly.base, "il2cpp_image_get_class", rvaImageGetClass)) {
        return false;
    }

    uint8_t imgCode[256]{};
    const uintptr_t addrImageGetClass = gameAssembly.base + rvaImageGetClass;
    size_t imgCodeLen = sizeof(imgCode);
    if (!proc.ReadBytes(addrImageGetClass, imgCode, imgCodeLen)) {
        imgCodeLen = 128;
        if (!proc.ReadBytes(addrImageGetClass, imgCode, imgCodeLen)) {
            return false;
        }
    }
    // Pattern: 48 8B 05 <disp32> (mov rax, [rip + disp32]) followed within 0..4 bytes by either:
    //   - 4A 8D 0C C0 (lea rcx, [rax + r8*8], e.g. Build 36789)
    //   - 48 8D 0C C8 (lea rcx, [rax + rcx*8], e.g. Build 36823 after 49 63 C8 movsxd rcx, r8d)
    uintptr_t pTypeInfoPtr = 0;
    for (size_t i = 0; i + 11 <= imgCodeLen && pTypeInfoPtr == 0; ++i) {
        if (imgCode[i] != 0x48 || imgCode[i + 1] != 0x8B || imgCode[i + 2] != 0x05) {
            continue;
        }
        bool matchedLea = false;
        for (size_t gap = 0; gap <= 4 && i + 7 + gap + 4 <= imgCodeLen; ++gap) {
            const size_t p = i + 7 + gap;
            const bool isLeaR8  = (imgCode[p] == 0x4A && imgCode[p + 1] == 0x8D &&
                                   imgCode[p + 2] == 0x0C && imgCode[p + 3] == 0xC0);
            const bool isLeaRcx = (imgCode[p] == 0x48 && imgCode[p + 1] == 0x8D &&
                                   imgCode[p + 2] == 0x0C && imgCode[p + 3] == 0xC8);
            if (isLeaR8 || isLeaRcx) {
                matchedLea = true;
                break;
            }
        }
        if (!matchedLea) {
            continue;
        }
        int32_t disp = 0;
        std::memcpy(&disp, imgCode + i + 3, sizeof(disp));
        const uintptr_t candPtr = static_cast<uintptr_t>(
            static_cast<int64_t>(addrImageGetClass + i + 7) + disp);
        uintptr_t candTable = 0;
        if (ProcessMemory::IsValidUserAddress(candPtr) &&
            proc.ReadPointer(candPtr, candTable) &&
            ProcessMemory::IsValidUserAddress(candTable)) {
            pTypeInfoPtr = candPtr;
            break;
        }
    }
    if (!ProcessMemory::IsValidUserAddress(pTypeInfoPtr)) {
        return false;
    }

    moonknightAssembliesBegin_ = pBegin;
    venompoolAssembliesEnd_ = pEnd;
    venompoolTypeInfoTablePtr_ = pTypeInfoPtr;
    moonknightResolverInitialized_ = true;
    return true;
}

uintptr_t Il2CppResolver::FindClass(
    const ProcessMemory& proc,
    const char* imageName,
    const char* namespaceName,
    const char* className) const {
    if (!moonknightResolverInitialized_ || className == nullptr) {
        return 0;
    }

    uintptr_t asmBegin = 0;
    uintptr_t asmEnd = 0;
    uintptr_t typeInfoTable = 0;
    if (!proc.ReadPointer(moonknightAssembliesBegin_, asmBegin) ||
        !proc.ReadPointer(venompoolAssembliesEnd_, asmEnd) ||
        !proc.ReadPointer(venompoolTypeInfoTablePtr_, typeInfoTable)) {
        return 0;
    }
    if (!ProcessMemory::IsValidUserAddress(asmBegin) ||
        !ProcessMemory::IsValidUserAddress(typeInfoTable) ||
        asmEnd <= asmBegin) {
        return 0;
    }

    const size_t asmCount = (asmEnd - asmBegin) / sizeof(uintptr_t);
    if (asmCount == 0 || asmCount > 4096) {
        return 0;
    }

    std::vector<uintptr_t> assemblies(asmCount);
    if (!proc.ReadBytes(asmBegin, assemblies.data(), assemblies.size() * sizeof(uintptr_t))) {
        return 0;
    }

    const bool filterImage = (imageName != nullptr && imageName[0] != '\0');
    const char* targetNs = (namespaceName != nullptr) ? namespaceName : "";

    std::string tmpStr;
    for (uintptr_t asmPtr : assemblies) {
        if (!ProcessMemory::IsValidUserAddress(asmPtr)) {
            continue;
        }
        uintptr_t imgPtr = 0;
        if (!proc.ReadPointer(asmPtr + kOffAsmImage, imgPtr) ||
            !ProcessMemory::IsValidUserAddress(imgPtr)) {
            continue;
        }

        if (filterImage) {
            uintptr_t imgNamePtr = 0;
            if (!proc.ReadPointer(imgPtr + kOffImageName, imgNamePtr) ||
                !proc.ReadCString(imgNamePtr, tmpStr, 128) ||
                tmpStr != imageName) {
                continue;
            }
        }

        uint32_t typeCount = 0;
        uintptr_t metaHandle = 0;
        if (!proc.Read<uint32_t>(imgPtr + kOffImageTypeCount, typeCount) ||
            typeCount == 0 || typeCount > 200000) {
            continue;
        }
        if (!proc.ReadPointer(imgPtr + kOffImageMetadataHandle, metaHandle) ||
            !ProcessMemory::IsValidUserAddress(metaHandle)) {
            continue;
        }

        int32_t typeStart = -1;
        if (!proc.Read<int32_t>(metaHandle, typeStart) || typeStart < 0) {
            continue;
        }

        std::vector<uintptr_t> klasses(typeCount);
        const uintptr_t tableSlice = typeInfoTable + static_cast<size_t>(typeStart) * sizeof(uintptr_t);
        if (!proc.ReadBytes(tableSlice, klasses.data(), klasses.size() * sizeof(uintptr_t))) {
            continue;
        }

        for (uintptr_t klass : klasses) {
            if (!ProcessMemory::IsValidUserAddress(klass)) {
                continue;
            }
            uintptr_t nameAndNs[2]{};
            if (!proc.ReadBytes(klass + kOffClassName, nameAndNs, sizeof(nameAndNs))) {
                continue;
            }
            if (!proc.ReadCString(nameAndNs[0], tmpStr, 128) || tmpStr != className) {
                continue;
            }
            if (targetNs[0] == '\0') {
                if (nameAndNs[1] == 0) {
                    return klass;
                }
                if (proc.ReadCString(nameAndNs[1], tmpStr, 128) && tmpStr.empty()) {
                    return klass;
                }
            } else {
                if (proc.ReadCString(nameAndNs[1], tmpStr, 128) && tmpStr == targetNs) {
                    return klass;
                }
            }
        }
    }

    return 0;
}

bool Il2CppResolver::GetStaticFields(
    const ProcessMemory& proc,
    uintptr_t klass,
    uintptr_t& outStaticFields) const {
    outStaticFields = 0;
    if (!ProcessMemory::IsValidUserAddress(klass)) {
        return false;
    }
    uintptr_t ptr = 0;
    if (!proc.ReadPointer(klass + kOffClassStaticFields, ptr) ||
        !ProcessMemory::IsValidUserAddress(ptr)) {
        return false;
    }
    outStaticFields = ptr;
    return true;
}

bool Il2CppResolver::GetClassByValType(
    const ProcessMemory& proc,
    uintptr_t klass,
    uintptr_t& outData,
    uint8_t& outTypeEnum) const {
    outData = 0;
    outTypeEnum = 0;
    if (!ProcessMemory::IsValidUserAddress(klass)) {
        return false;
    }
    uintptr_t data = 0;
    uint8_t typeEnum = 0;
    if (!proc.ReadPointer(klass + kOffClassByValArgData, data) ||
        !ProcessMemory::IsValidUserAddress(data) ||
        !proc.Read<uint8_t>(klass + kOffClassByValArgType, typeEnum)) {
        return false;
    }
    outData = data;
    outTypeEnum = typeEnum;
    return true;
}

bool Il2CppResolver::GetFieldOffset(
    const ProcessMemory& proc,
    uintptr_t klass,
    const char* fieldName,
    int32_t& outOffset,
    bool walkParents) const {
    outOffset = 0;
    if (!ProcessMemory::IsValidUserAddress(klass) || fieldName == nullptr) {
        return false;
    }

    uintptr_t cur = klass;
    std::string curFieldName;
    for (int depth = 0; depth < 16 && ProcessMemory::IsValidUserAddress(cur); ++depth) {
        uintptr_t fieldsPtr = 0;
        uint16_t fieldCount = 0;
        if (proc.ReadPointer(cur + kOffClassFields, fieldsPtr) &&
            proc.Read<uint16_t>(cur + kOffClassFieldCount, fieldCount) &&
            ProcessMemory::IsValidUserAddress(fieldsPtr) &&
            fieldCount > 0 && fieldCount <= 2048) {
            std::vector<uint8_t> rawFields(static_cast<size_t>(fieldCount) * kFieldInfoStride);
            if (proc.ReadBytes(fieldsPtr, rawFields.data(), rawFields.size())) {
                for (uint16_t i = 0; i < fieldCount; ++i) {
                    const uint8_t* entry = rawFields.data() + static_cast<size_t>(i) * kFieldInfoStride;
                    uintptr_t namePtr = 0;
                    int32_t offset = 0;
                    std::memcpy(&namePtr, entry + kOffFieldName, sizeof(namePtr));
                    std::memcpy(&offset, entry + kOffFieldOffset, sizeof(offset));
                    if (proc.ReadCString(namePtr, curFieldName, 128) &&
                        curFieldName == fieldName) {
                        outOffset = offset;
                        return true;
                    }
                }
            }
        }

        if (!walkParents) {
            break;
        }
        uintptr_t parent = 0;
        if (!proc.ReadPointer(cur + kOffClassParent, parent) || parent == cur) {
            break;
        }
        cur = parent;
    }
    return false;
}

bool Il2CppResolver::FindMethod(
    const ProcessMemory& proc,
    uintptr_t klass,
    const char* methodName,
    int32_t expectedParamCount,
    Il2CppMethodDesc& out) const {
    return FindMethodWithParamType(proc, klass, methodName, expectedParamCount, {}, out);
}

bool Il2CppResolver::FindMethodWithParamType(
    const ProcessMemory& proc,
    uintptr_t klass,
    const char* methodName,
    int32_t expectedParamCount,
    std::initializer_list<uint8_t> paramTypes,
    Il2CppMethodDesc& out) const {
    return FindMethodWithParamSpecs(proc, klass, methodName, expectedParamCount, paramTypes, {}, out);
}

bool Il2CppResolver::FindMethodWithParamSpecs(
    const ProcessMemory& proc,
    uintptr_t klass,
    const char* methodName,
    int32_t expectedParamCount,
    std::initializer_list<uint8_t> paramTypes,
    std::initializer_list<uintptr_t> paramTypeData,
    Il2CppMethodDesc& out) const {
    out = {};
    if (!ProcessMemory::IsValidUserAddress(klass) || methodName == nullptr ||
        (paramTypes.size() && expectedParamCount != static_cast<int32_t>(paramTypes.size())) ||
        (paramTypeData.size() && paramTypeData.size() != paramTypes.size())) {
        return false;
    }

    uintptr_t methodsPtr = 0;
    uint16_t methodCount = 0;
    if (!proc.ReadPointer(klass + kOffClassMethods, methodsPtr) ||
        !proc.Read<uint16_t>(klass + kOffClassMethodCount, methodCount) ||
        !ProcessMemory::IsValidUserAddress(methodsPtr) ||
        methodCount == 0 || methodCount > 4096) {
        return false;
    }

    std::vector<uintptr_t> methodInfos(methodCount);
    if (!proc.ReadBytes(methodsPtr, methodInfos.data(), methodInfos.size() * sizeof(uintptr_t))) {
        return false;
    }

    std::string curName;
    for (uintptr_t mi : methodInfos) {
        if (!ProcessMemory::IsValidUserAddress(mi)) {
            continue;
        }
        uint8_t miBuf[0x54]{};
        if (!proc.ReadBytes(mi, miBuf, sizeof(miBuf))) {
            continue;
        }
        // Skip generic method definitions (MethodInfo::is_generic at +0x53 bit 0).
        if ((miBuf[kOffMethodFlags2] & 0x01u) != 0) {
            continue;
        }
        const uint8_t paramCount = miBuf[kOffMethodParamCount];
        if (expectedParamCount >= 0 && static_cast<int32_t>(paramCount) != expectedParamCount) {
            continue;
        }
        uintptr_t namePtr = 0;
        std::memcpy(&namePtr, miBuf + kOffMethodName, sizeof(namePtr));
        if (!proc.ReadCString(namePtr, curName, 128) || curName != methodName) {
            continue;
        }
        if (paramTypes.size()) {
            uintptr_t params = 0;
            std::memcpy(&params, miBuf + kOffMethodParameters, sizeof(params));
            if (!ProcessMemory::IsValidUserAddress(params)) continue;
            bool matched = true;
            auto dataIt = paramTypeData.begin();
            for (uint8_t expected : paramTypes) {
                uintptr_t type = 0;
                uint8_t code = 0;
                if (!proc.ReadPointer(params, type) || !ProcessMemory::IsValidUserAddress(type) ||
                    !proc.Read(type + kOffIl2CppTypeEnum, code) || code != expected) {
                    matched = false;
                    break;
                }
                if (paramTypeData.size()) {
                    const uintptr_t expectedData = *dataIt++;
                    if (expectedData != 0) {
                        uintptr_t actualData = 0;
                        if (!proc.ReadPointer(type, actualData) || actualData != expectedData) {
                            matched = false;
                            break;
                        }
                    }
                }
                params += sizeof(uintptr_t);
            }
            if (!matched) continue;
        }
        uintptr_t methodPtr = 0;
        std::memcpy(&methodPtr, miBuf + kOffMethodPointer, sizeof(methodPtr));
        if (!ProcessMemory::IsValidUserAddress(methodPtr)) {
            continue;
        }
        uint16_t slot = 0xFFFF;
        std::memcpy(&slot, miBuf + kOffMethodSlot, sizeof(slot));
        out.methodInfo = mi;
        out.methodPointer = methodPtr;
        out.slot = slot;
        out.paramCount = paramCount;
        return true;
    }
    return false;
}

bool Il2CppResolver::ResolveVtableSlotAddr(
    const ProcessMemory& proc,
    uintptr_t klass,
    uint16_t slot,
    uintptr_t& outSlotAddr,
    uintptr_t& outCurrentPtr,
    uintptr_t expectedMethodInfo) const {
    outSlotAddr = 0;
    outCurrentPtr = 0;
    if (!ProcessMemory::IsValidUserAddress(klass) || slot >= 512) {
        return false;
    }
    const uintptr_t slotAddr =
        klass + kOffClassVtable + static_cast<size_t>(slot) * kVtableEntryStride;
    uintptr_t curPtr = 0;
    if (!proc.ReadPointer(slotAddr, curPtr) || !ProcessMemory::IsValidUserAddress(curPtr)) {
        return false;
    }
    if (expectedMethodInfo != 0) {
        uintptr_t slotMethod = 0;
        if (!proc.ReadPointer(slotAddr + kOffVtableSlotMethod, slotMethod) ||
            slotMethod != expectedMethodInfo) {
            return false;
        }
    }
    outSlotAddr = slotAddr;
    outCurrentPtr = curPtr;
    return true;
}

bool Il2CppResolver::ReadComponentTypeIds(
    const ProcessMemory& proc,
    uintptr_t componentTypeIdClass,
    std::unordered_map<std::string, int32_t>& outMap) const {
    outMap.clear();
    if (!ProcessMemory::IsValidUserAddress(componentTypeIdClass)) {
        return false;
    }

    uintptr_t staticFields = 0;
    if (!GetStaticFields(proc, componentTypeIdClass, staticFields)) {
        return false;
    }

    int32_t dictFieldOff = 0x08;
    GetFieldOffset(proc, componentTypeIdClass, "_reverseStringLookup", dictFieldOff, false);

    uintptr_t dictPtr = 0;
    if (!proc.ReadPointer(staticFields + static_cast<uintptr_t>(dictFieldOff), dictPtr) ||
        !ProcessMemory::IsValidUserAddress(dictPtr)) {
        return false;
    }

    uintptr_t entriesArr = 0;
    int32_t dictCount = 0;
    if (!proc.ReadPointer(dictPtr + kOffDictEntries, entriesArr) ||
        !proc.Read<int32_t>(dictPtr + kOffDictCount, dictCount) ||
        !ProcessMemory::IsValidUserAddress(entriesArr) ||
        dictCount <= 0 || dictCount > 4096) {
        return false;
    }

    uint32_t arrayMaxLen = 0;
    if (!proc.Read<uint32_t>(entriesArr + kOffArrayMaxLength, arrayMaxLen) ||
        arrayMaxLen == 0 || arrayMaxLen > 8192) {
        return false;
    }

    const size_t entryCount = std::min<size_t>(static_cast<size_t>(dictCount), static_cast<size_t>(arrayMaxLen));
    std::vector<DictStringIntEntry> entries(entryCount);
    if (!proc.ReadBytes(entriesArr + kOffArrayData, entries.data(), entries.size() * sizeof(DictStringIntEntry))) {
        return false;
    }

    std::string compName;
    for (const auto& e : entries) {
        if (e.hashCode < 0 || e.value <= 0 || e.value > 2048) {
            continue;
        }
        if (ReadIl2CppStringAscii(proc, static_cast<uintptr_t>(e.keyPtr), compName)) {
            outMap[compName] = e.value;
        }
    }

    return !outMap.empty();
}

} // namespace nrfw
