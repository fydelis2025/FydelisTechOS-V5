; ======================================
; Keyboard Driver — v5.3-teclado
; FydelisTech OS · Adiel Santos Fontes
;
; Correcao V5.3: o byte pendente da tecla do menu era lido como
; configuracao do 8042 na inicializacao do mouse e gravado de volta,
; desligando a traducao de scancodes (bit 6). O teclado passava a
; enviar conjunto 2 e o driver lia como conjunto 1: "a" virava Enter,
; "d" virava "hh" (make + break F0 ignorado). Agora:
;   - keyboard_inicializar drena o buffer, le a configuracao limpa,
;     forca traducao ligada + clocks ligados e habilita a varredura;
;   - Caps Lock, Shift em simbolos, ABNT2 padrao (F2 alterna US),
;   - sem caractere fantasma ao soltar a tecla.
; ======================================
BITS 64
DEFAULT REL
%define BUILDING_KEYBOARD_DRIVER
%include "fydelterm.inc"

section .data
align 8
current_layout    dq 1   ; 0=US QWERTY, 1=PT-BR ABNT2 (padrao)
shift_pressionado db 0
caps_ativo        db 0
e0_pendente       db 0

section .text
global get_key
global get_key_nb
global set_layout_ptbr, set_layout_us, get_layout_teclado
global keyboard_inicializar, keyboard_drenar

; --------------------------------------
; Espera o 8042 aceitar escrita (bit 1 = 0). ECX = tentativas.
; Saida: CF=1 se estourou.
; --------------------------------------
kb_esperar_escrita:
    in      al, 0x64
    test    al, 0x02
    jz      .pronto
    pause
    dec     ecx
    jnz     kb_esperar_escrita
    stc
    ret
.pronto:
    clc
    ret

; --------------------------------------
; Espera dado no buffer de saida (bit 0 = 1). ECX = tentativas.
; --------------------------------------
kb_esperar_leitura:
    in      al, 0x64
    test    al, 0x01
    jnz     .pronto
    pause
    dec     ecx
    jnz     kb_esperar_leitura
    stc
    ret
.pronto:
    clc
    ret

; --------------------------------------
; Drena bytes pendentes do teclado (nao consome byte do mouse).
; Usado ao abrir o login para descartar a tecla do menu/splash.
; --------------------------------------
keyboard_drenar:
    push    rcx
    mov     ecx, 256
.drena:
    in      al, 0x64
    test    al, 0x01
    jz      .fim
    test    al, 0x20            ; byte do mouse: nao consome
    jnz     .fim
    in      al, 0x60
    dec     ecx
    jnz     .drena
.fim:
    mov     byte [rel shift_pressionado], 0
    mov     byte [rel e0_pendente], 0
    pop     rcx
    ret

; --------------------------------------
; Inicializa teclado + 8042 do jeito certo:
; drena, le configuracao limpa, forca traducao (bit 6) e clocks
; de teclado/mouse ligados (bits 4/5 = 0), grava e habilita
; a varredura do teclado (0xF4).
; --------------------------------------
keyboard_inicializar:
    push    rbx
    push    rcx

    ; 1. Drena tudo que estiver pendente (tecla do menu, ACKs velhos)
    mov     ecx, 256
.drena:
    in      al, 0x64
    test    al, 0x01
    jz      .drenado
    in      al, 0x60
    dec     ecx
    jnz     .drena
.drenado:

    ; 2. Le a configuracao atual do 8042
    mov     ecx, 50000
    call    kb_esperar_escrita
    jc      .sem_config
    mov     al, 0x20            ; comando: ler configuracao
    out     0x64, al
    mov     ecx, 50000
    call    kb_esperar_leitura
    jc      .sem_config
    in      al, 0x60
    mov     bl, al
    jmp     .ajusta
.sem_config:
    mov     bl, 0x47            ; padrao seguro: IRQ1+IRQ12+traducao
.ajusta:
    or      bl, 0x40            ; traducao de scancodes LIGADA
    and     bl, ~0x30           ; clocks de teclado e mouse ligados

    ; 3. Grava a configuracao de volta
    mov     ecx, 50000
    call    kb_esperar_escrita
    jc      .habilita
    mov     al, 0x60            ; comando: escrever configuracao
    out     0x64, al
    mov     ecx, 50000
    call    kb_esperar_escrita
    jc      .habilita
    mov     al, bl
    out     0x60, al

.habilita:
    ; 4. Habilita a varredura do teclado (0xF4) e consome o ACK
    mov     ecx, 50000
    call    kb_esperar_escrita
    jc      .fim
    mov     al, 0xF4
    out     0x60, al
    mov     ecx, 50000
    call    kb_esperar_leitura
    jc      .fim
    in      al, 0x60            ; ACK (0xFA) descartado
.fim:
    mov     byte [rel shift_pressionado], 0
    mov     byte [rel caps_ativo], 0
    mov     byte [rel e0_pendente], 0
    mov     rax, 1
    pop     rcx
    pop     rbx
    ret

; --------------------------------------
; get_key: bloqueante (para FydelTerm modo texto)
; --------------------------------------
get_key:
    call    get_key_nb
    test    al, al
    jnz     .ok
    pause
    jmp     get_key
.ok:
    ret

; --------------------------------------
; get_key_nb: nao-bloqueante (0 = sem tecla valida agora)
; Consome eventos sem caractere (soltar tecla, Shift, Caps) e
; continua lendo, para nao perder a tecla seguinte.
; Nao consome byte do mouse PS/2 (bit 5 da porta 0x64).
; --------------------------------------
get_key_nb:
    push    rbx
.proximo:
    in      al, 0x64
    test    al, 0x01            ; Buffer de saida cheio?
    jz      .sem_tecla
    test    al, 0x20            ; Dado do mouse PS/2 (AUX)?
    jnz     .sem_tecla          ; Nao consome o byte do mouse

    in      al, 0x60

    cmp     al, 0xE0
    je      .marca_e0
    cmp     byte [rel e0_pendente], 1
    je      .trata_e0

    ; Shift esquerdo/direito (make e break)
    cmp     al, 0x2A
    je      .shift_on
    cmp     al, 0x36
    je      .shift_on
    cmp     al, 0xAA
    je      .shift_off
    cmp     al, 0xB6
    je      .shift_off

    ; Caps Lock alterna so no apertar
    cmp     al, 0x3A
    je      .caps_alterna

    ; Ignora break codes (soltar tecla): sem fantasma
    test    al, 0x80
    jnz     .proximo

    cmp     al, 0x3B
    je      .tecla_f1
    cmp     al, 0x3C
    je      .tecla_f2
    cmp     al, 0x44
    je      .tecla_f10
    cmp     al, 0x1C
    je      .enter
    cmp     al, 0x0E
    je      .bs
    cmp     al, 0x39
    je      .espaco
    cmp     al, 0x0F
    je      .tab

    ; Tabela conforme layout + Shift
    movzx   rax, al
    cmp     qword [rel current_layout], 1
    je      .ptbr
    lea     rbx, [rel scancodes_us]
    cmp     byte [rel shift_pressionado], 1
    jne     .traduz
    lea     rbx, [rel scancodes_us_shift]
    jmp     .traduz
.ptbr:
    lea     rbx, [rel scancodes_ptbr]
    cmp     byte [rel shift_pressionado], 1
    jne     .traduz
    lea     rbx, [rel scancodes_ptbr_shift]
.traduz:
    xlatb
    test    al, al
    jz      .proximo

    ; Caps Lock inverte a caixa das letras (Shift+Caps = minuscula)
    cmp     byte [rel caps_ativo], 1
    jne     .retorna
    cmp     al, 'a'
    jb      .caps_maiuscula
    cmp     al, 'z'
    ja      .retorna
    sub     al, 32
    jmp     .retorna
.caps_maiuscula:
    cmp     al, 'A'
    jb      .retorna
    cmp     al, 'Z'
    ja      .retorna
    add     al, 32
.retorna:
    movzx   rax, al
    pop     rbx
    ret

.marca_e0:
    mov     byte [rel e0_pendente], 1
    jmp     .proximo

.trata_e0:
    mov     byte [rel e0_pendente], 0
    test    al, 0x80            ; soltar tecla estendida
    jnz     .proximo
    cmp     al, 0x1C            ; Enter do teclado numerico
    je      .enter
    cmp     al, 0x35            ; / do teclado numerico
    je      .barra
    cmp     al, 0x48
    je      .seta_cima
    cmp     al, 0x4B
    je      .seta_esquerda
    cmp     al, 0x4D
    je      .seta_direita
    cmp     al, 0x50
    je      .seta_baixo
    cmp     al, 0x53            ; Delete
    je      .bs
    jmp     .proximo

.shift_on:
    mov     byte [rel shift_pressionado], 1
    jmp     .proximo
.shift_off:
    mov     byte [rel shift_pressionado], 0
    jmp     .proximo
.caps_alterna:
    xor     byte [rel caps_ativo], 1
    jmp     .proximo

.enter:
    mov     rax, KEY_ENTER
    pop     rbx
    ret
.bs:
    mov     rax, KEY_BACKSPACE
    pop     rbx
    ret
.espaco:
    mov     rax, KEY_SPACE
    pop     rbx
    ret
.tab:
    mov     rax, KEY_TAB
    pop     rbx
    ret
.barra:
    mov     rax, '/'
    pop     rbx
    ret
.seta_cima:
    mov     rax, 0x81
    pop     rbx
    ret
.seta_esquerda:
    mov     rax, 0x82
    pop     rbx
    ret
.seta_direita:
    mov     rax, 0x83
    pop     rbx
    ret
.seta_baixo:
    mov     rax, 0x84
    pop     rbx
    ret
.tecla_f1:
    mov     rax, 0x91
    pop     rbx
    ret
.tecla_f2:
    mov     rax, 0x93
    pop     rbx
    ret
.tecla_f10:
    mov     rax, 0x92
    pop     rbx
    ret
.sem_tecla:
    xor     rax, rax
    pop     rbx
    ret

set_layout_us:
    mov     qword [rel current_layout], 0
    ret
set_layout_ptbr:
    mov     qword [rel current_layout], 1
    ret
get_layout_teclado:
    mov     rax, [rel current_layout]
    ret

; ======================================
; TABELAS DE SCANCODES (conjunto 1)
; ABNT2: cedilha vira c/C e tecla morta retorna o simbolo,
; porque a fonte da tela e ASCII.
; ======================================
section .rodata
align 16
scancodes_us:
db 0,27,49,50,51,52,53,54,55,56,57,48,45,61,8,9
db 113,119,101,114,116,121,117,105,111,112,91,93,10,0,97,115
db 100,102,103,104,106,107,108,59,39,96,0,92,122,120,99,118
db 98,110,109,44,46,47,0,42,0,32,0,0,0,0,0,0
db 0,0,0,0,0,0,0,55,56,57,45,52,53,54,43,49
db 50,51,48,46,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0

scancodes_us_shift:
db 0,27,33,64,35,36,37,94,38,42,40,41,95,43,8,9
db 81,87,69,82,84,89,85,73,79,80,123,125,10,0,65,83
db 68,70,71,72,74,75,76,58,34,126,0,124,90,88,67,86
db 66,78,77,60,62,63,0,42,0,32,0,0,0,0,0,0
db 0,0,0,0,0,0,0,55,56,57,45,52,53,54,43,49
db 50,51,48,46,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0

scancodes_ptbr:
db 0,27,49,50,51,52,53,54,55,56,57,48,45,61,8,9
db 113,119,101,114,116,121,117,105,111,112,39,91,10,0,97,115
db 100,102,103,104,106,107,108,99,126,39,0,93,122,120,99,118
db 98,110,109,44,46,59,0,42,0,32,0,0,0,0,0,0
db 0,0,0,0,0,0,0,55,56,57,45,52,53,54,43,49
db 50,51,48,46,0,0,92,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,47,0,0,0,0,0,0,0,0,0,0,0,0

scancodes_ptbr_shift:
db 0,27,33,64,35,36,37,94,38,42,40,41,95,43,8,9
db 81,87,69,82,84,89,85,73,79,80,96,123,10,0,65,83
db 68,70,71,72,74,75,76,67,94,34,0,125,90,88,67,86
db 66,78,77,60,62,58,0,42,0,32,0,0,0,0,0,0
db 0,0,0,0,0,0,0,55,56,57,45,52,53,54,43,49
db 50,51,48,46,0,0,124,0,0,0,0,0,0,0,0,0
db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
db 0,0,0,63,0,0,0,0,0,0,0,0,0,0,0,0

