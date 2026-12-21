// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// In-band Photon Quantum 0x17 (CheatPlayerCommand inside MoonQuantumCommand)
// same-tick dual-trainer prototype for Open Beta Build 27544212 (36880).
// Self-contained position-independent x64 (zero relocations, W^X clean).
// Guarded strictly by #ifdef NRFW_COOP_SYNC_PROTO on the trainer side.
//
// Exports (copied verbatim into SimBridge RX page):
//   int32_t NrfwCoopSyncSelfTest(CoopSyncProto* rcx, Frame* rdx);
//   int32_t NrfwCoopSyncSend(CoopSyncProto* rcx, Frame* rdx);
//   int32_t NrfwCoopSyncRx(CoopSyncProto* rcx, Frame* rdx);
.intel_syntax noprefix
.text

.equ COOP_MAGIC_LO,        0x5746524E       // "NRFW"
.equ COOP_MAGIC_HI,        0x504F4F43       // "COOP"
.equ COOP_INNER_ID,        0x0017           // PlayerCommandIdentifier::CheatPlayerCommand
.equ CHEAT_CMD_SIZE,       0x7B0            // Build 36880 CheatPlayerCommand struct size
.equ CHEAT_OFF_MAGIC,      0x70C            // uint64_t magic
.equ CHEAT_OFF_PARAM1,     0x714            // uint64_t param1 (nonce / itemGuid)
.equ CHEAT_OFF_PARAM2,     0x75C            // uint32_t param2 (count / test value)
.equ CHEAT_OFF_PACKED_OP,  0x788            // uint32_t op | (target << 8) | (mask << 16)

.equ ST_TEST_P1_LO,        0x89ABCDEF
.equ ST_TEST_P1_HI,        0x01234567
.equ ST_TEST_P2,           0x12345678
.equ ST_TEST_OP,           0xA5B6C7D8

// CoopSyncProto offsets (must match static_asserts in src/memory_engine.cpp)
.equ P_ENABLED,            0x00
.equ P_SELFTEST,           0x04
.equ P_GAME,               0x08
.equ P_MOON_CMD_CLASS,     0x10
.equ P_FN_OBJ_NEW,         0x18
.equ P_FN_MOON_CTOR,       0x20
.equ P_FN_READ_U16,        0x28
.equ P_FN_CHEAT_SER,       0x30
.equ P_FN_SEND_CMD,        0x38
.equ P_FN_GET_CMD_CNT,     0x40
.equ P_FN_GET_CMD,         0x48
.equ P_FN_FIND_ASSET,      0x50
.equ P_FIND_ASSET_SLOT,    0x58
.equ P_FN_CREATE_INTO,     0x60
.equ P_HERO_ITEM_CLASS,    0x68
.equ P_COMP_PLAYER_CTRL,   0x70
.equ P_COMP_HEALTH,        0x74
.equ P_COMP_STAMINA,       0x78
.equ P_COMP_FOCUS,         0x7C
.equ P_COMP_SPECIAL,       0x80
.equ P_COMP_AITARGET,      0x84
.equ P_LOCAL_PLAYER_REF,   0x88
.equ P_TX_OP,              0x8C
.equ P_TX_TARGET,          0x90
.equ P_TX_MASK,            0x94
.equ P_TX_PARAM1,          0x98
.equ P_TX_PARAM2,          0xA0
.equ P_WIRE_BYTES,         0xA8
.equ P_MAX_CMD_BYTES,      0xAC
.equ P_TX_COUNT,           0xB0
.equ P_LAST_TX_SEQ,        0xB4
.equ P_LAST_TX_RES,        0xB8
.equ P_LAST_TX_NONCE,      0xBC
.equ P_RX_COUNT,           0xC0
.equ P_LAST_RX_TICK,       0xC4
.equ P_LAST_RX_SENDER,     0xC8
.equ P_LAST_RX_OP,         0xCC
.equ P_LAST_RX_TARGET,     0xD0
.equ P_LAST_RX_MASK,       0xD4
.equ P_LAST_RX_NONCE,      0xD8
.equ P_LAST_RX_RES,        0xE0
.equ P_LAST_RX_PARAM2,     0xE4
.equ P_LAST_RX_XFER_ST,    0xE8
.equ P_LAST_RX_XFER_MOV,   0xEC
.equ P_CREATE_PARAMS,      0xF0

// Frame / BitStream / Component offsets (Build 36880 verified)
.equ F_VERIFIED,           0x18
.equ F_NUMBER,             0x28
.equ F_CAPACITY,           0x94
.equ F_INFO,               0xA0
.equ F_MASKS,              0xB0
.equ F_MASK_SHIFT,         0xBC
.equ F_SPARSE_SETS,        0xC8
.equ F_SPARSE_LEN,         0xD0

.equ BS_PTR,               0x10
.equ BS_LENGTH,            0x14
.equ BS_OFFSET,            0x18
.equ BS_DATA,              0x20
.equ BS_WRITING,           0x28             // 1 = write, 0 = read (verified @ 0x8c5a50)

.equ CTRL_HERO,            0x1E8
.equ CTRL_PLAYER,          0x248

.equ HP_AMOUNT,            0x00
.equ HP_CAP,               0x08
.equ HP_MAX,               0x28
.equ HP_PREVENT_DEATH,     0x40
.equ HP_INFINITE,          0x48
.equ HP_PREVENT_BIT,       0x08

