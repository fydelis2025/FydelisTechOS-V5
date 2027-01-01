; ======================================
; Video Driver FydelTerm — Modo Gráfico VESA 32-bit
; v2.4 | Proporção 1x1 + Tabela ASCII Completa + Cursor Ciano
; ======================================
BITS 64
DEFAULT REL
%define BUILDING_VIDEO_DRIVER
%include "fydelterm.inc"

extern fb_base
extern fb_largura
extern fb_altura
extern fb_pitch
extern texto_centralizado

%define MARGIN_X          20
%define MARGIN_Y          48
%define FOOTER_H          26
%define CHAR_W            8
%define CHAR_H            12

%define BG_COLOR          0xFF0D081C   ; Fundo roxo-obsidiana profundo
%define HEADER_BG_COLOR   0xFF1B0F38   ; Barra superior e rodapé
%define ACCENT_CIANO      0xFF00F5D4   ; Ciano neon
%define ACCENT_ROXO       0xFF9D4EDD   ; Roxo neon
%define TEXTO_PADRAO      0xFFF1F5F9   ; Branco gelo de alto contraste
%define TEXTO_SUAVE       0xFF94A3B8   ; Cinza azulado para rodapé

section .rodata
titulo_terminal: db "FYDELTERM v5.0  |  KERNEL SHELL x86_64  |  SALVADOR - BAHIA", 0
rodape_terminal: db "[1] Terminal   |   [2] Desktop Grafico   |   Digite 'help' para comandos", 0

