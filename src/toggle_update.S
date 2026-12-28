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
    jnz .LclearBit
    // On Verified, owned[0] just transitioned 1 -> 0. Even if the game already
    // cleared [rcx] without dirtying this block, mark Verified dirty so
    // Predicted syncs 0 and does not strand pendingCopy on rebind.
    cmp byte ptr [rsi + 0x18], 0
    je .Lnext
    jmp .Ldirty
.LclearBit:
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
// UpgradeRecovery::Append supplies the immutable nine-site table. The only
// writable input is the ownership mask. Restore only an exact known change,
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

// Wave 2 QoL toggle updater + Weightless updater (self-contained, position-independent, no relocations).
// Separate from NrfwToggleUpdate so BridgeToggles[6] stays 100% ABI-compatible.
// Win64: rcx = BridgeQolToggles* / BridgeWeightless*, rdx = live Frame*. Called under inHookCount.
// Both share identical 0x00..0x37 header layout so .LqInitFrame/.LqResolveComp/.LqMarkDirty are reused.
.globl NrfwQolToggleUpdate
.globl NrfwQolToggleUpdateEnd
.globl NrfwWeightlessUpdate
.globl NrfwWeightlessUpdateEnd
.globl NrfwMultiplierUpdate
.globl NrfwMultiplierUpdateEnd
NrfwQolToggleUpdate:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 40                         // keep 16-byte stack alignment
    mov rbx, rcx
    mov rsi, rdx
    call .LqInitFrame
    jc .LqReleaseIfIdle                // process-wide restore needs no live ECS entity
    lea r8, [rbx + 56]                  // QolToggleField[5]
.Lqfield:
    movzx r10d, byte ptr [r8 + 7]       // request bit
    mov al, [rdi]
    or al, r11b
    test al, r10b
    jz .Lqnext

    mov eax, [r8]                       // componentId
    movzx ecx, word ptr [r8 + 4]        // uint16_t offset (e.g. 0xCA8)
    inc ecx                             // stride must include target byte
    call .LqResolveComp
    test rax, rax
    jz .Lqnext
    movzx ecx, word ptr [r8 + 4]
    add rcx, rax
    mov al, [r8 + 6]                    // mask byte

    test r11b, r10b
    jz .Lqrelease
    cmp r10b, 0x10                      // only arm after resolving the bound hero
    jne .Lqset
    or r11d, 0x100                      // local scratch, outside the request byte
    test r11d, 0x1000                   // Predicted was clear on enable
    jz .Lqset
    cmp byte ptr [rsi + 0x18], 0
    jne .Lqset
    test [rbx + 4], r10b                // Verified has set the flag since then
    jz .Lqset
    or [rdi], r10b                      // adopt even if Frame::CopyFrom set it first
.Lqset:
    test [rcx], al
    jnz .Lqnext                         // already set: never claim game-owned bits
    or [rdi], r10b
    lock or [rcx], al
    call .LqMarkDirty
    jmp .Lqnext
.Lqrelease:
    not r10b
    and [rdi], r10b
    not al
    lock and [rcx], al                  // clear only trainer-owned bits
    call .LqMarkDirty
.Lqnext:
    add r8, 8
    lea rax, [rbx + 96]
    cmp r8, rax
    jb .Lqfield
    test r11d, 0x100
    jz .LqReleaseIfIdle
    test byte ptr [rbx], 0x10
    jz .LqReleaseIfIdle
    cmp byte ptr [rbx + 7], 0
    jne .Lqreturn
    lea r12, [rip + .LinstagibSite]
    cmp qword ptr [r12], 0
    je .LqConflict
    lea r13, [r12 + 53]                // desired: store HP in AmountTaken
    lea r14, [r12 + 24]                // require exact vanilla window first
    cmp byte ptr [rbx + 6], 0
    jne .LqVerify                      // already ours, never reapply over another editor
    jmp .LqChange

.LqReleaseIfIdle:
    test byte ptr [rbx], 0x10
    jnz .Lqreturn
    mov byte ptr [rbx + 7], 0
    cmp byte ptr [rbx + 6], 0
    je .Lqreturn
    lea r12, [rip + .LinstagibSite]
    cmp qword ptr [r12], 0
    je .LqConflict
    lea r13, [r12 + 24]                // desired: restore original window
    lea r14, [r12 + 53]
    mov rdi, [r12]
    mov rsi, r13
    mov ecx, 29
    repe cmpsb
    je .LqFlush                        // retry a failed flush without rewriting
.LqChange:
    mov rdi, [r12]
    mov rsi, r14
    mov ecx, 29
    repe cmpsb
    jne .LqConflict
    mov byte ptr [rbx + 6], 1          // retain ownership until a verified restore
    mov rcx, -1
    mov rdx, [r12]
    add rdx, 23                        // displacement only, never the opcode
    lea r8, [r13 + 23]
    mov r9d, 1
    mov qword ptr [rsp + 32], 0
    call qword ptr [r12 + 8]
    test eax, eax
    jz .LqConflict
.LqFlush:
    mov rcx, -1
    mov rdx, [r12]
    mov r8d, 29
    call qword ptr [r12 + 16]
    test eax, eax
    jz .LqConflict
.LqVerify:
    mov rdi, [r12]
    mov rsi, r13
    mov ecx, 29
    repe cmpsb
    jne .LqConflict
    lea rax, [r12 + 53]
    cmp r13, rax
    sete byte ptr [rbx + 6]
    jmp .Lqreturn
.LqConflict:
    mov byte ptr [rbx + 7], 1          // report to worker, retry owned restores
.Lqreturn:
    add rsp, 40
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

// Shared header + owner HWND/PID/TID + frame + EntityRef + ECS mask setup.
// Inputs: rbx = Bridge*, rsi = Frame*. Outputs (CF=0): r11d=requested, rdi=&owned[f], r12=maskPtr, r13d=maskBits.
.LqInitFrame:
    sub rsp, 40                         // 32B shadow space + 8B PID scratch; RSP%16==0
    mov r11d, [rbx]                     // requested
    test r11d, r11d
    jz .Lqif_frame
    mov rcx, [rbx + 16]
    lea rdx, [rsp + 32]
    call qword ptr [rbx + 8]            // GetWindowThreadProcessId
    cmp eax, [rbx + 28]
    jne .Lqif_exp
    mov eax, [rsp + 32]
    cmp eax, [rbx + 24]
    jne .Lqif_exp
    mov r11d, [rbx]
    jmp .Lqif_frame
.Lqif_exp:
    xor r11d, r11d
    mov [rbx], r11d                     // latch off for BOTH frames
.Lqif_frame:
    xor eax, eax
    cmp byte ptr [rsi + 0x18], 0
    sete al                             // 0 = Verified, 1 = Predicted
    cmp [rbx + 40 + rax*8], rsi
    jne .Lqif_fail
    lea rdi, [rbx + 4 + rax]            // per-frame owned bits
    mov eax, [rbx + 32]                 // EntityRef.Index
    cmp dword ptr [rsi + 0x94], 1048576
    ja .Lqif_fail
    cmp eax, [rsi + 0x94]
    jae .Lqif_fail
    mov rdx, [rsi + 0xA0]
    test rdx, rdx
    jz .Lqif_fail
    shl rax, 4
    mov ecx, [rdx + rax + 4]            // EntityRef.Version
    cmp ecx, [rbx + 36]
    je .Lqif_ent
    test ecx, ecx                       // only retire on a different LIVE entity
    jns .Lqif_fail
    mov byte ptr [rdi], 0
    jmp .Lqif_fail
.Lqif_ent:
    cmp dword ptr [rsi + 0xD0], 4096    // component table upper bound (rejects negatives)
    ja .Lqif_fail
    mov ecx, [rsi + 0xBC]               // component mask shift
    cmp ecx, 16
    ja .Lqif_fail
    mov rdx, [rsi + 0xB0]
    test rdx, rdx
    jz .Lqif_fail
    mov eax, [rbx + 32]
    shl rax, cl
    lea r12, [rdx + rax*8]              // start of this hero's mask words
    mov r13d, 64
    shl r13d, cl                        // bits in this hero's mask
    add rsp, 40
    clc
    ret
.Lqif_fail:
    add rsp, 40
    stc
    ret

// Shared sparse-set component resolver with full 4096 / block-offset / 64-bit bounds guards.
// Inputs: rbx=Bridge*, rsi=Frame*, r12=maskPtr, r13d=maskBits, eax=compId, ecx=minStrideEnd.
// Outputs: rax=component payload ptr (0 on failure), r9=sparseSet*, r14d=blockIdx.
// Preserves: rbx, rsi, rdi, r8, r10, r11, r12, r13.
.LqResolveComp:
    test eax, eax
    jle .Lqrc_zero
    cmp eax, [rsi + 0xD0]
    jae .Lqrc_zero
    cmp eax, r13d
    jae .Lqrc_zero
    bt qword ptr [r12], rax
    jnc .Lqrc_zero
    mov r9, [rsi + 0xC8]
    test r9, r9
    jz .Lqrc_zero
    imul edx, eax, 0x60
    add r9, rdx
    cmp [r9], eax
    jne .Lqrc_zero
    test byte ptr [r9 + 8], 1           // no singleton components
    jnz .Lqrc_zero
    cmp [r9 + 4], ecx                   // stride must include entire written field
    jl .Lqrc_zero
    movsxd rcx, dword ptr [r9 + 0x0C]   // block capacity
    test ecx, ecx
    jle .Lqrc_zero
    lea rdx, [rcx*8]                    // EntityRef[] must precede payload
    movsxd rax, dword ptr [r9 + 0x14]
    cmp rax, rdx
    jl .Lqrc_zero
    movsxd rdx, dword ptr [r9 + 4]
    imul rdx, rcx                       // 64-bit bounds, including last slot
    add rdx, rax
    movsxd rax, dword ptr [r9 + 0x10]
    cmp rax, rdx
    jl .Lqrc_zero
    mov rdx, [r9 + 0x18]
    test rdx, rdx
    jz .Lqrc_zero
    mov eax, [rbx + 32]
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lqrc_zero
    cmp eax, [r9 + 0x50]                // dense index < current component count
    jge .Lqrc_zero
    xor edx, edx
    div ecx                             // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lqrc_zero
    mov r14d, eax
    mov rcx, [r9 + 0x38]
    test rcx, rcx
    jz .Lqrc_zero
    mov rcx, [rcx + rax*8]
    test rcx, rcx
    jz .Lqrc_zero
    mov rax, [rbx + 32]
    cmp [rcx + rdx*8], rax              // dense slot still belongs to this hero
    jne .Lqrc_zero
    imul edx, [r9 + 4]
    add edx, [r9 + 0x14]
    lea rax, [rcx + rdx]
    ret
.Lqrc_zero:
    xor eax, eax
    ret

.LqMarkDirty:
    cmp byte ptr [r9 + 0x5D], 0
    je .Lqmd_ret
    mov rcx, [r9 + 0x48]
    test rcx, rcx
    jz .Lqmd_ret
    mov eax, r14d
    lock bts qword ptr [rcx], rax
.Lqmd_ret:
    ret
NrfwQolToggleUpdateEnd:

// P1 Weightless updater (SimBridge v11): 5-field featherweight override + native StatsSystem self-heal restore.
// Win64: rcx = BridgeWeightless*, rdx = live Frame*. Called under inHookCount.
NrfwWeightlessUpdate:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 40
    mov rbx, rcx
    mov rsi, rdx
    call .LqInitFrame
    jc .Lqreturn
    test r11d, r11d
    jz .Lwrelease

    xor r10d, r10d                      // non-zero if at least one target component resolved
    // 1) StatsComponent._Stats_[53] (EquippedWeight) = 0ULL
    mov eax, [rbx + 0x38]
    movzx ecx, word ptr [rbx + 0x44]
    add ecx, 8
    call .LqResolveComp
    test rax, rax
    jz .LwHero
    mov r10b, 1
    movzx ecx, word ptr [rbx + 0x44]
    cmp qword ptr [rax + rcx], 0
    je .LwHero
    mov qword ptr [rax + rcx], 0
    call .LqMarkDirty

.LwHero:
    // 2) HeroComponent: LoadRatio=0, MovementSpeedMultiplier=72090(1.10x), WeightClass=0
    movzx ecx, word ptr [rbx + 0x48]
    add ecx, 8
    movzx edx, word ptr [rbx + 0x4A]
    add edx, 8
    cmp edx, ecx
    cmova ecx, edx
    movzx edx, word ptr [rbx + 0x4C]
    add edx, 4
    cmp edx, ecx
    cmova ecx, edx
    mov eax, [rbx + 0x3C]
    call .LqResolveComp
    test rax, rax
    jz .LwStam
    mov r10b, 1
    movzx ecx, word ptr [rbx + 0x48]
    mov r8, [rax + rcx]
    mov qword ptr [rax + rcx], 0
    movzx ecx, word ptr [rbx + 0x4A]
    mov rdx, [rbx + 0x50]
    mov r11, [rax + rcx]
    mov [rax + rcx], rdx
    xor r11, rdx
    or r8, r11
    movzx ecx, word ptr [rbx + 0x4C]
    mov edx, [rax + rcx]
    mov dword ptr [rax + rcx], 0
    or r8, rdx
    jz .LwStam
    call .LqMarkDirty

.LwStam:
    // 3) StaminaComponent.m_weightClassRegen = 65536 (1.00x)
    mov eax, [rbx + 0x40]
    movzx ecx, word ptr [rbx + 0x4E]
    add ecx, 8
    call .LqResolveComp
    test rax, rax
    jz .LwClaim
    mov r10b, 1
    movzx ecx, word ptr [rbx + 0x4E]
    mov rdx, [rbx + 0x58]
    cmp [rax + rcx], rdx
    je .LwClaim
    mov [rax + rcx], rdx
    call .LqMarkDirty

.LwClaim:
    test r10b, r10b
    jz .Lqreturn
    mov byte ptr [rdi], 1
    jmp .Lqreturn

.Lwrelease:
    // Native self-heal restore: clear owned[frameIdx] and trigger StatsComponent.m_updateRequested = 1.
    cmp byte ptr [rdi], 0
    je .Lqreturn
    mov byte ptr [rdi], 0
    mov eax, [rbx + 0x38]
    movzx ecx, word ptr [rbx + 0x46]
    inc ecx
    call .LqResolveComp
    test rax, rax
    jz .Lqreturn
    movzx ecx, word ptr [rbx + 0x46]
    mov byte ptr [rax + rcx], 1
    call .LqMarkDirty
    jmp .Lqreturn
NrfwWeightlessUpdateEnd:

// SimBridge v12 Personal Multipliers updater (self-contained, position-independent, no relocations).
// Shares 0x00..0x37 header layout with BridgeQolToggles/BridgeWeightless to reuse .LqInitFrame/.LqResolveComp/.LqMarkDirty.
// Win64: rcx = BridgeMultipliers*, rdx = live Frame*. Called under inHookCount.
// Bit 0 (kMultExp):     HeroComponent.ExpMultiplier (int64_t Q16.16 FP)
// Bit 1 (kMultInsight): StatsComponent._Stats_[0x81] IncomingClassInsight (PackedStatValue uint64_t)
NrfwMultiplierUpdate:
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push rbp
    sub rsp, 32                         // entry RSP%16==8; 7 pushes=56B -> RSP%16==0; 32B -> RSP%16==0
    mov rbx, rcx
    mov rsi, rdx
    call .LqInitFrame
    jc .Lmreturn
    lea rbp, [rbx + 0x58]               // rbp = &savedVanillaExp[frameIdx] (0=Verified, 1=Predicted)
    cmp byte ptr [rsi + 0x18], 0
    jnz .LmFrameReady
    add rbp, 8
.LmFrameReady:

    // ---- 1) HeroComponent.ExpMultiplier (bit 0) ----
    mov al, [rdi]
    or al, r11b
    test al, 1
    jz .LmInsight
    mov eax, [rbx + 0x38]               // compHero
    movzx ecx, word ptr [rbx + 0x40]    // offHeroExpMult
    add ecx, 8
    call .LqResolveComp
    movzx ecx, word ptr [rbx + 0x40]
    mov dl, 1
    test r11b, 1
    jnz .LmExpApply
    call .LmRelease
    jmp .LmInsight
.LmExpApply:
    test rax, rax
    jz .LmInsight
    add rcx, rax                        // rcx = &heroComp->ExpMultiplier
    mov r8, [rcx]                       // r8 = curExpFp
    mov r10, [rbx + 0x48]               // r10 = target expMultFp (Q16.16)
    call .LmCheckState
    jc .LmInsight
    mov rax, r8
    imul rax, r10
    add rax, 0x8000
    sar rax, 16
    call .LmCommit

.LmInsight:
    // ---- 2) StatsComponent._Stats_[0x81] IncomingClassInsight (bit 1) ----
    add rbp, 0x30                       // rbp = &savedVanillaInsight[frameIdx]
    mov al, [rdi]
    or al, r11b
    test al, 2
    jz .Lmreturn
    movzx ecx, word ptr [rbx + 0x42]    // offStatsInsight (_Stats_ + 0x81*8)
    add ecx, 8
    movzx edx, word ptr [rbx + 0x44]    // offStatsUpdateReq (m_updateRequested)
    inc edx
    cmp edx, ecx
    cmova ecx, edx
    mov eax, [rbx + 0x3C]               // compStats
    call .LqResolveComp
    movzx ecx, word ptr [rbx + 0x42]
    mov dl, 2
    test r11b, 2
    jnz .LmInsApply
    mov [rsp], rax                      // preserve statsComp across .LmRelease/.LqMarkDirty
    call .LmRelease
    mov rax, [rsp]
    test rax, rax
    jz .Lmreturn
    movzx ecx, word ptr [rbx + 0x44]
    mov byte ptr [rax + rcx], 1         // StatsComponent.m_updateRequested = 1 (native self-heal)
    call .LqMarkDirty
    jmp .Lmreturn

.LmInsApply:
    test rax, rax
    jz .Lmreturn
    add rcx, rax                        // rcx = &statsComp->_Stats_[0x81]
    mov [rsp], rcx                      // save slotPtr
    mov r8, [rcx]                       // r8 = curPacked (uint64_t)
    mov r10, [rbx + 0x50]               // r10 = target insightMultFp (Q16.16)
    call .LmCheckState
    jc .Lmreturn

    // Unpack upper 16 bits (compoundingPercentage: sign:1, exp:4, mant:11, bias +0x10000)
    // matching PackedStatValue::Unpack (GameAssembly.dll 0x90D8FA).
    mov [rsp + 8], r8                   // preserve low 48 bits (baseValue + percentage)
    mov rax, r8
    shr rax, 48                         // eax = cp16
    mov edx, eax
    and edx, 0x7FF                      // edx = mant (0..2047)
    mov ecx, eax
    shr ecx, 11
    and ecx, 0x0F                       // ecx = exp (0..15)
    shl edx, cl                         // rdx = absDelta (zero-extended, <= 0x3FF8000)
    test ax, ax                         // sign bit is bit 15 of ax
    jns .LmInsUnpPos
    neg rdx
.LmInsUnpPos:
    add rdx, 0x10000                    // rdx = vanilla compoundingPercentage Q16.16 FP

    // Multiply by insightMultFp (matching StatValue::Combine rounding) and clamp to [-0x3FF8000, +0x3FF8000]
    imul rdx, r10
    add rdx, 0x8000
    sar rdx, 16
    sub rdx, 0x10000                    // rdx = newDelta
    mov eax, 0x3FF8000                  // +kMaxDelta (2047 << 15 -> 1024.5x max)
    cmp rdx, rax
    cmovg rdx, rax
    neg rax
    cmp rdx, rax
    cmovl rdx, rax

    // Pack newDelta into 16 bits (sign:1, exp:4, mant:11) matching PackedStatValue::PackField (0x959FD8)
    xor r8d, r8d                        // packed16 = 0
    test edx, edx                       // clamped value fits in signed 32-bit edx
    jz .LmInsCombine
    jns .LmInsAbs
    neg edx                             // edx = absVal (1..0x3FF8000)
    bts r8d, 15                         // sign bit = 1
.LmInsAbs:
    bsr ecx, edx                        // ecx = msb (0..25)
    sub ecx, 10                         // shift = (msb + 1) - 11
    jle .LmInsShiftZero
    // Round-half-to-even (matching 0x95AE88): rounded = (absVal + ((1 << (shift-1)) - 1) + lsb) >> shift
    mov eax, 1
    shl eax, cl
    shr eax, 1
    dec eax                             // eax = (1 << (shift-1)) - 1
    add eax, edx                        // eax = absVal + halfMinus1
    shr edx, cl
    and edx, 1                          // edx = lsb
    add edx, eax                        // edx = absVal + halfMinus1 + lsb
    shr edx, cl                         // edx = rounded
    cmp edx, 0x800
    jb .LmInsPackBits
    shr edx, 1
    inc ecx
    cmp ecx, 15
    jbe .LmInsPackBits
    mov ecx, 15
    mov edx, 0x7FF
.LmInsPackBits:
    shl ecx, 11
    or r8d, ecx
.LmInsShiftZero:
    or r8d, edx
.LmInsCombine:
    mov word ptr [rsp + 14], r8w        // overwrite bits [48..63] of preserved vanillaPacked
    mov rax, [rsp + 8]                  // full 64-bit newPacked
    mov rcx, [rsp]                      // slotPtr
    mov dl, 2
    call .LmCommit

.Lmreturn:
    add rsp, 32
    pop rbp
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret

// Shared multiplier state helpers (rbp=&savedVanilla[f], +0x10=lastWritten[f], +0x20=lastApplied[f]).
// When frameIdx==1 (Predicted), [rbx+4]=owned[0], [rbp-0x08]=savedVanilla[0], [rbp+0x08]=lastWritten[0], [rbp+0x18]=lastApplied[0].
// .LmCheckState: Inputs dl=bit, r8=cur, r10=targetMult. Output CF=1 steady-state skip; CF=0 r8=vanillaBase.
// Clobbers: rax, flags. Preserves: rbx, rcx, rdx, rsi, rdi, rbp, r9, r10, r11, r12, r13, r14.
.LmCheckState:
    test [rdi], dl
    jz .Lmcs_cap
    cmp r8, [rbp + 0x10]
    jne .Lmcs_cap
    cmp r10, [rbp + 0x20]
    je .Lmcs_skip
    mov r8, [rbp + 0x00]
    clc
    ret
.Lmcs_cap:
    // On Predicted (frameIdx==1), Quantum sync copies Verified component blocks into Predicted.
    // If Verified owns this bit and cur == lastWritten[0], adopt savedVanilla[0] instead of compounding cur.
    cmp byte ptr [rsi + 0x18], 0
    jne .Lmcs_fresh
    test [rbx + 4], dl
    jz .Lmcs_fresh
    cmp r8, [rbp + 0x08]
    jne .Lmcs_fresh
    mov rax, [rbp - 0x08]
    mov [rbp + 0x00], rax
    cmp r10, [rbp + 0x18]
    jne .Lmcs_rescale_ver
    mov [rbp + 0x10], r8
    mov [rbp + 0x20], r10
    or [rdi], dl
    stc
    ret
.Lmcs_rescale_ver:
    mov r8, rax
    clc
    ret
.Lmcs_fresh:
    mov [rbp + 0x00], r8
    clc
    ret
.Lmcs_skip:
    stc
    ret

// .LmCommit: Inputs dl=bit, rax=newVal, rcx=slotPtr, r10=targetMult.
.LmCommit:
    mov [rcx], rax
    mov [rbp + 0x10], rax
    mov [rbp + 0x20], r10
    or [rdi], dl
    jmp .LqMarkDirty

// .LmRelease: Inputs dl=bit, rax=compPtr(or 0), rcx=fieldOff.
.LmRelease:
    test rax, rax
    jz .Lmr_ret
    not dl
    and [rdi], dl
    mov r8, [rbp + 0x10]
    mov r10, [rbp + 0x00]
    xor edx, edx
    mov [rbp + 0x10], rdx
    mov [rbp + 0x20], rdx
    cmp [rax + rcx], r8
    jne .Lmr_ret
    mov [rax + rcx], r10
    jmp .LqMarkDirty
.Lmr_ret:
    ret
.LinstagibSite:                         // immutable instagib::Site appended by BuildSimBridgeStub
NrfwMultiplierUpdateEnd:
