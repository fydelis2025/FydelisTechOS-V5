; ============================================================================
; FydelisTech OS — MBR Estágio 1 (Legacy BIOS -> BootInfo 0x5000)
; Preserva Tabela de Partições (bytes 446..509) e repassa Boot Drive em DL
; Salvador • Bahia
; ============================================================================
BITS 16
ORG 0x7C00

BOOTINFO_ADDR       equ 0x5000
BOOTINFO_MAGIC_LO   equ 0x4442      ; "DB"
BOOTINFO_MAGIC_HI   equ 0x4659      ; "FY" -> "FYDB" (0x46594442)
BOOT_MODE_LEGACY    equ 1

start:
    cli
    xor     ax, ax
    mov     ds, ax
    mov     es, ax
    mov     ss, ax
    mov     sp, 0x7C00
    sti

    ; Valida drive de boot passado pelo BIOS em DL
    cmp     dl, 0x00
    je      .store_drive
    cmp     dl, 0x80
    jae     .store_drive
    mov     dl, 0x80                ; Fallback seguro para 1o HDD (0x80)
.store_drive:
    mov     [boot_drive], dl

    ; Preenche BootInfo unificado em 0x5000 (Legacy BIOS, Secure Boot = OFF)
    mov     di, BOOTINFO_ADDR
    mov     word [di + 0], BOOTINFO_MAGIC_LO
    mov     word [di + 2], BOOTINFO_MAGIC_HI
    mov     word [di + 4], BOOT_MODE_LEGACY ; boot_mode = 1 (Legacy BIOS)
    mov     word [di + 6], 0
    mov     word [di + 8], 0                ; secure_boot = 0 (N/A em Legacy)
    mov     word [di + 10], 0
    mov     word [di + 12], 0               ; setup_mode = 0
    mov     word [di + 14], 0

    ; Sinal de vida cedo: serial COM1 + tela (antes de carregar o kernel)
    mov     dx, 0x3F9
    xor     al, al
    out     dx, al
    mov     dx, 0x3FB
    mov     al, 0x80
    out     dx, al
    mov     dx, 0x3F8
    mov     al, 0x01
    out     dx, al
    mov     dx, 0x3F9
    xor     al, al
    out     dx, al
    mov     dx, 0x3FB
    mov     al, 0x03
    out     dx, al
    mov     si, msg_boot
.print_boot:
    lodsb
    test    al, al
    jz      .boot_msg_ok
    mov     dx, 0x3F8
    out     dx, al
    mov     ah, 0x0E
    int     0x10
    jmp     .print_boot
.boot_msg_ok:

    ; Carrega 576 KB (18 blocos x 64 setores) a partir do LBA 4096 para 0x8000.
    ; Kernel V5.2 tem ~493 KB; 384 KB truncava .rodata/.data (tela preta).
    ; Limite: 0x8000+576K=0x98000, abaixo da memoria de video 0xA0000.
    mov     cx, 18
.load_loop:
    push    cx
    mov     si, dap
    mov     dl, [boot_drive]
    mov     ah, 0x42
    int     0x13
    jc      chs_fallback

    ; Avança destino em 32 KB (segmento +0x0800) e LBA em +64 setores
    add     word [dap_seg], 0x0800
    add     dword [dap_lba], 64
    adc     dword [dap_lba + 4], 0  ; Propaga carry para LBA 64-bit
    pop     cx
    loop    .load_loop

kernel_pronto:
    ; Repassa o drive de boot em DL e o ponteiro BootInfo em BX para o Estágio 2
    mov     dl, [boot_drive]
    mov     bx, BOOTINFO_ADDR
    jmp     0x0000:0x8000

; ISO El Torito (emulacao de disco rigido): alguns BIOS nao aceitam
; leitura LBA (AH=42) no disco emulado. Fallback CHS setor a setor
; com a geometria que o proprio BIOS informa (AH=08).
chs_fallback:
    pop     cx                      ; descarta contador do caminho LBA
    mov     dl, [boot_drive]
    mov     ah, 0x08
    int     0x13
    jc      disk_error
    mov     al, cl
    and     al, 0x3F
    jz      disk_error
    xor     ah, ah
    mov     [chs_spt], ax           ; setores por trilha
    mov     al, dh
    xor     ah, ah
    inc     ax
    mov     [chs_heads], ax         ; cabecas
    mov     dword [chs_lba], 4096
    mov     word [chs_restam], 1152 ; 576 KB / 512
    mov     ax, 0x0800
    mov     es, ax
    xor     bx, bx                  ; ES:BX = 0x8000
.chs_loop:
    ; LBA -> CHS: setor = LBA % spt + 1; temp = LBA / spt
    mov     ax, [chs_lba]
    mov     dx, [chs_lba + 2]
    div     word [chs_spt]
    inc     dx
    mov     [chs_setor], dl
    ; cabeca = temp % heads; cilindro = temp / heads
    xor     dx, dx
    div     word [chs_heads]
    mov     dh, dl                  ; cabeca
    mov     ch, al                  ; cilindro baixo
    mov     cl, [chs_setor]
    mov     al, ah
    shl     al, 6
    or      cl, al                  ; cilindro alto nos bits 6-7 de CL
    mov     dl, [boot_drive]
    mov     ax, 0x0201              ; AH=02 ler, AL=1 setor
    int     0x13
    jc      disk_error
    add     bx, 512
    jnc     .chs_avanca
    mov     ax, es
    add     ax, 0x1000
    mov     es, ax
.chs_avanca:
    inc     dword [chs_lba]
    dec     word [chs_restam]
    jnz     .chs_loop
    jmp     kernel_pronto

disk_error:
    mov     si, msg_erro
.print:
    lodsb
    test    al, al
    jz      .halt
    mov     ah, 0x0E
    int     0x10
    jmp     .print
.halt:
    cli
    hlt
    jmp     .halt

align 4
dap:
    db 0x10                         ; Tamanho do pacote DAP (16 bytes)
    db 0                            ; Reservado
    dw 64                           ; 64 setores (32 KB) por leitura
dap_off:
    dw 0x0000                       ; Offset 0x0000
dap_seg:
    dw 0x0800                       ; Segmento inicial 0x0800 -> endereço físico 0x8000
dap_lba:
    dq 4096                         ; LBA inicial (conforme seek=4096 no Makefile)

boot_drive: db 0
chs_spt:    dw 0
chs_heads:  dw 0
chs_lba:    dd 0
chs_restam: dw 0
chs_setor:  db 0
msg_erro:   db "ERR MBR", 13, 10, 0
msg_boot:   db "FYDELISTECH OS V5.4.2-https-energia MBR: carregando kernel...", 13, 10, 0

; Preenche apenas a área de código (446 bytes), preservando os 64 bytes da Tabela de Partições
times 446-($-$$) db 0
times 64 db 0                       ; Espaço reservado para 4 entradas de partição MBR (16B cada)
dw 0xAA55
