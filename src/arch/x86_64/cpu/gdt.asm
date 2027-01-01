; ============================================================================
; GDT & TSS — FYDELISTECH OS (x86_64 Long Mode)
; Ring 0 = Kernel | Ring 3 = Usuario
; ============================================================================
bits 64
default rel

%define RSP0_STACK_SIZE 16384           ; 16 KB dedicados para pilha de Ring 0 (TSS.RSP0)
%define TSS_SIZE        104

section .text
global gdt_init
global gdt_flush
global tss_set_rsp0

; ============================================================================
; INICIALIZACAO DA GDT + TSS
; ============================================================================
gdt_init:
    cli
    push rbx
    push rbp
    push r12
    push r13                                ; 4 pushes de 8 bytes = 32 bytes (alinhado em 16 bytes após call)

    ; 0. Garante descritores base da GDT integros (valores 64-bit via RAX)
    lea rdx, [rel gdt]
    xor eax, eax
    mov [rdx + 0x00], rax                   ; 0x00 — Nulo

    mov rax, 0x00AF9A000000FFFF
    mov [rdx + 0x08], rax                   ; 0x08 — Kernel Code 64-bit (Ring 0, L=1)

    mov rax, 0x00CF92000000FFFF
    mov [rdx + 0x10], rax                   ; 0x10 — Kernel Data (Ring 0, G=1)

    mov rax, 0x00CFF2000000FFFF
    mov [rdx + 0x18], rax                   ; 0x18 — User Data   (Ring 3, G=1)

    mov rax, 0x00AFFA000000FFFF
    mov [rdx + 0x20], rax                   ; 0x20 — User Code 64-bit (Ring 3, L=1)

    ; 1. Zera a estrutura TSS e configura RSP0 e IOPB offset
    lea rdi, [rel tss64]
    xor eax, eax
    mov ecx, TSS_SIZE / 4
    rep stosd

    lea rax, [rel rsp0_stack_top]
    mov [rel tss64 + 4], rax                ; RSP0 (offset 4 na TSS 64-bit)
    mov word [rel tss64 + 102], TSS_SIZE    ; Sem I/O bitmap dentro do TSS

    ; 2. Preenche endereco base da TSS no descritor de 16 bytes (exatamente em 0x28)
    lea rax, [rel tss64]
    lea rdx, [rel gdt_tss]

    mov word [rdx + 0], TSS_SIZE - 1
    mov [rdx + 2], ax
    shr rax, 16
    mov byte [rdx + 4], al
    mov byte [rdx + 5], 0x89                ; P=1, DPL=0, TSS 64-bit Available
    mov byte [rdx + 6], 0x00
    mov byte [rdx + 7], ah
    shr rax, 16
    mov dword [rdx + 8], eax
    mov dword [rdx + 12], 0

    ; 3. GDTR: limite (2 bytes) + base linear (8 bytes)
    lea rax, [rel gdt]
    lea rdx, [rel gdt_descriptor]
    mov word [rdx], gdt_fim - gdt - 1       ; 56 - 1 = 55 (0x37)
    mov [rdx + 2], rax

    lgdt [rel gdt_descriptor]
    call gdt_flush

    ; 4. Carrega Task Register com o seletor 0x28
    xor eax, eax
    mov ax, 0x28
    ltr ax

    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

; ----------------------------------------------------------------------------
; Recarrega segmentos e CS com a nova GDT
; ----------------------------------------------------------------------------
gdt_flush:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    pop rcx                 ; endereço de retorno para quem chamou gdt_flush
    lea rax, [rel .flush]
    push qword 0x08         ; [RSP + 8] -> novo CS (Kernel Code 64-bit)
    push rax                ; [RSP + 0] -> novo RIP (.flush)
    retfq

.flush:
    push rcx                ; restaura endereço de retorno de gdt_flush
    ret

; ----------------------------------------------------------------------------
; Atualiza pilha de Ring 0 (transicoes Ring 3 -> Ring 0). RDI = novo RSP0
; ----------------------------------------------------------------------------
tss_set_rsp0:
    lea rax, [rel tss64]
    mov [rax + 4], rdi
    ret

; ============================================================================
; ESTRUTURAS DA GDT E TSS (CONTIGUAS — SEM PADDING ENTRE 0x20 E 0x28)
; ============================================================================
section .data
align 16
gdt:
    dq 0x0000000000000000                   ; 0x00 — Nulo
    dq 0x00AF9A000000FFFF                   ; 0x08 — Kernel Code 64-bit
    dq 0x00CF92000000FFFF                   ; 0x10 — Kernel Data
    dq 0x00CFF2000000FFFF                   ; 0x18 — User Data
    dq 0x00AFFA000000FFFF                   ; 0x20 — User Code 64-bit

gdt_tss:                                    ; 0x28 — Descritor TSS 64-bit (16 bytes)
    dw TSS_SIZE - 1
    dw 0
    db 0
    db 0x89
    db 0x00
    db 0
    dd 0
    dd 0
gdt_fim:

%if (gdt_tss - gdt) != 0x28
    %error "ERRO CRITICO: gdt_tss nao esta no offset 0x28!"
%endif

align 8
gdt_descriptor:
    dw gdt_fim - gdt - 1
    dq 0

section .bss
align 16
tss64:
    resb TSS_SIZE

align 16
rsp0_stack_bottom:
    resb RSP0_STACK_SIZE
rsp0_stack_top:
