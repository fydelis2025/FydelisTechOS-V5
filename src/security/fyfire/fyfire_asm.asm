; ============================================================================
; FYFIRE — Funcoes Aceleradas em Assembly
; Arquivo: fyfire_asm.asm
; Arquitetura: x86-64 / NASM (System V AMD64 ABI, freestanding)
; ============================================================================
[BITS 64]
DEFAULT REL

global fyfire_comparar_porta

section .text

; int fyfire_comparar_porta(uint16_t porta, uint16_t min, uint16_t max)
;   rdi (di) = porta
;   rsi (si) = min
;   rdx (dx) = max (0 = usa min como porta exata)
; Retorno (eax):
;   1 se dentro do intervalo/porta; 0 caso contrario
fyfire_comparar_porta:
    cmp     di, si
    jb      .fora               ; porta < min

    test    dx, dx
    jnz     .faixa

    cmp     di, si
    je      .dentro
    jmp     .fora

.faixa:
    cmp     di, dx
    ja      .fora               ; porta > max

.dentro:
    mov     eax, 1
    ret

.fora:
    xor     eax, eax
    ret
