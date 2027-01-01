; ==========================================
; FYDELIS TECH OS — memmap.asm
; Deteccao e Consulta de Mapa de Memoria
; ==========================================
bits 64
default rel

extern mem_total            ; Definido em pmm.asm
extern mem_livre            ; Definido em pmm.asm

section .bss
align 8
mem_e820_total  resq 1
mem_e820_livre  resq 1
mem_e820_usado  resq 1
mem_usado       resq 1

E820_TIPO_LIVRE      equ 1
E820_TIPO_RESERVADO  equ 2
E820_TIPO_ACPI_RECL  equ 3
E820_TIPO_NVS        equ 4
E820_TIPO_NAO_USAVEL equ 5

E820_ENTRY_SIZE      equ 24        ; Ajuste para 20 ou 24 conforme seu bootloader

section .text
global mem_detect_e820
global mem_get_total
global mem_get_free
global mem_get_used
global mem_inicializar

; ==========================================
; LER MAPA DE MEMORIA (E820)
; Entrada: RDI = ponteiro para tabela E820 (ou RSI se chamado direto)
; ==========================================
mem_detect_e820:
    push    rbx
    push    rcx
    push    rdx
    push    rsi
    push    rax

    test    rsi, rsi
    jnz     .rsi_pronto
    mov     rsi, rdi
.rsi_pronto:
    test    rsi, rsi
    jz      .sem_tabela

    xor     rcx, rcx            ; Contador de entradas
    xor     rdx, rdx            ; Soma total livre (tipo 1)
    xor     rbx, rbx            ; Soma total de memoria valida

.mem_loop:
    cmp     rcx, 256
    jae     .mem_done

    ; Fim da tabela: base == 0 e tamanho == 0
    mov     rax, [rsi]
    or      rax, [rsi + 8]
    jz      .mem_done

    ; Ignora entradas marcadas explicitamente como nao usaveis
    cmp     dword [rsi + 16], E820_TIPO_NAO_USAVEL
    je      .mem_next

    mov     rax, [rsi + 8]      ; Tamanho da regiao (64-bit)
    add     rbx, rax

    cmp     dword [rsi + 16], E820_TIPO_LIVRE
    jne     .mem_next

    add     rdx, rax

.mem_next:
    add     rsi, E820_ENTRY_SIZE
    inc     rcx
    jmp     .mem_loop

.mem_done:
    test    rbx, rbx
    jz      .sem_tabela

    mov     [rel mem_e820_livre], rdx
    mov     [rel mem_e820_total], rbx

    mov     rax, rbx
    sub     rax, rdx
    mov     [rel mem_e820_usado], rax
    mov     [rel mem_usado], rax
    jmp     .fim_detect

.sem_tabela:
    mov     qword [rel mem_e820_total], 0
    mov     qword [rel mem_e820_livre], 0
    mov     qword [rel mem_e820_usado], 0
    mov     qword [rel mem_usado], 0

.fim_detect:
    pop     rax
    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    ret

; ==========================================
; INICIALIZACAO DO MAPA E820
; Entrada: RDI = ponteiro para tabela E820
; ==========================================
mem_inicializar:
    push    rsi
    mov     rsi, rdi
    call    mem_detect_e820

    cmp     qword [rel mem_e820_total], 0
    jne     .sincroniza_pmm

    ; Fallback seguro de 512 MiB (alinhado ao -m 512M do QEMU)
    mov     qword [rel mem_e820_total], 512 * 1024 * 1024
    mov     qword [rel mem_e820_livre], 510 * 1024 * 1024
    mov     qword [rel mem_e820_usado],   2 * 1024 * 1024
    mov     qword [rel mem_usado],        2 * 1024 * 1024

.sincroniza_pmm:
    cmp     qword [rel mem_total], 0
    jne     .fim_init
    mov     rax, [rel mem_e820_total]
    mov     [rel mem_total], rax

.fim_init:
    pop     rsi
    ret

; ==========================================
; FUNCOES DE CONSULTA
; ==========================================
mem_get_total:
    mov     rax, [rel mem_total]
    test    rax, rax
    jnz     .ret_total
    mov     rax, [rel mem_e820_total]
.ret_total:
    ret

mem_get_free:
    mov     rax, [rel mem_livre]
    test    rax, rax
    jnz     .ret_free
    mov     rax, [rel mem_e820_livre]
.ret_free:
    ret

mem_get_used:
    mov     rax, [rel mem_usado]
    test    rax, rax
    jnz     .ret_used
    mov     rax, [rel mem_e820_usado]
.ret_used:
    ret
