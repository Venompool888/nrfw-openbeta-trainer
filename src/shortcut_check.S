// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// Read-only preconditions for a shortcut command. Called in Verified Update,
// immediately before the native interaction. Addresses from the radar scan
// may already be stale. Resolve each field from the live sparse set instead.
// Win64: rcx = ShortcutChecks*, rdx = Frame*. No relocations or external calls.
.intel_syntax noprefix
.text
.globl NrfwShortcutCheck
.globl NrfwShortcutCheckEnd
NrfwShortcutCheck:
    mov r10, rdx
    mov rax, [rdx + 0x220]              // InstanceDataStorageSystem identity
    cmp rax, [rcx]
    jne .Lchanged
    mov r11d, [rcx + 8]
    dec r11d
    cmp r11d, 68                        // 1..69 observations, see ShortcutChecks
    ja .Lchanged
    lea r8, [rcx + 16]
.Lcheck:
    mov eax, [r8]                       // EntityRef.Index
    cmp eax, [r10 + 0x94]
    jae .Lchanged
    mov ecx, [r8 + 8]                   // component ID
    test ecx, ecx
    jle .Lchanged
    cmp ecx, [r10 + 0xD0]
    jae .Lchanged
    mov r9, [r10 + 0xC8]
    test r9, r9
    jz .Lchanged
    imul edx, ecx, 0x60
    add r9, rdx
    cmp [r9], ecx
    jne .Lchanged
    test byte ptr [r9 + 8], 1           // no singleton components
    jnz .Lchanged
    mov ecx, [r9 + 4]                   // stride
    cmp ecx, 4096
    ja .Lchanged
    mov edx, [r8 + 12]                  // field offset
    add edx, 4
    jc .Lchanged
    cmp ecx, edx
    jb .Lchanged
    cmp dword ptr [r9 + 0x14], 0
    jl .Lchanged
    mov rdx, [r9 + 0x18]                // sparse -> dense index
    test rdx, rdx
    jz .Lchanged
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lchanged
    cmp eax, [r9 + 0x50]
    jae .Lchanged
    mov ecx, [r9 + 0x0C]
    test ecx, ecx
    jle .Lchanged
    xor edx, edx
    div ecx                             // block and slot
    cmp eax, [r9 + 0x40]
    jge .Lchanged
    mov rcx, [r9 + 0x38]
    test rcx, rcx
    jz .Lchanged
    mov rcx, [rcx + rax*8]
    test rcx, rcx
    jz .Lchanged
    mov rax, [r8]
    cmp [rcx + rdx*8], rax              // full EntityRef including version
    jne .Lchanged
    imul edx, [r9 + 4]
    add edx, [r9 + 0x14]
    jc .Lchanged
    add rcx, rdx
    mov eax, [r8 + 12]
    mov eax, [rcx + rax]
    xor eax, [r8 + 16]                  // expected value
    test eax, [r8 + 20]                 // compare only the relevant bytes
    jnz .Lchanged
    add r8, 24
    dec r11d
    jns .Lcheck
    mov eax, 1
    ret
.Lchanged:
    xor eax, eax
    ret
NrfwShortcutCheckEnd:
