; ==========================================================
;  FYDAI — Funções Matemáticas Aceleradas
;  Arquivo: fydai_math.asm
;  Alvo: x86-64 (System V ABI / elf64), NASM
;  Dependência: NENHUMA — freestanding, sem libc
; ==========================================================

[BITS 64]
DEFAULT REL

[GLOBAL fydai_produto_vetorial]
[GLOBAL fydai_matriz_vetor]

section .text

; ═══════════════════════════════════════════════════════════
;  fydai_produto_vetorial(const float *A, const float *B, size_t n)
;  Retorna os bits IEEE-754 float32 de (A · B) em EAX
;  rdi = A, rsi = B, rdx = n
; ═══════════════════════════════════════════════════════════
fydai_produto_vetorial:
    xorps   xmm0, xmm0                  ; soma = 0.0f
    test    rdi, rdi
    jz      .retorna_zero
    test    rsi, rsi
    jz      .retorna_zero
    test    rdx, rdx
    jz      .retorna_zero

    mov     rcx, rdx
.loop:
    movss   xmm1, [rdi + rcx*4 - 4]
    movss   xmm2, [rsi + rcx*4 - 4]
    mulss   xmm1, xmm2
    addss   xmm0, xmm1
    dec     rcx
    jnz     .loop

    movd    eax, xmm0
    ret

.retorna_zero:
    xor     eax, eax
    ret

; ═══════════════════════════════════════════════════════════
;  fydai_matriz_vetor(const float *W, const float *x, const float *b,
;                     float *y, size_t M, size_t N)
;  Calcula y = W * x + b (M linhas, N colunas)
;  rdi = W, rsi = x, rdx = b, rcx = y, r8 = M, r9 = N
; ═══════════════════════════════════════════════════════════
fydai_matriz_vetor:
    push    rbx
    push    rbp
    push    r12
    push    r13
    push    r14
    push    r15

    test    rdi, rdi
    jz      .fim
    test    rsi, rsi
    jz      .fim
    test    rcx, rcx
    jz      .fim
    test    r8, r8
    jz      .fim

    mov     r12, rdi                    ; r12 = W
    mov     r13, rsi                    ; r13 = x
    mov     r14, rdx                    ; r14 = b (pode ser NULL)
    mov     r15, rcx                    ; r15 = y
    xor     rbx, rbx                    ; rbx = i (linha atual, 0..M-1)

.linha_loop:
    cmp     rbx, r8
    jae     .fim

    ; y[i] = b ? b[i] : 0.0f
    xorps   xmm0, xmm0
    test    r14, r14
    jz      .acumula_init
    movss   xmm0, [r14 + rbx*4]

.acumula_init:
    xor     rbp, rbp                    ; rbp = j (coluna atual, 0..N-1)

    ; Calcula base da linha i em W: offset_linha = i * N * 4
    mov     rax, rbx
    imul    rax, r9
    shl     rax, 2
    lea     r10, [r12 + rax]            ; r10 = &W[i][0]

.coluna_loop:
    cmp     rbp, r9
    jae     .proxima_linha

    movss   xmm1, [r10 + rbp*4]         ; W[i][j]
    movss   xmm2, [r13 + rbp*4]         ; x[j]
    mulss   xmm1, xmm2
    addss   xmm0, xmm1

    inc     rbp
    jmp     .coluna_loop

.proxima_linha:
    movss   [r15 + rbx*4], xmm0         ; y[i] = resultado
    inc     rbx
    jmp     .linha_loop

.fim:
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rbp
    pop     rbx
    ret
