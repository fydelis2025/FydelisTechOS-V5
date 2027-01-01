; ============================================================================
; IDT.ASM — Tabela Completa de 256 Entradas
;   32 Excecoes da CPU + IRQ0 (Timer) + IRQ1 (Teclado) + IRQ12 (Mouse)
; FydelisTech OS v5.0 — Conectado ao APIC, Kernel Panic & FydLog
; ============================================================================
bits 64
default rel

IDT_ENTRIES equ 256
CODE_SEG_64 equ 0x08            ; Seletor Kernel Code 64-bit (GDT indice 1)
COM1        equ 0x3F8

section .data
align 16
idt_ptr:
    dw (IDT_ENTRIES * 16 - 1) & 0xFFFF
    dq 0

section .bss
align 16
idt_table:
    resb IDT_ENTRIES * 16

section .text
global idt_init
extern kernel_panic_handler
extern apic_eoi, timer_tick_incrementar

; ============================================================================
; STUBS DE IRQ DO APIC — preservam todos os registradores volateis (SysV)
; ============================================================================
%macro IRQ_APIC_STUB 1
%1:
    cld
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11

    call apic_eoi

    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
    iretq
%endmacro

irq0_timer_stub:
    cld
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    call timer_tick_incrementar
    call apic_eoi
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
    iretq
IRQ_APIC_STUB keyboard_stub
IRQ_APIC_STUB irq12_mouse_stub

irq_espuria_stub:
irq_ignorado_stub:
    iretq

; ============================================================================
; MACROS — Stubs de Excecao (layout de pilha UNIFORME para todos)
; ============================================================================
%macro ISR_SEM_ERRO 1
global isr%1
isr%1:
    push qword 0                ; dummy error code
    push qword %1               ; numero do vetor
    jmp isr_comum
%endmacro

%macro ISR_COM_ERRO 1
global isr%1
isr%1:
    push qword %1               ; error code real da CPU fica logo abaixo
    jmp isr_comum
%endmacro

; ============================================================================
; 32 EXCECOES DA CPU
; ============================================================================
ISR_SEM_ERRO 0
ISR_SEM_ERRO 1
ISR_SEM_ERRO 2
ISR_SEM_ERRO 3
ISR_SEM_ERRO 4
ISR_SEM_ERRO 5
ISR_SEM_ERRO 6
ISR_SEM_ERRO 7
ISR_COM_ERRO 8
ISR_SEM_ERRO 9
ISR_COM_ERRO 10
ISR_COM_ERRO 11
ISR_COM_ERRO 12
ISR_COM_ERRO 13
ISR_COM_ERRO 14
ISR_SEM_ERRO 15
ISR_SEM_ERRO 16
ISR_COM_ERRO 17
ISR_SEM_ERRO 18
ISR_SEM_ERRO 19
ISR_SEM_ERRO 20
ISR_COM_ERRO 21
ISR_SEM_ERRO 22
ISR_SEM_ERRO 23
ISR_SEM_ERRO 24
ISR_SEM_ERRO 25
ISR_SEM_ERRO 26
ISR_SEM_ERRO 27
ISR_SEM_ERRO 28
ISR_COM_ERRO 29
ISR_COM_ERRO 30
ISR_SEM_ERRO 31

; ============================================================================
; TRATADOR COMUM — captura contexto completo e chama kernel_panic_handler
; ============================================================================
isr_comum:
    cld

    mov dx, COM1
    mov al, 'P'
    out dx, al
    mov rax, [rsp]
    add al, '0'
    cmp al, '9'
    jbe .vetor_digit
    add al, 7
.vetor_digit:
    out dx, al

    push r15
    push r14
    push r13
    push r12
    push r11
    push r10
    push r9
    push r8
    push rbp
    push rdi
    push rsi
    push rdx
    push rcx
    push rbx
    push rax                    ; 15 pushes = 120 bytes (rax em [rsp+0], r15 em [rsp+112])

    mov r12, rsp                ; Base fixa dos registradores salvos
    and rsp, -16                ; Garante alinhamento de 16 bytes para ABI SysV

    mov rdi, [r12 + 120]        ; numero do vetor
    mov rsi, [r12 + 128]        ; error code (0 quando a CPU nao fornece)
    mov rdx, [r12 + 136]        ; RIP real da falha
    mov rcx, cr2                ; CR2 para #PF
    mov r8,  [r12 + 160]        ; RSP interrompido
    mov r9,  r12                ; ponteiro para registradores salvos

    call kernel_panic_handler

.halt_eterno:
    cli
    hlt
    jmp .halt_eterno

; ============================================================================
; INICIALIZACAO DA IDT — 256 entradas
; ============================================================================
idt_init:
    push rbx
    push r12
    cld

    xor rcx, rcx
.loop:
    cmp rcx, 32
    jl  .excecao

    cmp rcx, 32
    je  .timer

    cmp rcx, 33
    je  .teclado

    cmp rcx, 44
    je  .mouse

    cmp rcx, 255
    je  .espuria

    lea rdx, [rel irq_ignorado_stub]
    jmp .escreve

.excecao:
    lea rax, [rel isr_vetor]
    mov rdx, [rax + rcx * 8]
    jmp .escreve

.timer:   lea rdx, [rel irq0_timer_stub]
          jmp .escreve
.teclado: lea rdx, [rel keyboard_stub]
          jmp .escreve
.mouse:   lea rdx, [rel irq12_mouse_stub]
          jmp .escreve
.espuria: lea rdx, [rel irq_espuria_stub]

.escreve:
    lea rax, [rel idt_table]
    mov rbx, rcx
    shl rbx, 4
    add rax, rbx

    test rdx, rdx
    jz .nula

    mov [rax],      dx
    mov word [rax+2], CODE_SEG_64
    mov byte [rax+4], 0
    mov byte [rax+5], 0x8E
    shr rdx, 16
    mov [rax+6],    dx
    shr rdx, 16
    mov [rax+8],    edx
    mov dword [rax+12], 0
    jmp .proximo

.nula:
    mov qword [rax],   0
    mov qword [rax+8], 0

.proximo:
    inc rcx
    cmp rcx, IDT_ENTRIES
    jl .loop

    lea rax, [rel idt_table]
    mov word [rel idt_ptr], (IDT_ENTRIES * 16 - 1)
    mov qword [rel idt_ptr + 2], rax
    lidt [rel idt_ptr]

    pop r12
    pop rbx
    ret

; ============================================================================
; TABELA DE HANDLERS DE EXCECAO
; ============================================================================
section .rodata
align 8
isr_vetor:
    dq isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7
    dq isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15
    dq isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23
    dq isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