align 8
fonte_5x7:
    ; ' ' (32)
    db 0x00,0x00,0x00,0x00,0x00,0x00,0x00
    ; '!' (33)
    db 0x04,0x04,0x04,0x04,0x00,0x04,0x00
    ; '"' (34)
    db 0x0A,0x0A,0x00,0x00,0x00,0x00,0x00
    ; '#' (35)
    db 0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00
    ; '$' (36)
    db 0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04
    ; '%' (37)
    db 0x18,0x19,0x02,0x04,0x08,0x13,0x03
    ; '&' (38)
    db 0x0C,0x12,0x14,0x08,0x15,0x12,0x0D
    ; ''' (39)
    db 0x04,0x04,0x08,0x00,0x00,0x00,0x00
    ; '(' (40)
    db 0x02,0x04,0x08,0x08,0x08,0x04,0x02
    ; ')' (41)
    db 0x08,0x04,0x02,0x02,0x02,0x04,0x08
    ; '*' (42)
    db 0x00,0x0A,0x04,0x1F,0x04,0x0A,0x00
    ; '+' (43)
    db 0x00,0x04,0x04,0x1F,0x04,0x04,0x00
    ; ',' (44)
    db 0x00,0x00,0x00,0x00,0x00,0x04,0x08
    ; '-' (45)
    db 0x00,0x00,0x00,0x1F,0x00,0x00,0x00
    ; '.' (46)
    db 0x00,0x00,0x00,0x00,0x00,0x0C,0x0C
    ; '/' (47)
    db 0x01,0x02,0x04,0x08,0x10,0x00,0x00

    ; '0'..'9' (48..57)
    db 0x0E,0x11,0x13,0x15,0x19,0x11,0x0E ; 0
    db 0x04,0x0C,0x04,0x04,0x04,0x04,0x0E ; 1
    db 0x0E,0x11,0x01,0x06,0x08,0x10,0x1F ; 2
    db 0x1F,0x02,0x04,0x06,0x01,0x11,0x0E ; 3
    db 0x02,0x06,0x0A,0x12,0x1F,0x02,0x02 ; 4
    db 0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E ; 5
    db 0x06,0x08,0x10,0x1E,0x11,0x11,0x0E ; 6
    db 0x1F,0x01,0x02,0x04,0x08,0x08,0x08 ; 7
    db 0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E ; 8
    db 0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C ; 9

    ; ':'..'@' (58..64)
    db 0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00 ; :
    db 0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08 ; ;
    db 0x02,0x04,0x08,0x10,0x08,0x04,0x02 ; <
    db 0x00,0x00,0x1F,0x00,0x1F,0x00,0x00 ; =
    db 0x08,0x04,0x02,0x01,0x02,0x04,0x08 ; >
    db 0x0E,0x11,0x02,0x04,0x04,0x00,0x04 ; ?
    db 0x0E,0x11,0x17,0x15,0x17,0x10,0x0E ; @

    ; 'A'..'Z' (65..90)
    db 0x0E,0x11,0x11,0x1F,0x11,0x11,0x11 ; A
    db 0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E ; B
    db 0x0E,0x11,0x10,0x10,0x10,0x11,0x0E ; C
    db 0x1C,0x12,0x11,0x11,0x11,0x12,0x1C ; D
    db 0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F ; E
    db 0x1F,0x10,0x10,0x1E,0x10,0x10,0x10 ; F
    db 0x0E,0x11,0x10,0x17,0x11,0x11,0x0F ; G
    db 0x11,0x11,0x11,0x1F,0x11,0x11,0x11 ; H
    db 0x0E,0x04,0x04,0x04,0x04,0x04,0x0E ; I
    db 0x07,0x02,0x02,0x02,0x02,0x12,0x0C ; J
    db 0x11,0x12,0x14,0x18,0x14,0x12,0x11 ; K
    db 0x10,0x10,0x10,0x10,0x10,0x10,0x1F ; L
    db 0x11,0x1B,0x15,0x15,0x11,0x11,0x11 ; M
    db 0x11,0x19,0x15,0x13,0x11,0x11,0x11 ; N
    db 0x0E,0x11,0x11,0x11,0x11,0x11,0x0E ; O
    db 0x1E,0x11,0x11,0x1E,0x10,0x10,0x10 ; P
    db 0x0E,0x11,0x11,0x11,0x15,0x12,0x0D ; Q
    db 0x1E,0x11,0x11,0x1E,0x14,0x12,0x11 ; R
    db 0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E ; S
    db 0x1F,0x04,0x04,0x04,0x04,0x04,0x04 ; T
    db 0x11,0x11,0x11,0x11,0x11,0x11,0x0E ; U
    db 0x11,0x11,0x11,0x11,0x11,0x0A,0x04 ; V
    db 0x11,0x11,0x11,0x15,0x15,0x1B,0x11 ; W
    db 0x11,0x11,0x0A,0x04,0x0A,0x11,0x11 ; X
    db 0x11,0x11,0x0A,0x04,0x04,0x04,0x04 ; Y
    db 0x1F,0x01,0x02,0x04,0x08,0x10,0x1F ; Z

    ; caracteres 91..96
    db 0x0E,0x08,0x08,0x08,0x08,0x08,0x0E ; 91 abre colchete
    db 0x10,0x08,0x04,0x02,0x01,0x00,0x00 ; 92 barra invertida
    db 0x0E,0x02,0x02,0x02,0x02,0x02,0x0E ; 93 fecha colchete
    db 0x04,0x0A,0x11,0x00,0x00,0x00,0x00 ; 94 circunflexo
    db 0x00,0x00,0x00,0x00,0x00,0x00,0x1F ; 95 sublinhado
    db 0x08,0x04,0x02,0x00,0x00,0x00,0x00 ; 96 acento grave

    ; 'a'..'z' (97..122)
    db 0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F ; a
    db 0x10,0x10,0x1E,0x11,0x11,0x11,0x1E ; b
    db 0x00,0x00,0x0E,0x11,0x10,0x11,0x0E ; c
    db 0x01,0x01,0x0F,0x11,0x11,0x11,0x0F ; d
    db 0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E ; e
    db 0x06,0x08,0x1E,0x08,0x08,0x08,0x08 ; f
    db 0x00,0x00,0x0F,0x11,0x11,0x0F,0x01 ; g
    db 0x10,0x10,0x1E,0x11,0x11,0x11,0x11 ; h
    db 0x04,0x00,0x0C,0x04,0x04,0x04,0x0E ; i
    db 0x02,0x00,0x06,0x02,0x02,0x12,0x0C ; j
    db 0x10,0x10,0x12,0x14,0x18,0x14,0x12 ; k
    db 0x0C,0x04,0x04,0x04,0x04,0x04,0x0E ; l
    db 0x00,0x00,0x1A,0x15,0x15,0x15,0x15 ; m
    db 0x00,0x00,0x1E,0x11,0x11,0x11,0x11 ; n
    db 0x00,0x00,0x0E,0x11,0x11,0x11,0x0E ; o
    db 0x00,0x00,0x1E,0x11,0x11,0x1E,0x10 ; p
    db 0x00,0x00,0x0F,0x11,0x11,0x0F,0x01 ; q
    db 0x00,0x00,0x16,0x19,0x10,0x10,0x10 ; r
    db 0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E ; s
    db 0x08,0x08,0x1E,0x08,0x08,0x09,0x06 ; t
    db 0x00,0x00,0x11,0x11,0x11,0x11,0x0F ; u
    db 0x00,0x00,0x11,0x11,0x11,0x0A,0x04 ; v
    db 0x00,0x00,0x11,0x11,0x15,0x15,0x0A ; w
    db 0x00,0x00,0x11,0x0A,0x04,0x0A,0x11 ; x
    db 0x00,0x00,0x11,0x11,0x0F,0x01,0x0E ; y
    db 0x00,0x00,0x1F,0x02,0x04,0x08,0x1F ; z

    ; caracteres 123..126
    db 0x06,0x08,0x08,0x10,0x08,0x08,0x06 ; 123 abre chave
    db 0x04,0x04,0x04,0x04,0x04,0x04,0x04 ; 124 barra vertical
    db 0x0C,0x02,0x02,0x01,0x02,0x02,0x0C ; 125 fecha chave
    db 0x00,0x00,0x08,0x15,0x02,0x00,0x00 ; 126 til
fonte_5x7_end:

align 4
paleta_vga_rgb:
    dd 0xFFF1F5F9 ; 0: Branco Gelo
    dd 0xFF3B82F6 ; 1: Azul
    dd 0xFF10B981 ; 2: Verde
    dd 0xFF00F5D4 ; 3: Ciano neon
    dd 0xFFFF4D6D ; 4: Vermelho coral
    dd 0xFFC77DFF ; 5: Lilás
    dd 0xFFF59E0B ; 6: Âmbar
    dd 0xFFE2E8F0 ; 7: Cinza claro
    dd 0xFF94A3B8 ; 8: Cinza suave
    dd 0xFF60A5FA ; 9: Azul claro
    dd 0xFF00FF9C ; A: Verde menta neon
    dd 0xFF22D3EE ; B: Ciano claro
    dd 0xFFF87171 ; C: Vermelho claro
    dd 0xFFE879F9 ; D: Magenta neon
    dd 0xFFFACC15 ; E: Amarelo
    dd 0xFFF8FAFC ; F: Branco puro

section .bss
align 8
cursor_pos      resq 1
input_base_pos  resq 1
max_cols        resq 1
max_rows        resq 1

section .data
align 4
current_attr    db DEF_ATTR
utf8_skip       db 0
utf8_lead       db 0
utf8_b2         db 0
current_rgb     dd TEXTO_PADRAO

section .text
global clear_screen, print_string, print_char, print_newline, print_num
global set_input_base, move_cursor, update_cursor, set_color

get_pitch_bytes:
    mov     r8d, [rel fb_pitch]
    test    r8d, r8d
    jnz     .ok
    mov     r8d, [rel fb_largura]
    shl     r8d, 2
.ok:
    ret

calc_grid:
    push    rax
    push    rcx
    push    rdx

    mov     eax, [rel fb_largura]
    sub     eax, (MARGIN_X * 2)
    cmp     eax, CHAR_W
    jge     .w_ok
    mov     eax, 80 * CHAR_W
.w_ok:
    xor     edx, edx
    mov     ecx, CHAR_W
    div     ecx
    mov     [rel max_cols], rax

    mov     eax, [rel fb_altura]
    sub     eax, (MARGIN_Y + FOOTER_H + 10)
    cmp     eax, CHAR_H
    jge     .h_ok
    mov     eax, 25 * CHAR_H
.h_ok:
    xor     edx, edx
    mov     ecx, CHAR_H
    div     ecx
    mov     [rel max_rows], rax

    pop     rdx
    pop     rcx
    pop     rax
    ret

draw_cell_color:
    push    rax
    push    rbx
    push    rcx
    push    rdx
    push    rsi
    push    rdi
    push    r8
    push    r9

    cmp     qword [rel fb_base], 0
    je      .fim

    mov     r9d, eax
    call    calc_grid
    mov     rax, [rel cursor_pos]
    xor     rdx, rdx
    mov     rcx, [rel max_cols]
    div     rcx

    imul    rax, CHAR_H
    add     rax, MARGIN_Y
    mov     edi, eax

    imul    rdx, CHAR_W
    add     rdx, MARGIN_X
    mov     esi, edx

    call    get_pitch_bytes
    mov     eax, edi
    imul    rax, r8
    mov     rbx, [rel fb_base]
    add     rbx, rax
    mov     eax, esi
    shl     rax, 2
    add     rbx, rax

    mov     ecx, CHAR_H
.lin:
    mov     [rbx], r9d
    mov     [rbx+4], r9d
    mov     [rbx+8], r9d
    mov     [rbx+12], r9d
    mov     [rbx+16], r9d
    mov     [rbx+20], r9d
    mov     [rbx+24], r9d
    mov     [rbx+28], r9d
    add     rbx, r8
    dec     ecx
    jnz     .lin

.fim:
    pop     r9
    pop     r8
    pop     rdi
    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    pop     rax
    ret

draw_cell_bg:
    mov     eax, BG_COLOR
    call    draw_cell_color
    ret

draw_cursor_block:
    mov     eax, ACCENT_CIANO
    call    draw_cell_color
    ret

; --- Desenha glifo 5x7 em proporção normal 1x1 (ESI=X, EDI=Y, AL=char, ECX=cor) ---
draw_glyph_direct:
    push    rax
    push    rbx
    push    rcx
    push    rdx
    push    rsi
    push    rdi
    push    r8
    push    r9
    push    r10
    push    r11

    cmp     qword [rel fb_base], 0
    je      .fim

    mov     r11d, ecx              ; cor ARGB

    movzx   eax, al
    cmp     eax, 32
    jb      .fim
    cmp     eax, 126
    ja      .fim
    sub     eax, 32
    imul    rax, 7
    lea     rbx, [rel fonte_5x7]
    add     rbx, rax               ; RBX = ponteiro para os 7 bytes do glifo

    call    get_pitch_bytes          ; R8 = pitch em bytes

    mov     eax, edi
    imul    rax, r8
    mov     r9, [rel fb_base]
    add     r9, rax
    mov     eax, esi
    shl     rax, 2
    add     r9, rax                ; R9 = endereço inicial (X, Y) no framebuffer

    mov     ecx, 7
.row_loop:
    movzx   edx, byte [rbx]
    mov     r10, r9
    push    rcx
    mov     ecx, 5
.col_loop:
    test    dl, 0x10
    jz      .skip_px
    mov     [r10], r11d            ; 1 pixel (proporção normal 1x1)
.skip_px:
    shl     dl, 1
    add     r10, 4                 ; próximo pixel horizontal (32-bit = 4 bytes)
    dec     ecx
    jnz     .col_loop
    pop     rcx

    add     r9, r8                 ; próxima linha vertical no framebuffer
    inc     rbx
    dec     ecx
    jnz     .row_loop

.fim:
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdi
    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    pop     rax
    ret

print_char:
    push    rax
    push    rbx
    push    rcx
    push    rdx
    push    rsi
    push    rdi
    push    r8
    push    r9
    push    r10
    push    r11

    cmp     qword [rel fb_base], 0
    je      .fim

    ; Se AL não for caractere válido e DIL trouxer um byte válido (ex.: chamada via SysV/EDI), usa DIL
    cmp     al, 8
    je      .char_ok
    cmp     al, 10
    je      .char_ok
    cmp     al, 13
    je      .char_ok
    cmp     al, 32
    jb      .usa_dil
    cmp     al, 126
    jbe     .char_ok

.usa_dil:
    mov     al, dil

.char_ok:
    cmp     al, 10
    je      .nova_linha
    cmp     al, 13
    je      .fim
    cmp     al, 8
    je      .apaga

    cmp     al, 32
    jb      .fim
    cmp     al, 126
    ja      .fim

    movzx   ebx, al                ; salva o byte ASCII exato em EBX

    call    draw_cell_bg
    call    calc_grid

    mov     rax, [rel cursor_pos]
    xor     rdx, rdx
    mov     rcx, [rel max_cols]
    div     rcx                    ; RAX = linha, RDX = coluna

    imul    rax, CHAR_H
    add     rax, MARGIN_Y
    mov     edi, eax               ; EDI = Y

    imul    rdx, CHAR_W
    add     rdx, MARGIN_X
    mov     esi, edx               ; ESI = X

    mov     eax, ebx               ; AL = caractere ASCII exato
    mov     ecx, [rel current_rgb]
    call    draw_glyph_direct

    inc     qword [rel cursor_pos]
    jmp     .verifica_rolagem

.apaga:
    mov     rax, [rel input_base_pos]
    cmp     qword [rel cursor_pos], rax
    jle     .fim

    call    draw_cell_bg
    dec     qword [rel cursor_pos]
    jmp     .fim

.nova_linha:
    call    draw_cell_bg
    call    calc_grid
    mov     rax, [rel cursor_pos]
    xor     rdx, rdx
    mov     rcx, [rel max_cols]
    div     rcx
    inc     rax
    mul     rcx
    mov     [rel cursor_pos], rax

.verifica_rolagem:
    call    calc_grid
    mov     rax, [rel max_cols]
    imul    rax, [rel max_rows]
    cmp     qword [rel cursor_pos], rax
    jl      .fim
    call    clear_screen

.fim:
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdi
    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    pop     rax
    ret

set_color:
    mov     [rel current_attr], dil
    cmp     rdi, 0xFF
    ja      .rgb_direto
    and     edi, 0x0F
    lea     rax, [rel paleta_vga_rgb]
    mov     eax, [rax + rdi*4]
    mov     [rel current_rgb], eax
    ret
.rgb_direto:
    or      edi, 0xFF000000
    cmp     edi, BG_COLOR
    jne     .salva_rgb
    mov     edi, TEXTO_PADRAO
.salva_rgb:
    mov     [rel current_rgb], edi
    ret

set_input_base:
    mov     rax, [rel cursor_pos]
    mov     [rel input_base_pos], rax
    call    draw_cursor_block
    ret

move_cursor:
update_cursor:
    call    draw_cursor_block
    ret

print_string:
    push    rax
    push    rsi
.prox:
    lodsb
    test    al, al
    jz      .fim_str
    call    print_char
    jmp     .prox
.fim_str:
    pop     rsi
    pop     rax
    ret

print_newline:
    push    rax
    mov     al, 10
    call    print_char
    pop     rax
    ret

clear_screen:
    push    rax
    push    rbx
    push    rcx
    push    rdx
    push    rsi
    push    rdi
    push    r8
    push    r9
    push    r10
    push    r11

    mov     byte [rel utf8_skip], 0
    mov     byte [rel utf8_lead], 0
    mov     dword [rel current_rgb], TEXTO_PADRAO

    cmp     qword [rel fb_base], 0
    je      .reset_pos

    call    get_pitch_bytes
    mov     eax, [rel fb_altura]
    imul    rax, r8
    shr     rax, 2
    mov     rcx, rax
    mov     rdi, [rel fb_base]
    mov     eax, BG_COLOR
    rep     stosd

    ; Barra superior (32px) + filete ciano neon (2px)
    mov     rdi, [rel fb_base]
    mov     eax, HEADER_BG_COLOR
    mov     ecx, [rel fb_largura]
    imul    ecx, 32
    rep     stosd

    mov     eax, ACCENT_CIANO
    mov     ecx, [rel fb_largura]
    shl     ecx, 1
    rep     stosd

    mov     edi, 12
    lea     rdx, [rel titulo_terminal]
    mov     ecx, ACCENT_CIANO
    call    texto_centralizado

    ; Barra de rodapé (FOOTER_H px) com filete roxo neon
    mov     eax, [rel fb_altura]
    sub     eax, FOOTER_H
    jle     .reset_pos
    mov     edx, [rel fb_largura]
    imul    rax, rdx
    shl     rax, 2
    mov     rdi, [rel fb_base]
    add     rdi, rax

    mov     eax, ACCENT_ROXO
    mov     ecx, [rel fb_largura]
    rep     stosd

    mov     eax, HEADER_BG_COLOR
    mov     ecx, [rel fb_largura]
    imul    ecx, (FOOTER_H - 1)
    rep     stosd

    mov     edi, [rel fb_altura]
    sub     edi, 16
    lea     rdx, [rel rodape_terminal]
    mov     ecx, TEXTO_SUAVE
    call    texto_centralizado

.reset_pos:
    mov     qword [rel cursor_pos], 0
    mov     qword [rel input_base_pos], 0
    call    draw_cursor_block

    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdi
    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    pop     rax
    ret

print_num:
    push    rax
    push    rbx
    push    rcx
    push    rdx
    push    rsi

    mov     rcx, 10
    xor     rsi, rsi

.div_loop:
    xor     rdx, rdx
    div     rcx
    push    rdx
    inc     rsi
    test    rax, rax
    jnz     .div_loop

.print_loop:
    pop     rax
    add     al, '0'
    call    print_char
    dec     rsi
    jnz     .print_loop

    pop     rsi
    pop     rdx
    pop     rcx
    pop     rbx
    pop     rax
    ret
