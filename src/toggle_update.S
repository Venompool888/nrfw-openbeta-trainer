// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// Part of CommandProcessingSystem.Update (SimBridge v6). This range is appended
// to the existing bridge, so it must be self-contained, with no relocations.
// Win64: rcx = BridgeToggles*, rdx = the live Frame*. Called under inHookCount.
// Only follow the simulation's current ECS. The saved frame identities are
// comparison keys, never pointers to dereference after a scene change.
.intel_syntax noprefix
.text
.globl NrfwToggleUpdate
.globl NrfwToggleUpdateEnd
NrfwToggleUpdate:
    push rbx
    push rsi
    push rdi
    sub rsp, 48                         // shadow space + PID / block index
    mov rbx, rcx
    mov rsi, rdx
    mov r11d, [rbx]                     // requested
    test r11d, r11d
    jz .Lframe

    // A killed trainer cannot run Stop(). Windows destroys its window even
    // on taskkill /T /F. Validate both IDs to reject a recycled window handle.
    mov rcx, [rbx + 16]
    lea rdx, [rsp + 32]
    call qword ptr [rbx + 8]            // GetWindowThreadProcessId
    cmp eax, [rbx + 28]
    jne .Lexpired
    mov eax, [rsp + 32]
    cmp eax, [rbx + 24]
    jne .Lexpired
    mov r11d, [rbx]
    jmp .Lframe
.Lexpired:
    xor r11d, r11d
    mov [rbx], r11d                     // latch off for BOTH frames
.Lframe:
    xor eax, eax
    cmp byte ptr [rsi + 0x18], 0
    sete al                             // 0 = Verified, 1 = Predicted
    cmp [rbx + 40 + rax*8], rsi
    jne .Lreturn
    lea rdi, [rbx + 4 + rax]            // per-frame owned bits
    mov eax, [rbx + 32]                 // EntityRef.Index
    cmp dword ptr [rsi + 0x94], 1048576
    ja .Lreturn
    cmp eax, [rsi + 0x94]
    jae .Lreturn
    mov rdx, [rsi + 0xA0]
    test rdx, rdx
    jz .Lreturn
    shl rax, 4
    mov ecx, [rdx + rax + 4]            // EntityRef.Version
    cmp ecx, [rbx + 36]
    je .Lentity
    test ecx, ecx                       // only retire on a different LIVE entity
    jns .Lreturn
    mov byte ptr [rdi], 0
    jmp .Lreturn
.Lentity:
    mov ecx, [rsi + 0xBC]               // component mask shift
    cmp ecx, 16
    ja .Lreturn
    mov rdx, [rsi + 0xB0]
    test rdx, rdx
    jz .Lreturn
    mov eax, [rbx + 32]
    shl rax, cl
    lea rdx, [rdx + rax*8]
    mov [rsp + 40], rdx                 // start of this hero's mask words
    lea r8, [rbx + 56]                  // ToggleField[6]
.Lfield:
    movzx r10d, byte ptr [r8 + 6]       // one ownership bit per field
    mov al, [rdi]
    or al, r11b
    test al, r10b
    jz .Lnext

    // Same entity and component guards as GetHeroComponentLoc. The sparse
    // index or block can move between updates. Never cache a component address.
    mov eax, [r8]
    test eax, eax
    jle .Lnext
    cmp eax, [rsi + 0xD0]
    jae .Lnext
    mov rdx, [rsp + 40]
    bt qword ptr [rdx], rax
    jnc .Lnext
    mov r9, [rsi + 0xC8]
    test r9, r9
    jz .Lnext
    imul ecx, eax, 0x60
    add r9, rcx
    cmp [r9], eax
    jne .Lnext
    test byte ptr [r9 + 8], 1           // no singleton components
    jnz .Lnext
    movzx ecx, byte ptr [r8 + 4]
    cmp [r9 + 4], ecx                   // stride must include the entire flag byte
    jle .Lnext
    cmp dword ptr [r9 + 0x14], 0
    jl .Lnext
    mov rdx, [r9 + 0x18]
    test rdx, rdx
    jz .Lnext
    mov eax, [rbx + 32]
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lnext
    mov ecx, [r9 + 0x0C]
    test ecx, ecx
    jle .Lnext
    xor edx, edx
    div ecx                             // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lnext
    mov [rsp + 36], eax
    mov rcx, [r9 + 0x38]
    test rcx, rcx
    jz .Lnext
    mov rcx, [rcx + rax*8]
    test rcx, rcx
    jz .Lnext
    mov rax, [rbx + 32]
    cmp [rcx + rdx*8], rax              // dense slot still belongs to this hero
    jne .Lnext
    imul edx, [r9 + 4]
    add edx, [r9 + 0x14]
    add rcx, rdx
    movzx eax, byte ptr [r8 + 4]
    add rcx, rax
    mov al, [r8 + 5]                    // mask in the low byte of this field

    test r11b, r10b
    jz .Lrelease
    test [rcx], al
    jnz .Lnext                          // already present: don't claim game-owned bits
    or [rdi], r10b
    lock or [rcx], al
    jmp .Ldirty
.Lrelease:
    not r10b
    and [rdi], r10b
    not al
    lock and [rcx], al                  // preserve concurrent unrelated reasons
.Ldirty:
    cmp byte ptr [r9 + 0x5D], 0
    je .Lnext
    mov rcx, [r9 + 0x48]
    test rcx, rcx
    jz .Lnext
    mov eax, [rsp + 36]
    lock bts qword ptr [rcx], rax
.Lnext:
    add r8, 8
    lea rax, [rbx + 104]
    cmp r8, rax
    jb .Lfield
.Lreturn:
    add rsp, 48
    pop rdi
    pop rsi
    pop rbx
    ret
