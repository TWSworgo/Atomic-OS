; Atomic OS - Multiboot2 64-bit Long Mode Bootstrap
; Atom Kernel Entry Point

bits 32

section .multiboot_header
align 8
mb2_start:
    dd 0xE85250D6                                   ; Multiboot2 magic
    dd 0                                            ; Architecture: i386 (protected mode)
    dd mb2_end - mb2_start                          ; Header length
    dd -(0xE85250D6 + 0 + (mb2_end - mb2_start))    ; Checksum

    ; Framebuffer request tag (1280 x 720 x 32bpp)
align 8
    dw 5                                            ; type: framebuffer
    dw 0                                            ; flags: optional=0 (preferred)
    dd 20                                           ; size
    dd 1280                                         ; width
    dd 720                                          ; height
    dd 32                                           ; depth

    ; End tag
align 8
    dw 0
    dw 0
    dd 8
mb2_end:

section .bss
align 4096
pml4_table:
    resb 4096
pdpt_table:
    resb 4096
pd_tables:
    resb 4096 * 4                                   ; 4 GiB identity map (4 x 512 x 2 MiB)

align 16
stack_bottom:
    resb 1048576                                    ; 1 MiB kernel stack
stack_top:

mb2_magic_save:
    resd 1
mb2_info_save:
    resd 1

section .rodata
align 16
gdt64:
    dq 0                                            ; Null descriptor
.code: equ $ - gdt64
    dq (1 << 43) | (1 << 44) | (1 << 47) | (1 << 53) ; 64-bit code segment
.data: equ $ - gdt64
    dq (1 << 41) | (1 << 44) | (1 << 47)            ; 64-bit data segment
.pointer:
    dw $ - gdt64 - 1
    dq gdt64

section .text
global _start
extern atom_kernel_main

_start:
    cli
    mov esp, stack_top

    ; Save Multiboot2 magic (eax) and info pointer (ebx)
    mov [mb2_magic_save], eax
    mov [mb2_info_save], ebx

    ; Setup identity-mapped 4-level page tables for first 4 GiB (2 MiB huge pages)
    mov eax, pdpt_table
    or eax, 0b11                                    ; Present + Writable
    mov [pml4_table], eax

    ; Link 4 PD tables into PDPT[0..3]
    xor ecx, ecx
.link_pdpt:
    mov eax, ecx
    shl eax, 12                                     ; ecx * 4096
    add eax, pd_tables
    or eax, 0b11                                    ; Present + Writable
    mov [pdpt_table + ecx * 8], eax
    inc ecx
    cmp ecx, 4
    jl .link_pdpt

    ; Fill 4 * 512 = 2048 PD entries (each maps 2 MiB => 4 GiB total)
    xor ecx, ecx
.fill_pd:
    mov eax, ecx
    shl eax, 21                                     ; physical addr = ecx * 2 MiB
    ; Handle 32-bit shift overflow above 2 GiB:
    mov edx, ecx
    shr edx, 11                                     ; upper 32 bits of (ecx << 21)
    or eax, 0b10000011                              ; Present + Writable + Huge (2 MiB)
    mov [pd_tables + ecx * 8], eax
    mov [pd_tables + ecx * 8 + 4], edx
    inc ecx
    cmp ecx, 2048
    jl .fill_pd

    ; Load CR3 with PML4
    mov eax, pml4_table
    mov cr3, eax

    ; Enable PAE (CR4.PAE = bit 5) and OSFXSR/OSXMMEXCPT for SSE
    mov eax, cr4
    or eax, (1 << 5) | (1 << 9) | (1 << 10)
    mov cr4, eax

    ; Enable Long Mode (IA32_EFER.LME = bit 8)
    mov ecx, 0xC0000080
    rdmsr
    or eax, (1 << 8)
    wrmsr

    ; Enable Paging (CR0.PG = bit 31) and clear EM / set MP for SSE
    mov eax, cr0
    and eax, ~(1 << 2)
    or eax, (1 << 1) | (1 << 31)
    mov cr0, eax

    ; Load 64-bit GDT and far jump to 64-bit code
    lgdt [gdt64.pointer]
    jmp gdt64.code:long_mode_start

bits 64
long_mode_start:
    mov ax, gdt64.data
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Setup 64-bit stack (16-byte aligned)
    mov rsp, stack_top
    and rsp, -16

    ; Call atom_kernel_main(uint64_t magic, uint64_t mb2_info_addr)
    mov edi, [rel mb2_magic_save]
    mov esi, [rel mb2_info_save]
    call atom_kernel_main

.hang:
    cli
    hlt
    jmp .hang
