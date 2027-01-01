; ============================================================================
; FydelisTech OS - Conversao YCbCr (BT.601) para RGB32 (0x00RRGGBB) via SSE2
; Arquitetura : x86_64 (NASM, System V AMD64 ABI, freestanding / bare-metal)
; ============================================================================
; Entrada (System V AMD64 ABI):
;   rdi = const uint8_t  *y_ptr
;   rsi = const uint8_t  *cb_ptr
;   rdx = const uint8_t  *cr_ptr
;   rcx = uint32_t       *out_rgb32
;   r8  = size_t          pixel_count
; ============================================================================

section .text
global fyd_ycbcr_para_rgb32_sse2
global fyd_ycbcr_to_rgb32_sse2

fyd_ycbcr_para_rgb32_sse2:
fyd_ycbcr_to_rgb32_sse2:
    test r8, r8
    jz .fim

    ; Guarda registradores nao-volateis (3 * 8 + 8 de retorno = 32 bytes alinhados a 16)
    push rbx
    push r12
    push r13

    mov r10, rdx                        ; preserva cr_ptr (rdx fica livre)
    xor r12, r12                        ; indice de pixel atual

.laco4:
    mov rax, r8
    sub rax, r12
    cmp rax, 4
    jb .resto                           ; menos de 4 pixels -> fallback escalar

    ; Carrega 4 bytes Y, Cb, Cr nos 32 bits baixos de xmm0, xmm1, xmm2
    movd xmm0, dword [rdi + r12]        ; Y0 Y1 Y2 Y3
    movd xmm1, dword [rsi + r12]        ; Cb0 Cb1 Cb2 Cb3
    movd xmm2, dword [r10 + r12]        ; Cr0 Cr1 Cr2 Cr3

    pxor xmm7, xmm7                     ; zero constante para unpack/pack/alpha
    punpcklbw xmm0, xmm7                ; Y0..Y3 em int16 (0..255)
    punpcklbw xmm1, xmm7                ; Cb0..Cb3 em int16 (0..255)
    punpcklbw xmm2, xmm7                ; Cr0..Cr3 em int16 (0..255)

    ; Centraliza Cb e Cr em torno de 0: (c - 128)
    mov eax, 128
    movd xmm3, eax
    pshuflw xmm3, xmm3, 0               ; [128, 128, 128, 128, ...]
    psubw xmm1, xmm3                    ; cb' = Cb - 128
    psubw xmm2, xmm3                    ; cr' = Cr - 128

    ; R = clamp(Y + round(1.402 * cr'), 0, 255) -> 359 / 256 ~= 1.40234
    mov eax, 359
    movd xmm4, eax
    pshuflw xmm4, xmm4, 0
    pmullw xmm4, xmm2                   ; 359 * cr'
    psraw xmm4, 8                       ; / 256
    paddw xmm4, xmm0                    ; Y + 1.402*cr'
    packuswb xmm4, xmm7                 ; R0 R1 R2 R3 saturados em uint8

    ; B = clamp(Y + round(1.772 * cb'), 0, 255) -> 454 / 256 ~= 1.77344
    mov eax, 454
    movd xmm5, eax
    pshuflw xmm5, xmm5, 0
    pmullw xmm5, xmm1                   ; 454 * cb'
    psraw xmm5, 8                       ; / 256
    paddw xmm5, xmm0                    ; Y + 1.772*cb'
    packuswb xmm5, xmm7                 ; B0 B1 B2 B3 saturados em uint8

    ; G = clamp(Y - round(0.34414 * cb' + 0.71414 * cr'), 0, 255)
    ; 88 / 256 ~= 0.34375 ; 183 / 256 ~= 0.71484
    mov eax, 88
    movd xmm6, eax
    pshuflw xmm6, xmm6, 0
    pmullw xmm6, xmm1                   ; 88 * cb'

    mov eax, 183
    movd xmm3, eax
    pshuflw xmm3, xmm3, 0
    pmullw xmm3, xmm2                   ; 183 * cr'

    paddw xmm6, xmm3                    ; 88*cb' + 183*cr'
    psraw xmm6, 8                       ; / 256
    psubw xmm0, xmm6                    ; Y - (0.344*cb' + 0.714*cr')
    packuswb xmm0, xmm7                 ; G0 G1 G2 G3 saturados em uint8

    ; Em memoria little-endian, uint32_t 0x00RRGGBB tem bytes: [B, G, R, 0x00]
    punpcklbw xmm5, xmm0                ; [B0, G0, B1, G1, B2, G2, B3, G3, ...]
    punpcklbw xmm4, xmm7                ; [R0,  0, R1,  0, R2,  0, R3,  0, ...]
    punpcklwd xmm5, xmm4                ; [B0, G0, R0, 0, B1, G1, R1, 0, ...]

    ; Grava 4 pixels (16 bytes) no buffer de saida
    movdqu oword [rcx + r12*4], xmm5

    add r12, 4
    jmp .laco4

.resto:
    cmp r12, r8
    jae .limpar

    movzx eax, byte [rdi + r12]         ; Y
    movsx ebx, byte [rsi + r12]
    sub ebx, 128                        ; cb'
    movsx r13d, byte [r10 + r12]
    sub r13d, 128                       ; cr'

    ; R = clamp(Y + ((359 * cr') >> 8), 0, 255)
    imul edx, r13d, 359
    sar edx, 8
    add edx, eax
    cmp edx, 0
    cmovl edx, [rel fyd_zero_32]
    cmp edx, 255
    mov r11d, 255
    cmovg edx, r11d

    ; B = clamp(Y + ((454 * cb') >> 8), 0, 255)
    imul r9d, ebx, 454
    sar r9d, 8
    add r9d, eax
    cmp r9d, 0
    cmovl r9d, [rel fyd_zero_32]
    cmp r9d, 255
    cmovg r9d, r11d

    ; G = clamp(Y - (((88 * cb') + (183 * cr')) >> 8), 0, 255)
    imul ebx, 88
    imul r13d, 183
    add ebx, r13d
    sar ebx, 8
    sub eax, ebx
    cmp eax, 0
    cmovl eax, [rel fyd_zero_32]
    cmp eax, 255
    cmovg eax, r11d

    ; Monta 0x00RRGGBB: (R << 16) | (G << 8) | B
    shl edx, 16
    shl eax, 8
    or edx, eax
    or edx, r9d

    mov dword [rcx + r12*4], edx
    inc r12
    jmp .resto

.limpar:
    pop r13
    pop r12
    pop rbx
.fim:
    ret

section .rodata
align 4
fyd_zero_32: dd 0