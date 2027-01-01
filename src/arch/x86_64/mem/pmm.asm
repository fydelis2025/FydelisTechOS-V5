; ==========================================
; PMM — Gerenciador de Memoria Fisica
; Bitmap de paginas · 4 KiB por pagina
; FydelisTech OS v5.0 (x86_64)
; ==========================================
BITS 64
DEFAULT REL

; Configuracao
PAGE_SIZE           equ 4096                            ; 4 KiB
ENTRADAS_POR_BYTE   equ 8                               ; bits por byte do bitmap
MAX_PAGINAS         equ 262144                          ; 1 GiB = 262.144 paginas de 4K
BITMAP_SIZE         equ MAX_PAGINAS / ENTRADAS_POR_BYTE ; 32 KB
PAGINAS_RESERVADAS  equ 512                             ; Primeiros 2 MiB (0x000000..0x1FFFFF) reservados

section .bss
align 4096
bitmap_base:        resb BITMAP_SIZE                    ; Bitmap principal (0 = livre, 1 = ocupada)
paginas_livres:     resd 1                              ; Contador de paginas livres

section .data
align 8
global mem_total
global mem_livre
mem_total:          dq 0
mem_livre:          dq 0

section .text
global pmm_inicializar
global pmm_alocar
global pmm_liberar
global pmm_contar_livres
global pmm_marcar_ocupada

; ==========================================
; INICIALIZAR — Zera bitmap e reserva area baixa
; ==========================================
pmm_inicializar:
    push    rbx
    push    rcx
    push    rdi

    ; Zera o bitmap -> todas as paginas LIVRES inicialmente
    lea     rdi, [rel bitmap_base]
    mov     rcx, BITMAP_SIZE
    xor     eax, eax
    rep     stosb

    mov     dword [rel paginas_livres], MAX_PAGINAS

    ; Reserva os primeiros 2 MiB (0x000000..0x1FFFFF)
    xor     rbx, rbx
.reservar_loop:
    cmp     rbx, PAGINAS_RESERVADAS
    jae     .atualiza_stats
    mov     rdi, rbx
    shl     rdi, 12
    call    pmm_marcar_ocupada
    inc     rbx
    jmp     .reservar_loop

.atualiza_stats:
    mov     rax, MAX_PAGINAS
    shl     rax, 12
    mov     [rel mem_total], rax

    mov     eax, [rel paginas_livres]
    shl     rax, 12
    mov     [rel mem_livre], rax

    pop     rdi
    pop     rcx
    pop     rbx
    ret

; ==========================================
; AUXILIAR — Marca pagina fisica em RDI como OCUPADA
; ==========================================
pmm_marcar_ocupada:
    push    rax
    push    rcx
    push    rdx

    mov     rax, rdi
    shr     rax, 12                     ; indice da pagina
    cmp     rax, MAX_PAGINAS
    jae     .fim_ocupada

    mov     rdx, rax
    and     rdx, 7                      ; bit dentro do byte
    shr     rax, 3                      ; indice do byte

    lea     rcx, [rel bitmap_base]
    add     rax, rcx

    bt      [rax], rdx
    jc      .fim_ocupada                ; ja estava ocupada

    bts     [rax], rdx
    dec     dword [rel paginas_livres]

    mov     eax, [rel paginas_livres]
    shl     rax, 12
    mov     [rel mem_livre], rax

.fim_ocupada:
    pop     rdx
    pop     rcx
    pop     rax
    ret

; ==========================================
; ALOCAR PAGINA FISICA
; Saida: rax = endereco fisico (alinhado a 4K) ou 0 = sem memoria
; ==========================================
pmm_alocar:
    push    rcx
    push    rdx
    push    rdi
    push    r8

    mov     rcx, BITMAP_SIZE
    lea     rdi, [rel bitmap_base]
    mov     r8, rdi

.procurar_byte:
    test    rcx, rcx
    jz      .sem_memoria

    cmp     byte [rdi], 0xFF
    jne     .encontrado

    inc     rdi
    dec     rcx
    jmp     .procurar_byte

.encontrado:
    movzx   eax, byte [rdi]
    xor     al, 0xFF                    ; inverte apenas o byte: 1 = bit livre
    bsf     rdx, rax                    ; rdx = primeiro bit livre (0..7)
    jz      .proximo_byte               ; seguranca caso nenhum bit esteja setado

    bts     [rdi], rdx                  ; marca como ocupado

    ; indice da pagina = ((rdi - bitmap_base) * 8) + rdx
    mov     rax, rdi
    sub     rax, r8
    shl     rax, 3
    add     rax, rdx

    ; endereco fisico = indice * 4096
    shl     rax, 12

    dec     dword [rel paginas_livres]
    push    rax
    mov     eax, [rel paginas_livres]
    shl     rax, 12
    mov     [rel mem_livre], rax
    pop     rax

    pop     r8
    pop     rdi
    pop     rdx
    pop     rcx
    ret

.proximo_byte:
    inc     rdi
    dec     rcx
    jmp     .procurar_byte

.sem_memoria:
    pop     r8
    pop     rdi
    pop     rdx
    pop     rcx
    xor     rax, rax
    ret

; ==========================================
; LIBERAR PAGINA
; Entrada: rdi = endereco fisico da pagina
; ==========================================
pmm_liberar:
    push    rax
    push    rcx
    push    rdx

    test    rdi, rdi
    jz      .fim_invalido

    mov     rax, rdi
    test    rax, PAGE_SIZE - 1
    jnz     .fim_invalido

    shr     rax, 12                     ; indice da pagina
    cmp     rax, PAGINAS_RESERVADAS
    jb      .fim_invalido               ; protege area reservada inicial

    cmp     rax, MAX_PAGINAS
    jae     .fim_invalido

    mov     rdx, rax
    and     rdx, 7
    shr     rax, 3

    lea     rcx, [rel bitmap_base]
    add     rax, rcx

    btr     [rax], rdx
    jnc     .fim_invalido               ; ja estava livre

    inc     dword [rel paginas_livres]
    mov     eax, [rel paginas_livres]
    shl     rax, 12
    mov     [rel mem_livre], rax

.fim_invalido:
    pop     rdx
    pop     rcx
    pop     rax
    ret

; ==========================================
; RETORNAR QUANTIDADE DE PAGINAS LIVRES
; Saida: eax = numero de paginas livres
; ==========================================
pmm_contar_livres:
    mov     eax, [rel paginas_livres]
    ret
