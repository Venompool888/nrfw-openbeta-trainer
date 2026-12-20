// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// Part of CommandProcessingSystem.Update (SimBridge v8). This range is appended
// to the existing bridge, so it must be self-contained, with no relocations.
// Win64: rcx = BridgeToggles*, rdx = the live Frame*. Called under inHookCount.
// Returns nonzero if the owner disappeared or the worker stopped renewing.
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
    sub rsp, 64                         // shadow space + temporary lookup state
    mov rbx, rcx
    mov rsi, rdx
    mov dword ptr [rsp + 52], 0
    mov r11d, [rbx]                     // requested
    test r11d, r11d
    jnz .Lwindow
    cmp byte ptr [rbx + 7], 0           // F7 can be the only active option
    jz .Lframe

    // A killed trainer cannot run Stop(). Windows destroys its window even
    // on taskkill /T /F. Validate both IDs to reject a recycled window handle.
.Lwindow:
    mov rcx, [rbx + 16]
    lea rdx, [rsp + 32]
    call qword ptr [rbx + 8]            // GetWindowThreadProcessId
    cmp eax, [rbx + 28]
    jne .Lexpired
    mov eax, [rsp + 32]
    cmp eax, [rbx + 24]
    jne .Lexpired
    // The owner can still have a window after its worker has stopped.
    // Spend one callback from the high word. Never overwrite a concurrent
    // renewal or an explicit release from the worker.
    mov eax, [rbx]
.Lbudget:
    mov r11d, eax
    test eax, eax
    jz .Lcosts
    sub r11d, 0x10000
    jb .LbudgetExpired
    lock cmpxchg [rbx], r11d
    jne .Lbudget
    jmp .Lcosts
.LbudgetExpired:
    xor r11d, r11d
    lock cmpxchg [rbx], r11d
    jne .Lbudget
    mov dword ptr [rbx + 104], 0
    jmp .Llost
.Lexpired:
    xor r11d, r11d
    mov [rbx], r11d                     // latch off for BOTH frames
    mov dword ptr [rbx + 104], 0
.Llost:
    mov dword ptr [rsp + 52], 1
.Lcosts:
    cmp byte ptr [rbx + 7], 0
    je .Lframe
.LcostBudget:
    mov eax, [rbx + 104]
    test eax, eax
    jz .LcostExpired
    lea edx, [rax - 1]
    lock cmpxchg [rbx + 104], edx
    jne .LcostBudget
    test edx, edx
    jnz .Lframe
.LcostExpired:
    mov dword ptr [rsp + 52], 1
    mov [rsp + 56], r11d
    call .LrestoreCosts
    mov r11d, [rsp + 56]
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
    cmp byte ptr [rsi + 0x18], 0
    jne .Lreturn
    mov byte ptr [rbx + 6], 0
    jmp .Lreturn
.Lentity:
    cmp dword ptr [rsi + 0xD0], 4096    // includes negative table lengths
    ja .Lreturn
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
    mov eax, 64
    shl eax, cl
    mov [rsp + 36], eax                 // bits in this hero's mask
    // When Verified won the race to apply an effect, the engine can copy
    // those bits to Predicted before this callback. Check the snapshot BEFORE
    // touching any field, even if the owner has already exited. Resolve a
    // full snapshot or an individual resource block at the end of this pass.
    mov dword ptr [rsp + 32], 0         // candidates, observed, set
    cmp byte ptr [rsi + 0x18], 0
    jne .Lfields
    mov al, [rbx + 6]
    mov [rsp + 32], al
.Lfields:
    lea r8, [rbx + 56]                  // ToggleField[6]
.Lfield:
    movzx r10d, byte ptr [r8 + 6]       // one ownership bit per field
    mov al, [rsp + 32]
    test al, al
    jnz .Lselect
    mov al, [rdi]
    or al, r11b
.Lselect:
    test al, r10b
    jz .Lnext

    // Same entity and component guards as GetHeroComponentLoc. The sparse
    // index or block can move between updates. Never cache a component address.
    mov eax, [r8]
    test eax, eax
    jle .Lnext
    cmp eax, [rsi + 0xD0]
    jae .Lnext
    cmp eax, [rsp + 36]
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
    movsxd rcx, dword ptr [r9 + 0x0C]   // block capacity
    test ecx, ecx
    jle .Lnext
    lea rdx, [rcx*8]                    // EntityRef[] must precede payload
    movsxd rax, dword ptr [r9 + 0x14]
    cmp rax, rdx
    jl .Lnext
    movsxd rdx, dword ptr [r9 + 4]
    imul rdx, rcx                       // 64-bit bounds, including last slot
    add rdx, rax
    movsxd rax, dword ptr [r9 + 0x10]
    cmp rax, rdx
    jl .Lnext
    mov rdx, [r9 + 0x18]
    test rdx, rdx
    jz .Lnext
    mov eax, [rbx + 32]
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lnext
    cmp eax, [r9 + 0x50]                // dense index < current component count
    jge .Lnext
    xor edx, edx
    div ecx                             // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lnext
    mov [rsp + 48], eax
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

    cmp byte ptr [rsp + 32], 0
    je .Lapply
    or [rsp + 33], r10b
    test [rcx], al
    jz .Lnext
    or [rsp + 34], r10b
    jmp .Lnext
.Lapply:
    test r11b, r10b
    jz .Lrelease
    mov dl, al
    mov al, [rcx]
    test al, dl
    jnz .Lnext                          // already present: don't claim game-owned bits
    or dl, al
    lock cmpxchg [rcx], dl              // record ownership only after a real 0 -> 1
    jne .Lnext                          // another writer won, retry on next update
    cmp byte ptr [rsi + 0x18], 0
    je .Lclaim
    test [rbx + 4], r10b
    jnz .Lclaim
    test [rbx + 5], r10b
    jnz .Lclaim
    mov edx, r11d
    shr edx, 8
    and dl, r10b
    or [rbx + 6], dl                    // only if Predicted was clear on enable
.Lclaim:
    or [rdi], r10b
    jmp .Ldirty
.Lrelease:
    cmp byte ptr [rsi + 0x18], 0
    jne .Lretire
    test [rbx + 4], r10b
    jnz .Lclear                         // Verified could still copy it back
.Lretire:
    not r10b
    and [rdi], r10b
.Lclear:
    test [rcx], al
    jz .Lnext
    not al
    lock and [rcx], al                  // preserve concurrent unrelated reasons
.Ldirty:
    cmp byte ptr [r9 + 0x5D], 0
    je .Lnext
    mov rcx, [r9 + 0x48]
    test rcx, rcx
    jz .Lnext
    mov eax, [rsp + 48]
    lock bts qword ptr [rcx], rax
.Lnext:
    add r8, 8
    lea rax, [rbx + 104]
    cmp r8, rax
    jb .Lfield
    cmp byte ptr [rsp + 32], 0
    je .Lreturn
    mov al, [rsp + 33]
    mov dl, [rsp + 34]
    cmp al, dl
    je .Lcopy                           // all observable candidates were copied
    // Resource-only dirty blocks can arrive separately. HP and prevent-death
    // share Health. Preserve ambiguous action/AI reasons in mixed snapshots.
    test dl, 1
    jz .Lresources
    and dl, 0x0F                        // HP, stamina, focus and prevent-death
    jmp .Lcopy
.Lresources:
    and dl, 0x07                        // HP, stamina, focus
.Lcopy:
    or [rdi], dl
    not al
    and [rbx + 6], al                   // retry any unavailable components
    mov byte ptr [rsp + 32], 0
    jmp .Lfields
.Lreturn:
    mov eax, [rsp + 52]
    add rsp, 64
    pop rdi
    pop rsi
    pop rbx
    ret

// F7 emergency rollback after loss of both the trainer and its helper.
// UpgradeRecovery::Append supplies the immutable eight-site table. The only
// writable input is the ownership byte. Restore only an exact known change,
// never another editor's bytes. A failed check stays armed for the next tick.
.LrestoreCosts:
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 48
    lea r12, [rip + .LcostTable]
    cmp qword ptr [r12], 0
    je .LcostDone
    lea r13, [r12 + 24 + 8*88]          // reverse order, as in Changes::Restore
.LcostSite:
    movzx eax, byte ptr [r13 + 7]
    bt dword ptr [rbx + 108], eax
    jnc .LcostNext
    mov r14d, [r13]                     // site RVA
    add r14, [r12]                      // current supported image
    mov rdi, r14
    lea rsi, [r13 + 8]                  // original window
    movzx ecx, byte ptr [r13 + 4]
    repe cmpsb
    je .LcostFlush
    mov rdi, r14
    lea rsi, [r13 + 48]                 // expected F7 window
    movzx ecx, byte ptr [r13 + 4]
    repe cmpsb
    jne .LcostNext
    mov rcx, -1                         // current process only
    movzx edx, byte ptr [r13 + 5]
    lea r8, [r13 + rdx + 8]             // original bytes only
    add rdx, r14
    movzx r9d, byte ptr [r13 + 6]
    mov qword ptr [rsp + 32], 0
    call qword ptr [r12 + 8]
    test eax, eax
    jz .LcostNext
.LcostFlush:
    mov rcx, -1
    mov rdx, r14
    movzx r8d, byte ptr [r13 + 4]
    call qword ptr [r12 + 16]
    test eax, eax
    jz .LcostNext
    mov rdi, r14
    lea rsi, [r13 + 8]
    movzx ecx, byte ptr [r13 + 4]
    repe cmpsb
    jne .LcostNext
    movzx eax, byte ptr [r13 + 7]
    lock btr dword ptr [rbx + 108], eax
.LcostNext:
    sub r13, 88
    cmp r13, r12
    ja .LcostSite
.LcostDone:
    cmp dword ptr [rbx + 108], 0
    jne .LcostKeepActive
    mov byte ptr [rbx + 7], 0
.LcostKeepActive:
    add rsp, 48
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    ret
.LcostTable:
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