NrfwToggleUpdateEnd:

// Wave 2 QoL toggle updater (self-contained, position-independent, no relocations).
// Separate from NrfwToggleUpdate so BridgeToggles[6] stays 100% ABI-compatible.
// Win64: rcx = BridgeQolToggles*, rdx = live Frame*. Called under inHookCount.
// Supports uint16_t component offsets (needed for HeroComponent.DebugFlags at +0xCA8).
.globl NrfwQolToggleUpdate
.globl NrfwQolToggleUpdateEnd
NrfwQolToggleUpdate:
    push rbx
    push rsi
    push rdi
    sub rsp, 48                         // shadow space + PID / block index
    mov rbx, rcx
    mov rsi, rdx
    mov r11d, [rbx]                     // requested
    test r11d, r11d
    jz .Lqframe

    // Validate trainer HWND + PID + TID (same crash/taskkill safety invariant).
    mov rcx, [rbx + 16]
    lea rdx, [rsp + 32]
    call qword ptr [rbx + 8]            // GetWindowThreadProcessId
    cmp eax, [rbx + 28]
    jne .Lqexpired
    mov eax, [rsp + 32]
    cmp eax, [rbx + 24]
    jne .Lqexpired
    mov r11d, [rbx]
    jmp .Lqframe
.Lqexpired:
    xor r11d, r11d
    mov [rbx], r11d                     // latch off for BOTH frames
.Lqframe:
    xor eax, eax
    cmp byte ptr [rsi + 0x18], 0
    sete al                             // 0 = Verified, 1 = Predicted
    cmp [rbx + 40 + rax*8], rsi
    jne .Lqreturn
    lea rdi, [rbx + 4 + rax]            // per-frame owned bits
    mov eax, [rbx + 32]                 // EntityRef.Index
    cmp dword ptr [rsi + 0x94], 1048576
    ja .Lqreturn
    cmp eax, [rsi + 0x94]
    jae .Lqreturn
    mov rdx, [rsi + 0xA0]
    test rdx, rdx
    jz .Lqreturn
    shl rax, 4
    mov ecx, [rdx + rax + 4]            // EntityRef.Version
    cmp ecx, [rbx + 36]
    je .Lqentity
    test ecx, ecx                       // only retire on a different LIVE entity
    jns .Lqreturn
    mov byte ptr [rdi], 0
    jmp .Lqreturn
.Lqentity:
    mov ecx, [rsi + 0xBC]               // component mask shift
    cmp ecx, 16
    ja .Lqreturn
    mov rdx, [rsi + 0xB0]
    test rdx, rdx
    jz .Lqreturn
    mov eax, [rbx + 32]
    shl rax, cl
    lea rdx, [rdx + rax*8]
    mov [rsp + 40], rdx                 // start of this hero's mask words
    lea r8, [rbx + 56]                  // QolToggleField[5]
.Lqfield:
    movzx r10d, byte ptr [r8 + 7]       // request bit
    mov al, [rdi]
    or al, r11b
    test al, r10b
    jz .Lqnext

    mov eax, [r8]                       // componentId
    test eax, eax
    jle .Lqnext
    cmp eax, [rsi + 0xD0]
    jae .Lqnext
    mov rdx, [rsp + 40]
    bt qword ptr [rdx], rax
    jnc .Lqnext
    mov r9, [rsi + 0xC8]
    test r9, r9
    jz .Lqnext
    imul ecx, eax, 0x60
    add r9, rcx
    cmp [r9], eax
    jne .Lqnext
    test byte ptr [r9 + 8], 1           // no singleton components
    jnz .Lqnext
    movzx ecx, word ptr [r8 + 4]        // uint16_t offset (e.g. 0xCA8)
    cmp [r9 + 4], ecx                   // stride must include the target byte
    jle .Lqnext
    cmp dword ptr [r9 + 0x14], 0
    jl .Lqnext
    mov rdx, [r9 + 0x18]
    test rdx, rdx
    jz .Lqnext
    mov eax, [rbx + 32]
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lqnext
    mov ecx, [r9 + 0x0C]
    test ecx, ecx
    jle .Lqnext
    xor edx, edx
    div ecx                             // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lqnext
    mov [rsp + 36], eax
    mov rcx, [r9 + 0x38]
    test rcx, rcx
    jz .Lqnext
    mov rcx, [rcx + rax*8]
    test rcx, rcx
    jz .Lqnext
    mov rax, [rbx + 32]
    cmp [rcx + rdx*8], rax              // dense slot still belongs to this hero
    jne .Lqnext
    imul edx, [r9 + 4]
    add edx, [r9 + 0x14]
    add rcx, rdx
    movzx eax, word ptr [r8 + 4]        // uint16_t offset
    add rcx, rax
    mov al, [r8 + 6]                    // mask byte

    test r11b, r10b
    jz .Lqrelease
    test [rcx], al
    jnz .Lqnext                         // already set: never claim game-owned bits
    or [rdi], r10b
    lock or [rcx], al
    jmp .Lqdirty
.Lqrelease:
    not r10b
    and [rdi], r10b
    not al
    lock and [rcx], al                  // clear only trainer-owned bits
.Lqdirty:
    cmp byte ptr [r9 + 0x5D], 0
    je .Lqnext
    mov rcx, [r9 + 0x48]
    test rcx, rcx
    jz .Lqnext
    mov eax, [rsp + 36]
    lock bts qword ptr [rcx], rax
.Lqnext:
    add r8, 8
    lea rax, [rbx + 96]
    cmp r8, rax
    jb .Lqfield
.Lqreturn:
    add rsp, 48
    pop rdi
    pop rsi
    pop rbx
    ret
NrfwQolToggleUpdateEnd:
