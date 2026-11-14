.intel_syntax noprefix

.data
.p2align 3
.globl fd_ret
fd_ret: .quad 0, 0, 0, 0, 0, 0, 0, 0, 0
.globl fd_ice_jump
fd_ice_jump: .quad 0
.globl fd_mission_id
fd_mission_id: .word 0
.p2align 2
fd_tmp_pica: .long 0
fd_tmp_cut: .long 0

.section .rdata,"dr"
.p2align 2
fd_c_115: .long 0x42E60000
fd_c_0: .long 0
fd_c_0_2: .long 0x3E4CCCCD

.text

.globl fd_stub_mission
fd_stub_mission:
    movzx eax, word ptr [rdi+0x104]
    mov word ptr [rip+fd_mission_id], ax
    jmp qword ptr [rip+fd_ret+0]

.globl fd_stub_treasure
fd_stub_treasure:
    mov dword ptr [rdi+0x104], eax
    mov word ptr [rip+fd_mission_id], ax
    jmp qword ptr [rip+fd_ret+8]

.globl fd_stub_pica
fd_stub_pica:
    movss dword ptr [r10], xmm1
    pushfq
    cmp word ptr [rip+fd_mission_id], 22
    jne 1f
    movss dword ptr [rip+fd_tmp_pica], xmm1
    cmp dword ptr [rip+fd_tmp_pica], 0x3DE147AE
    jg 1f
    mov dword ptr [r10], 0x3F800000
1:  popfq
    jmp qword ptr [rip+fd_ret+16]

.globl fd_stub_gate
fd_stub_gate:
    movss dword ptr [rax+0x10], xmm0
    pushfq
    cmp word ptr [rip+fd_mission_id], 9
    jne 1f
    comiss xmm0, dword ptr [rip+fd_c_115]
    jb 1f
    mov dword ptr [rax+0x10], 0x42700000
1:  popfq
    jmp qword ptr [rip+fd_ret+24]

.globl fd_stub_cutscene
fd_stub_cutscene:
    cmp word ptr [rip+fd_mission_id], 5
    je 5f
    movss dword ptr [rip+fd_tmp_cut], xmm1
    cmp dword ptr [rip+fd_tmp_cut], 0x3CA3D70A
    jl 1f
    movss xmm1, dword ptr [rip+fd_c_0]
1:  movss dword ptr [rsi+0x34], xmm1
    jmp qword ptr [rip+fd_ret+32]
5:  movss dword ptr [rip+fd_tmp_cut], xmm1
    cmp dword ptr [rip+fd_tmp_cut], 0x3E570A3D
    jl 1b
    movss xmm1, dword ptr [rip+fd_c_0_2]
    jmp 1b

.globl fd_stub_fade
fd_stub_fade:
    movss dword ptr [r13+0x68], xmm1
    cmp dword ptr [r13-0x150], -0x40800000
    jne 1f
    cmp dword ptr [r13-0x14C], -0x40800000
    jne 1f
    cmp dword ptr [r13-0x148], -0x40800000
    jne 1f
    mov dword ptr [r13+0x68], 0x42C80000
1:  jmp qword ptr [rip+fd_ret+40]

.globl fd_stub_door
fd_stub_door:
    cmp word ptr [rip+fd_mission_id], 13
    je 1f
    mov dword ptr [rdi+0x12E0], 0x40C00000
1:  movss xmm0, dword ptr [rdi+0x12E0]
    jmp qword ptr [rip+fd_ret+48]

.globl fd_stub_wall
fd_stub_wall:
    cmp word ptr [rip+fd_mission_id], 13
    je 1f
    mov dword ptr [rdi+0xC], 0x40C00000
    jmp qword ptr [rip+fd_ret+56]
1:  movss dword ptr [rdi+0xC], xmm0
    jmp qword ptr [rip+fd_ret+56]

.globl fd_stub_ice
fd_stub_ice:
    lea rsi, [rdi+0x12E4]
    cmp word ptr [rip+fd_mission_id], 14
    je 1f
    jmp qword ptr [rip+fd_ret+64]
1:  jmp qword ptr [rip+fd_ice_jump]