.equ ST_AMOUNT,            0x00
.equ ST_CAP,               0x10
.equ ST_MAX,               0x20
.equ ST_INFINITE,          0x3C

.equ FO_AMOUNT,            0x00
.equ FO_CAP,               0x08
.equ FO_MAX,               0x10
.equ FO_INFINITE,          0x28

.equ SPEC_FLAGS,           0x00
.equ SPEC_INVINC_BIT,      0x10

.equ AIT_REASONS,          0xB0
.equ AIT_DEBUG_BIT,        0x08

.equ ITEM_SRC_LOOT,        3
.equ XFER_ALL_OR_NOTHING,  3
.equ XFER_SKIP_DIST_LOOT,  2

// Stack layout for all 3 entry points (RSP % 16 == 0 after sub rsp, 0x868)
.equ S_CLONE,              0x50             // 0x40 bytes BitStream clone
.equ S_P,                  0x90             // int32
.equ S_CNT,                0x94             // int32
.equ S_J,                  0x98             // int32
.equ S_HANDLED,            0x9C             // int32
.equ S_HERO,               0xA0             // EntityRef (8 bytes)
.equ S_MASK,               0xA8             // uint32
.equ S_OP,                 0xAC             // uint32
.equ S_BUF,                0xB0             // 0x7B0 bytes CheatPlayerCommand
.equ S_FRAME_SZ,           0x868            // 2152 B (< 4096 B guard page)

.globl NrfwCoopSyncProtoStart
.globl NrfwCoopSyncSelfTest
.globl NrfwCoopSyncSend
.globl NrfwCoopSyncRx
.globl NrfwCoopSyncProtoEnd

NrfwCoopSyncProtoStart:

// Helper: zero CheatPlayerCommand buffer at [rdi], preserving rdi.
.Lzero_buf:
    push rdi
    xor eax, eax
    mov ecx, CHEAT_CMD_SIZE / 8
    rep stosq
    pop rdi
    ret

// Helper: copy 0x40 bytes from rsi (src) to rdi (dst)
.Lclone_stream:
    mov rax, [rsi + 0x00]
    mov [rdi + 0x00], rax
    mov rax, [rsi + 0x08]
    mov [rdi + 0x08], rax
    mov rax, [rsi + 0x10]
    mov [rdi + 0x10], rax
    mov rax, [rsi + 0x18]
    mov [rdi + 0x18], rax
    mov rax, [rsi + 0x20]
    mov [rdi + 0x20], rax
    mov rax, [rsi + 0x28]
    mov [rdi + 0x28], rax
    mov rax, [rsi + 0x30]
    mov [rdi + 0x30], rax
    mov rax, [rsi + 0x38]
    mov [rdi + 0x38], rax
    ret

// Helper: resolve maxCommandBytes from game->_session->_commandSerializer->_config
// rcx = game; returns eax = maxCommandBytes (0 if unreadable/invalid)
.Lread_max_cmd_bytes:
    xor eax, eax
    test rcx, rcx
    jz .Lrmcb_done
    mov rcx, [rcx + 0xC0]                   // session
    test rcx, rcx
    jz .Lrmcb_done
    mov rcx, [rcx + 0x88]                   // _commandSerializer
    test rcx, rcx
    jz .Lrmcb_done
    mov rcx, [rcx + 0x28]                   // serializer._config
    test rcx, rcx
    jz .Lrmcb_done
    mov edx, [rcx + 0x1C]                   // maxSize
    cmp edx, 3
    jl .Lrmcb_done
    lea eax, [rdx - 2]
.Lrmcb_done:
    ret

// Helper: allocate MoonQuantumCommand(isWriting=1), write 0x0017 LE header.
// rbx = CoopSyncProto*. Returns rax = cmd (0 on failure), rdx = stream.
.Lalloc_and_write_hdr:
    sub rsp, 0x28
    mov rcx, [rbx + P_MOON_CMD_CLASS]
    call qword ptr [rbx + P_FN_OBJ_NEW]
    test rax, rax
    jz .Lawh_fail
    mov [rsp + 0x20], rax
    mov rcx, rax
    mov edx, 1                              // isWriting = true (verified @ 0x8c5a50)
    xor r8d, r8d
    call qword ptr [rbx + P_FN_MOON_CTOR]
    mov rax, [rsp + 0x20]
    mov rdx, [rax + 0x28]                   // cmd->Stream
    test rdx, rdx
    jz .Lawh_fail
    mov r8, [rdx + BS_DATA]                 // Il2CppArray<byte>*
    test r8, r8
    jz .Lawh_fail
    mov ecx, [rdx + BS_PTR]                 // _ptr (bits)
    test ecx, ecx
    js .Lawh_fail
    test ecx, 7                             // must be byte-aligned
    jnz .Lawh_fail
    lea r9d, [ecx + 16]
    cmp r9d, [rdx + BS_LENGTH]              // must fit 16 bits
    jg .Lawh_fail
    mov r10d, ecx
    shr r10d, 3
    mov r11, [r8 + 0x18]                    // array length (bytes)
    lea ecx, [r10d + 2]
    movsxd rcx, ecx
    cmp rcx, r11
    ja .Lawh_fail
    mov word ptr [r8 + r10 + 0x20], COOP_INNER_ID
    mov [rdx + BS_PTR], r9d
    add rsp, 0x28
    ret
.Lawh_fail:
    xor eax, eax
    xor edx, edx
    add rsp, 0x28
    ret

// Helper: fill effective max (cap if cap > 0 && cap < max, else max)
// rcx = Component*, rdx = capOff, r8 = maxOff (amount at +0x00)
.Lfill_fp_max:
    mov rax, [rcx + r8]                     // m_maxAmount
    mov r9, [rcx + rdx]                     // m_cap
    test r9, r9
    jle .Lffm_store
    cmp r9, rax
    jge .Lffm_store
    mov rax, r9
.Lffm_store:
    mov [rcx + 0x00], rax
    ret

// Helper: lookup hero component pointer for EntityRef in r8 on Frame* r9.
// r10d = componentId, r11d = required minimum byte size.
// Returns rax = component pointer (or 0 if missing/invalid).
// Preserves rbx, rsi, rdi, rbp, r12-r15.
.Lfind_comp:
    xor eax, eax
    test r10d, r10d
    jle .Lfc_done
    cmp dword ptr [r9 + F_CAPACITY], 1048576
    ja .Lfc_done
    cmp r8d, [r9 + F_CAPACITY]
    jae .Lfc_done
    mov rcx, [r9 + F_INFO]
    test rcx, rcx
    jz .Lfc_done
    mov edx, r8d
    shl rdx, 4
    shr r8, 32                              // r8d = expected version (wait: restore full EntityRef in rcx)
    mov eax, edx                            // unused
    mov eax, r8d
    test eax, eax
    jns .Lfc_fail                           // require active bit
    cmp eax, [rcx + rdx + 4]
    jne .Lfc_fail
    // Component mask check
    cmp dword ptr [r9 + F_SPARSE_LEN], 4096
    ja .Lfc_fail
    cmp r10d, [r9 + F_SPARSE_LEN]
    jae .Lfc_fail
    mov ecx, [r9 + F_MASK_SHIFT]
    cmp ecx, 16
    ja .Lfc_fail
    mov eax, 64
    shl eax, cl
    cmp r10d, eax
    jae .Lfc_fail
    mov rax, [r9 + F_MASKS]
    test rax, rax
    jz .Lfc_fail
    shr rdx, 4                              // entity index
    mov r8, rdx                             // save entity index
    shl rdx, cl
    lea rcx, [rax + rdx*8]
    bt qword ptr [rcx], r10
    jnc .Lfc_fail
    // SparseSet lookup
    mov rax, [r9 + F_SPARSE_SETS]
    test rax, rax
    jz .Lfc_fail
    imul ecx, r10d, 0x60
    add rax, rcx                            // rax = SparseSetRaw*
    cmp [rax], r10d
    jne .Lfc_fail
    test byte ptr [rax + 8], 1              // reject singletons
    jnz .Lfc_fail
    cmp [rax + 4], r11d                     // stride >= required size
    jl .Lfc_fail
    movsxd rcx, dword ptr [rax + 0x0C]      // block capacity
    test ecx, ecx
    jle .Lfc_fail
    mov rdx, [rax + 0x18]                   // lookupPtr
    test rdx, rdx
    jz .Lfc_fail
    movzx edx, word ptr [rdx + r8*2]
    cmp edx, 0xFFFF
    je .Lfc_fail
    cmp edx, [rax + 0x50]                   // dense < count
    jge .Lfc_fail
    // Compute block = edx / ecx, slot = edx % ecx
    push rax
    mov eax, edx
    xor edx, edx
    div ecx                                 // eax = block, edx = slot
    pop rcx                                 // rcx = SparseSetRaw*
    cmp eax, [rcx + 0x40]                   // block < blockArrayCount
    jge .Lfc_fail
    mov r10, [rcx + 0x38]                   // denseBlockArray
    test r10, r10
    jz .Lfc_fail
    mov r10, [r10 + rax*8]                  // block data ptr
    test r10, r10
    jz .Lfc_fail
    // Verify dense slot belongs to expected entity index (r8d)
    cmp dword ptr [r10 + rdx*8], r8d
    jne .Lfc_fail
    // Mark changed if trackChanges != 0
    cmp byte ptr [rcx + 0x5D], 0
    je .Lfc_no_track
    mov r11, [rcx + 0x48]                   // denseBlockChanged
    test r11, r11
    jz .Lfc_no_track
    mov byte ptr [r11 + rax], 1
.Lfc_no_track:
    imul edx, [rcx + 4]                     // slot * stride
    add edx, [rcx + 0x14]                   // + denseBlockOffset
    lea rax, [r10 + rdx]
    ret
.Lfc_fail:
    xor eax, eax
.Lfc_done:
    ret

// Helper: find unique hero EntityRef for 1-based playerRef in ecx on Frame* rdx.
// r8d = compPlayerController. Returns rax = EntityRef (0 if missing/duplicate).
.Lfind_hero_by_player:
    xor eax, eax
    cmp ecx, 1
    jl .Lfhp_done
    cmp ecx, 32
    jg .Lfhp_done
    test r8d, r8d
    jle .Lfhp_done
    cmp dword ptr [rdx + F_SPARSE_LEN], 4096
    ja .Lfhp_done
    cmp r8d, [rdx + F_SPARSE_LEN]
    jae .Lfhp_done
    mov r9, [rdx + F_SPARSE_SETS]
    test r9, r9
    jz .Lfhp_done
    imul r10d, r8d, 0x60
    add r9, r10                             // r9 = SparseSetRaw* for PlayerController
    cmp [r9], r8d
    jne .Lfhp_done
    cmp dword ptr [r9 + 4], 0x24C           // stride >= CTRL_PLAYER + 4
    jl .Lfhp_done
    mov r10d, [r9 + 0x50]                   // count
    test r10d, r10d
    jle .Lfhp_done
    cmp r10d, 32
    jg .Lfhp_done
    mov r11d, [r9 + 0x0C]                   // block capacity
    test r11d, r11d
    jle .Lfhp_done
    cmp dword ptr [r9 + 0x14], 0            // denseBlockOffset >= 0
    jl .Lfhp_done
    push rbx
    push rsi
    push rdi
    xor ebx, ebx                            // i = 0
    xor rsi, rsi                            // foundHero = 0
    xor edi, edi                            // foundCount = 0
.Lfhp_loop:
    cmp ebx, r10d
    jge .Lfhp_end
    mov eax, ebx
    xor edx, edx
    div r11d                                // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lfhp_bad
    mov r8, [r9 + 0x38]
    test r8, r8
    jz .Lfhp_bad
    mov r8, [r8 + rax*8]
    test r8, r8
    jz .Lfhp_bad
    imul edx, [r9 + 4]
    add edx, [r9 + 0x14]
    add r8, rdx                             // ctrl*
    cmp [r8 + CTRL_PLAYER], ecx
    jne .Lfhp_next
    mov rsi, [r8 + CTRL_HERO]
    inc edi
    cmp edi, 1
    jg .Lfhp_bad                            // duplicate controller for same player
.Lfhp_next:
    inc ebx
    jmp .Lfhp_loop
.Lfhp_bad:
    xor rsi, rsi
    xor edi, edi
.Lfhp_end:
    mov rax, rsi
    cmp edi, 1
    je .Lfhp_pop
    xor eax, eax
.Lfhp_pop:
    pop rdi
    pop rsi
    pop rbx
.Lfhp_done:
    ret

// ============================================================================
// int32_t NrfwCoopSyncSelfTest(CoopSyncProto* rcx, Frame* rdx)
// 1-shot round-trip self-test inside game thread (zero network send).
// ============================================================================
NrfwCoopSyncSelfTest:
    push rbx
    push rsi
    push rdi
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, S_FRAME_SZ

    mov rbx, rcx
    mov rsi, rdx
    cmp dword ptr [rbx + P_ENABLED], 0
    je .Lst_err_ptr
    cmp qword ptr [rbx + P_MOON_CMD_CLASS], 0
    je .Lst_err_ptr
    cmp qword ptr [rbx + P_FN_OBJ_NEW], 0
    je .Lst_err_ptr
    cmp qword ptr [rbx + P_FN_MOON_CTOR], 0
    je .Lst_err_ptr
    cmp qword ptr [rbx + P_FN_READ_U16], 0
    je .Lst_err_ptr
    cmp qword ptr [rbx + P_FN_CHEAT_SER], 0
    je .Lst_err_ptr

    // Fill CheatPlayerCommand buffer with test pattern
    lea rdi, [rsp + S_BUF]
    call .Lzero_buf
    mov eax, COOP_MAGIC_LO
    mov dword ptr [rdi + CHEAT_OFF_MAGIC + 0], eax
    mov eax, COOP_MAGIC_HI
    mov dword ptr [rdi + CHEAT_OFF_MAGIC + 4], eax
    mov eax, ST_TEST_P1_LO
    mov dword ptr [rdi + CHEAT_OFF_PARAM1 + 0], eax
    mov eax, ST_TEST_P1_HI
    mov dword ptr [rdi + CHEAT_OFF_PARAM1 + 4], eax
    mov dword ptr [rdi + CHEAT_OFF_PARAM2], ST_TEST_P2
    mov dword ptr [rdi + CHEAT_OFF_PACKED_OP], ST_TEST_OP

    call .Lalloc_and_write_hdr
    test rax, rax
    jz .Lst_err_alloc
    mov r12, rax                            // cmd
    mov r13, rdx                            // stream
    mov r14d, [r13 + BS_OFFSET]             // orig offset (bytes)

    // Serialize into stream (writing mode)
    lea rcx, [rsp + S_BUF]
    mov rdx, r13
    xor r8d, r8d
    call qword ptr [rbx + P_FN_CHEAT_SER]

    // Measure wire bytes = (ptr - offset*8 + 7) >> 3
    mov eax, r14d
    shl eax, 3                              // start bit
    mov ecx, [r13 + BS_PTR]
    sub ecx, eax
    cmp ecx, 16
    jl .Lst_err_ovf
    add ecx, 7
    shr ecx, 3
    mov [rbx + P_WIRE_BYTES], ecx
    mov r15d, ecx                           // saved wire bytes

    // Read maxCommandBytes from game serializer config (0 if unavailable)
    mov rcx, [rbx + P_GAME]
    call .Lread_max_cmd_bytes
    mov [rbx + P_MAX_CMD_BYTES], eax

    // Clone BitStream onto stack for non-mutating READ round-trip
    mov rsi, r13
    lea rdi, [rsp + S_CLONE]
    call .Lclone_stream
    mov eax, [rsp + S_CLONE + BS_OFFSET]
    shl eax, 3
    mov [rsp + S_CLONE + BS_PTR], eax
    mov eax, [r13 + BS_PTR]
    mov [rsp + S_CLONE + BS_LENGTH], eax
    mov byte ptr [rsp + S_CLONE + BS_WRITING], 0

    // Read uint16 inner ID
    lea rcx, [rsp + S_CLONE]
    xor edx, edx
    call qword ptr [rbx + P_FN_READ_U16]
    cmp ax, COOP_INNER_ID
    jne .Lst_err_id

    // Zero buffer and deserialize back from cloned stream
    lea rdi, [rsp + S_BUF]
    call .Lzero_buf
    lea rcx, [rsp + S_BUF]
    lea rdx, [rsp + S_CLONE]
    xor r8d, r8d
    call qword ptr [rbx + P_FN_CHEAT_SER]

    // Verify all 4 fields bitwise
    lea rdi, [rsp + S_BUF]
    cmp dword ptr [rdi + CHEAT_OFF_MAGIC + 0], COOP_MAGIC_LO
    jne .Lst_err_rt
    cmp dword ptr [rdi + CHEAT_OFF_MAGIC + 4], COOP_MAGIC_HI
    jne .Lst_err_rt
    cmp dword ptr [rdi + CHEAT_OFF_PARAM1 + 0], ST_TEST_P1_LO
    jne .Lst_err_rt
    cmp dword ptr [rdi + CHEAT_OFF_PARAM1 + 4], ST_TEST_P1_HI
    jne .Lst_err_rt
    cmp dword ptr [rdi + CHEAT_OFF_PARAM2], ST_TEST_P2
    jne .Lst_err_rt
    cmp dword ptr [rdi + CHEAT_OFF_PACKED_OP], ST_TEST_OP
    jne .Lst_err_rt

    // Check maxCommandBytes limit if known (> 0)
    mov eax, [rbx + P_MAX_CMD_BYTES]
    test eax, eax
    jz .Lst_ok
    cmp r15d, eax
    ja .Lst_err_size

.Lst_ok:
    mov eax, 1
    jmp .Lst_store
.Lst_err_ptr:
    mov eax, -10
    jmp .Lst_store
.Lst_err_alloc:
    mov eax, -11
    jmp .Lst_store
.Lst_err_id:
    mov eax, -13
    jmp .Lst_store
.Lst_err_rt:
    mov eax, -14
    jmp .Lst_store
.Lst_err_size:
    mov eax, -15
    jmp .Lst_store
.Lst_err_ovf:
    mov eax, -16
.Lst_store:
    mov [rbx + P_SELFTEST], eax
    add rsp, S_FRAME_SZ
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rdi
    pop rsi
    pop rbx
    ret

// ============================================================================
// int32_t NrfwCoopSyncSend(CoopSyncProto* rcx, Frame* rdx)
// Builds standalone MoonQuantumCommand(0x0017) + CheatPlayerCommand and sends
// via QuantumGame.SendCommand(game, localPlayerRef - 1, cmd, nullptr).
// ============================================================================
NrfwCoopSyncSend:
    push rbx
    push rsi
    push rdi
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, S_FRAME_SZ

    mov rbx, rcx
    cmp dword ptr [rbx + P_ENABLED], 0
    je .Ltx_err_cfg
    cmp dword ptr [rbx + P_SELFTEST], 1
    jne .Ltx_err_cfg
    cmp qword ptr [rbx + P_GAME], 0
    je .Ltx_err_cfg
    cmp qword ptr [rbx + P_FN_SEND_CMD], 0
    je .Ltx_err_cfg
    mov r14d, [rbx + P_LOCAL_PLAYER_REF]
    cmp r14d, 1
    jl .Ltx_err_player
    cmp r14d, 4
    jg .Ltx_err_player

    call .Lalloc_and_write_hdr
    test rax, rax
    jz .Ltx_err_alloc
    mov r12, rax                            // cmd
    mov r13, rdx                            // stream

    lea rdi, [rsp + S_BUF]
    call .Lzero_buf
    mov dword ptr [rdi + CHEAT_OFF_MAGIC + 0], COOP_MAGIC_LO
    mov dword ptr [rdi + CHEAT_OFF_MAGIC + 4], COOP_MAGIC_HI
    mov rax, [rbx + P_TX_PARAM1]
    mov [rdi + CHEAT_OFF_PARAM1], rax
    mov eax, [rbx + P_TX_PARAM2]
    mov [rdi + CHEAT_OFF_PARAM2], eax

    // packedOp = (txOp & 0xFF) | ((txTarget & 0xFF) << 8) | ((txMask & 0xFFFF) << 16)
    mov eax, [rbx + P_TX_OP]
    and eax, 0xFF
    mov ecx, [rbx + P_TX_TARGET]
    and ecx, 0xFF
    shl ecx, 8
    or eax, ecx
    mov ecx, [rbx + P_TX_MASK]
    and ecx, 0xFFFF
    shl ecx, 16
    or eax, ecx
    mov [rdi + CHEAT_OFF_PACKED_OP], eax

    lea rcx, [rsp + S_BUF]
    mov rdx, r13
    xor r8d, r8d
    call qword ptr [rbx + P_FN_CHEAT_SER]

    // QuantumGame.SendCommand(game, playerRef - 1, cmd, nullptr)
    mov rcx, [rbx + P_GAME]
    lea edx, [r14d - 1]                     // 0-based playerSlot!
    mov r8, r12
    xor r9d, r9d
    call qword ptr [rbx + P_FN_SEND_CMD]
    test eax, eax
    jnz .Ltx_err_send
    inc dword ptr [rbx + P_TX_COUNT]
    mov eax, 1
    jmp .Ltx_store
.Ltx_err_cfg:
    mov eax, -20
    jmp .Ltx_store
.Ltx_err_player:
    mov eax, -21
    jmp .Ltx_store
.Ltx_err_alloc:
    mov eax, -22
    jmp .Ltx_store
.Ltx_err_send:
    and eax, 0x7FFF
    add eax, 100
    neg eax
.Ltx_store:
    mov [rbx + P_LAST_TX_RES], eax
    add rsp, S_FRAME_SZ
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rdi
    pop rsi
    pop rbx
    ret

// ============================================================================
// int32_t NrfwCoopSyncRx(CoopSyncProto* rcx, Frame* rdx)
// Runs AFTER origUpdate on Verified frames only. Non-mutating stream clone.
// Iterates p = 1..4 ascending, j = 0..count-1 ascending for full determinism.
// ============================================================================
NrfwCoopSyncRx:
    push rbx
    push rsi
    push rdi
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, S_FRAME_SZ

    mov rbx, rcx
    mov rbp, rdx                            // rbp = live Frame*
    mov dword ptr [rsp + S_HANDLED], 0
    cmp dword ptr [rbx + P_ENABLED], 0
    je .Lrx_done
    cmp dword ptr [rbx + P_SELFTEST], 1
    jne .Lrx_done
    test rbp, rbp
    jz .Lrx_done
    cmp byte ptr [rbp + F_VERIFIED], 0
    je .Lrx_done
    cmp qword ptr [rbx + P_FN_GET_CMD_CNT], 0
    je .Lrx_done
    cmp qword ptr [rbx + P_FN_GET_CMD], 0
    je .Lrx_done

    mov dword ptr [rsp + S_P], 1
.Lrx_player_loop:
    cmp dword ptr [rsp + S_P], 4
    jg .Lrx_done

    mov rcx, rbp
    mov edx, [rsp + S_P]
    xor r8d, r8d
    call qword ptr [rbx + P_FN_GET_CMD_CNT]
    test eax, eax
    jle .Lrx_next_player
    cmp eax, 64
    jle .Lrx_cnt_ok
    mov eax, 64
.Lrx_cnt_ok:
    mov [rsp + S_CNT], eax
    mov dword ptr [rsp + S_J], 0

.Lrx_cmd_loop:
    mov eax, [rsp + S_J]
    cmp eax, [rsp + S_CNT]
    jge .Lrx_next_player

    mov rcx, rbp
    mov edx, [rsp + S_P]
    mov r8d, eax
    xor r9d, r9d
    call qword ptr [rbx + P_FN_GET_CMD]
    test rax, rax
    jz .Lrx_next_cmd
    mov rcx, [rbx + P_MOON_CMD_CLASS]
    cmp [rax], rcx                          // *(cmd) == MoonQuantumCommandClass
    jne .Lrx_next_cmd
    mov rsi, [rax + 0x28]                   // live cmd->Stream
    test rsi, rsi
    jz .Lrx_next_cmd

    // Non-mutating stack clone of cmd->Stream
    lea rdi, [rsp + S_CLONE]
    call .Lclone_stream
    cmp qword ptr [rsp + S_CLONE + BS_DATA], 0
    je .Lrx_next_cmd
    mov eax, [rsp + S_CLONE + BS_OFFSET]
    shl eax, 3
    mov [rsp + S_CLONE + BS_PTR], eax
    lea ecx, [eax + 16]
    cmp ecx, [rsp + S_CLONE + BS_LENGTH]
    jg .Lrx_next_cmd
    mov byte ptr [rsp + S_CLONE + BS_WRITING], 0

    // Read uint16 inner command ID
    lea rcx, [rsp + S_CLONE]
    xor edx, edx
    call qword ptr [rbx + P_FN_READ_U16]
    cmp ax, COOP_INNER_ID
    jne .Lrx_next_cmd

    // Zero buffer & deserialize CheatPlayerCommand from cloned stream
    lea rdi, [rsp + S_BUF]
    call .Lzero_buf
    lea rcx, [rsp + S_BUF]
    lea rdx, [rsp + S_CLONE]
    xor r8d, r8d
    call qword ptr [rbx + P_FN_CHEAT_SER]

    lea rdi, [rsp + S_BUF]
    cmp dword ptr [rdi + CHEAT_OFF_MAGIC + 0], COOP_MAGIC_LO
    jne .Lrx_next_cmd
    cmp dword ptr [rdi + CHEAT_OFF_MAGIC + 4], COOP_MAGIC_HI
    jne .Lrx_next_cmd

    // Valid trainer 0x17 command! Record telemetry.
    mov r12, [rdi + CHEAT_OFF_PARAM1]       // param1 (nonce / itemGuid)
    mov r13d, [rdi + CHEAT_OFF_PARAM2]      // param2 (count)
    mov r14d, [rdi + CHEAT_OFF_PACKED_OP]   // packedOp
    mov eax, r14d
    and eax, 0xFF                           // op
    mov [rsp + S_OP], eax
    mov ecx, r14d
    shr ecx, 8
    and ecx, 0xFF                           // targetPlayerRef
    mov r15d, ecx
    mov edx, r14d
    shr edx, 16
    and edx, 0xFFFF                         // mask (low=change, high=state)
    mov [rsp + S_MASK], edx

    inc dword ptr [rbx + P_RX_COUNT]
    mov ecx, [rbp + F_NUMBER]
    mov [rbx + P_LAST_RX_TICK], ecx
    mov ecx, [rsp + S_P]
    mov [rbx + P_LAST_RX_SENDER], ecx
    mov [rbx + P_LAST_RX_OP], eax
    mov [rbx + P_LAST_RX_TARGET], r15d
    mov [rbx + P_LAST_RX_MASK], edx
    mov [rbx + P_LAST_RX_NONCE], r12
    mov [rbx + P_LAST_RX_PARAM2], r13d
    inc dword ptr [rsp + S_HANDLED]

    // Dispatch op
    cmp eax, 1                              // kCoopSyncOpPing
    je .Lrx_op_ping
    cmp eax, 2                              // kCoopSyncOpSetToggles
    je .Lrx_op_toggles
    cmp eax, 3                              // kCoopSyncOpGiveItem
    je .Lrx_op_give
    mov eax, -3
    jmp .Lrx_save_res

.Lrx_op_ping:
    mov eax, 1
    jmp .Lrx_save_res

.Lrx_op_toggles:
    mov ecx, r15d
    mov rdx, rbp
    mov r8d, [rbx + P_COMP_PLAYER_CTRL]
    call .Lfind_hero_by_player
    test rax, rax
    jz .Lrx_err_hero
    mov [rsp + S_HERO], rax
    mov r14d, [rsp + S_MASK]                // low=changeMask, high=stateMask

    // Bit 0 (F1): HealthComponent m_infiniteEnabled + one-shot fill
    test r14d, 0x01
    jz .Ltg_f2
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_HEALTH]
    mov r11d, 0x49
    call .Lfind_comp
    test rax, rax
    jz .Ltg_f2
    test r14d, 0x0100
    jz .Ltg_f1_off
    mov byte ptr [rax + HP_INFINITE], 1
    mov rcx, rax
    mov edx, HP_CAP
    mov r8d, HP_MAX
    call .Lfill_fp_max
    jmp .Ltg_f2
.Ltg_f1_off:
    mov byte ptr [rax + HP_INFINITE], 0

.Ltg_f2:
    // Bit 1 (F2): StaminaComponent m_infiniteEnabled + one-shot fill
    test r14d, 0x02
    jz .Ltg_f3
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_STAMINA]
    mov r11d, 0x3D
    call .Lfind_comp
    test rax, rax
    jz .Ltg_f3
    test r14d, 0x0200
    jz .Ltg_f2_off
    mov byte ptr [rax + ST_INFINITE], 1
    mov rcx, rax
    mov edx, ST_CAP
    mov r8d, ST_MAX
    call .Lfill_fp_max
    jmp .Ltg_f3
.Ltg_f2_off:
    mov byte ptr [rax + ST_INFINITE], 0

.Ltg_f3:
    // Bit 2 (F3): FocusComponent m_infiniteEnabled + one-shot fill
    test r14d, 0x04
    jz .Ltg_f4
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_FOCUS]
    mov r11d, 0x29
    call .Lfind_comp
    test rax, rax
    jz .Ltg_f4
    test r14d, 0x0400
    jz .Ltg_f3_off
    mov byte ptr [rax + FO_INFINITE], 1
    mov rcx, rax
    mov edx, FO_CAP
    mov r8d, FO_MAX
    call .Lfill_fp_max
    jmp .Ltg_f4
.Ltg_f3_off:
    mov byte ptr [rax + FO_INFINITE], 0

.Ltg_f4:
    // Bit 3 (F4): SpecialState.Flags |= 0x10 & Health.m_preventDeath |= 0x08
    test r14d, 0x08
    jz .Ltg_f5
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_SPECIAL]
    mov r11d, 0x08
    call .Lfind_comp
    test rax, rax
    jz .Ltg_f4_hp
    test r14d, 0x0800
    jz .Ltg_f4_sp_off
    or qword ptr [rax + SPEC_FLAGS], SPEC_INVINC_BIT
    jmp .Ltg_f4_hp
.Ltg_f4_sp_off:
    and qword ptr [rax + SPEC_FLAGS], ~SPEC_INVINC_BIT
.Ltg_f4_hp:
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_HEALTH]
    mov r11d, 0x44
    call .Lfind_comp
    test rax, rax
    jz .Ltg_f5
    test r14d, 0x0800
    jz .Ltg_f4_hp_off
    or dword ptr [rax + HP_PREVENT_DEATH], HP_PREVENT_BIT
    jmp .Ltg_f5
.Ltg_f4_hp_off:
    and dword ptr [rax + HP_PREVENT_DEATH], ~HP_PREVENT_BIT

.Ltg_f5:
    // Bit 4 (F5): AiTargetable.Reasons |= 0x08
    test r14d, 0x10
    jz .Ltg_done
    mov r8, [rsp + S_HERO]
    mov r9, rbp
    mov r10d, [rbx + P_COMP_AITARGET]
    mov r11d, 0xB2
    call .Lfind_comp
    test rax, rax
    jz .Ltg_done
    test r14d, 0x1000
    jz .Ltg_f5_off
    or word ptr [rax + AIT_REASONS], AIT_DEBUG_BIT
    jmp .Ltg_done
.Ltg_f5_off:
    and word ptr [rax + AIT_REASONS], ~AIT_DEBUG_BIT
.Ltg_done:
    mov eax, 1
    jmp .Lrx_save_res

.Lrx_op_give:
    test r12, r12
    jz .Lrx_err_asset
    cmp qword ptr [rbx + P_FN_FIND_ASSET], 0
    je .Lrx_err_asset
    cmp qword ptr [rbx + P_FN_CREATE_INTO], 0
    je .Lrx_err_asset
    mov ecx, r15d
    mov rdx, rbp
    mov r8d, [rbx + P_COMP_PLAYER_CTRL]
    call .Lfind_hero_by_player
    test rax, rax
    jz .Lrx_err_hero
    mov [rsp + S_HERO], rax

    // Resolve HeroItemData* via fnFindAsset(frame, itemGuid, findAssetSlot)
    mov rcx, rbp
    mov rdx, r12
    mov r8, [rbx + P_FIND_ASSET_SLOT]
    call qword ptr [rbx + P_FN_FIND_ASSET]
    test rax, rax
    jz .Lrx_err_asset

    // Verify HeroItemData inheritance (+0x130 depth, +0xC8 hierarchy)
    mov r8, [rbx + P_HERO_ITEM_CLASS]
    test r8, r8
    jz .Lrx_err_class
    mov rcx, [rax]
    test rcx, rcx
    jz .Lrx_err_class
    movzx edx, byte ptr [r8 + 0x130]
    test edx, edx
    jz .Lrx_err_class
    cmp byte ptr [rcx + 0x130], dl
    jb .Lrx_err_class
    mov rcx, [rcx + 0xC8]
    test rcx, rcx
    jz .Lrx_err_class
    cmp [rcx + rdx*8 - 8], r8
    jne .Lrx_err_class

    // Verify AssetObject.Guid (+0x18) == param1 (r12)
    cmp [rax + 0x18], r12
    jne .Lrx_err_guid

    // Clamp count >= 1 (and <= 50 for non-stackables)
    mov r9, rax                             // itemData*
    mov eax, r13d
    test eax, eax
    jg .Lgv_cnt_pos
    mov eax, 1
.Lgv_cnt_pos:
    cmp dword ptr [r9 + 0x80], 1
    jg .Lgv_cnt_ok
    cmp eax, 50
    jle .Lgv_cnt_ok
    mov eax, 50
.Lgv_cnt_ok:
    mov [rsp + 0x20], rax                   // count

    // Zero createParamsScratch[0x40], disjoint 24-byte stack TransferResult sret ([rsp+S_BUF]),
    // and mailbox summary fields (status +0xE8, moved +0xEC).
    lea rdi, [rbx + P_CREATE_PARAMS]
    xor eax, eax
    mov [rdi + 0x00], rax
    mov [rdi + 0x08], rax
    mov [rdi + 0x10], rax
    mov [rdi + 0x18], rax
    mov [rdi + 0x20], rax
    mov [rdi + 0x28], rax
    mov [rdi + 0x30], rax
    mov [rdi + 0x38], rax
    lea rcx, [rsp + S_BUF]                  // disjoint 24-byte sret buffer (0x18 B)
    mov [rcx + 0x00], rax
    mov [rcx + 0x08], rax
    mov [rcx + 0x10], rax
    mov dword ptr [rbx + P_LAST_RX_XFER_ST], 0
    mov dword ptr [rbx + P_LAST_RX_XFER_MOV], 0

    // CreateInto(sret=&stackXferRes, frame, hero, itemData, count, Loot, AllOrNothing, SkipDistLoot, &createParams, nullptr)
    mov rdx, rbp
    mov r8, [rsp + S_HERO]
    mov qword ptr [rsp + 0x28], ITEM_SRC_LOOT
    mov qword ptr [rsp + 0x30], XFER_ALL_OR_NOTHING
    mov qword ptr [rsp + 0x38], XFER_SKIP_DIST_LOOT
    mov [rsp + 0x40], rdi
    mov qword ptr [rsp + 0x48], 0
    call qword ptr [rbx + P_FN_CREATE_INTO]
    movzx eax, byte ptr [rsp + S_BUF + 0x00]
    mov byte ptr [rbx + P_LAST_RX_XFER_ST], al
    mov eax, dword ptr [rsp + S_BUF + 0x04]
    mov dword ptr [rbx + P_LAST_RX_XFER_MOV], eax
    mov eax, 1
    jmp .Lrx_save_res

.Lrx_err_hero:
    mov eax, -5
    jmp .Lrx_save_res
.Lrx_err_asset:
    mov eax, -1
    jmp .Lrx_save_res
.Lrx_err_class:
    mov eax, -6
    jmp .Lrx_save_res
.Lrx_err_guid:
    mov eax, -2
.Lrx_save_res:
    mov [rbx + P_LAST_RX_RES], eax

.Lrx_next_cmd:
    inc dword ptr [rsp + S_J]
    jmp .Lrx_cmd_loop
.Lrx_next_player:
    inc dword ptr [rsp + S_P]
    jmp .Lrx_player_loop

.Lrx_done:
    mov eax, [rsp + S_HANDLED]
    add rsp, S_FRAME_SZ
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rdi
    pop rsi
    pop rbx
    ret

NrfwCoopSyncProtoEnd:
