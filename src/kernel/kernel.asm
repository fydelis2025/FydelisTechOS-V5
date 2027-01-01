; ============================================================================
; Kernel FydelisTech OS - v5.0 COMPLETO (DUAL BOOT LEGACY/UEFI + SECURE BOOT)
; Transicao 16/32/64-bit + VESA/GOP + BSS Zero + GDT/IDT + SYSCALL MSRs + Rede
; Salvador - Bahia
; ============================================================================
DEFAULT REL
%include "fydelterm.inc"

extern __bss_start
extern __bss_end
extern gdt_init
extern idt_init
extern cpu_detectar
extern cpu_ativar_recursos
extern kernel_exec_bin
extern construir_estrutura_sistema
extern pmm_inicializar
extern mem_detect_e820
extern mem_total, mem_livre
extern fb_base, fb_largura, fb_altura, fb_pitch, fb_bpp
extern fb_inicializar
extern gpu_preencher_tela
extern gpu_preencher_retangulo
extern get_key
extern reset_buffer
extern set_input_base
extern add_char
extern parse_line
extern interpret_command
extern read_command
extern fyd_commandas_registrar
extern fyd_commandas_completar

extern syscall_handler

extern detectar_disco
extern identificar_disco
extern disco_ler_setor
extern disco_escrever_setor
extern obter_tamanho_disco

extern audio_init
extern bt_detectar_placa
extern bt_inicializar
extern inicializar_nic_mmio
extern net_inicializar

extern e1000_pci_inicializar

extern hosts_inicializar
extern fydlog_inicializar
extern timer_inicializar

extern cve_guard_iniciar
extern cve_guard_adicionar_regra
extern cve_guard_inspecionar_comando

global bytes_para_gb
global _entry16
global _entry64_uefi
global start
global boot_modo_atual
global boot_secure_ativo
global fb_origem_tela
global fb_modo_tela

; ============================================================================
; MACROS AUXILIARES (Compatibilidade ABI SysV C + Assembly)
; ============================================================================
%macro SERIAL_MARK 1
    mov     dx, 0x3F8
    mov     al, %1
    out     dx, al
%endmacro

%macro CALL_PRINT_STR 1
    push    rdi
    push    rsi
    lea     rdi, [rel %1]
    mov     rsi, rdi
    call    print_string
    pop     rsi
    pop     rdi
%endmacro

; ============================================================================
; CONSTANTES
; ============================================================================
BOOTINFO_ADDR        equ 0x5000
BOOTINFO_MAGIC       equ 0x46594442     ; "FYDB"
BOOT_MODE_LEGACY     equ 1
BOOT_MODE_UEFI       equ 2

VBE_INFO_BUF         equ 0x6000
VBE_MODE_BUF         equ 0x6200

; Acima do fim do BSS (V5.3.3: ~20,5 MB, fundo/lixeira/http): zerar o
; BSS nao pode apagar page tables/pilha. ASSERT no linker.ld protege.
PT_PML4_BASE         equ 0x1800000
PT_PDPT_BASE         equ 0x1801000
PT_PD0_BASE          equ 0x1802000
PT_PD1_BASE          equ 0x1803000
PT_PD2_BASE          equ 0x1804000
PT_PD3_BASE          equ 0x1805000
FB_PD_POOL_BASE      equ 0x1806000
FB_PD_POOL_STRIDE    equ 0x1000

KERNEL_STACK_TOP     equ 0x1900000
GB_MULT              equ 1073741824

MSR_EFER             equ 0xC0000080
MSR_STAR             equ 0xC0000081
MSR_LSTAR            equ 0xC0000082
MSR_FMASK            equ 0xC0000084

STAR_EDX_VAL         equ 0x00100008
FMASK_IF_BIT         equ 0x00000200

PS2_DATA_PORT        equ 0x60
PS2_STATUS_PORT      equ 0x64
PS2_OBF_MASK         equ 0x01
PS2_POLL_LIMIT       equ 64

; PALETA PROFISSIONAL CYBERPUNK (FydelisTech OS v5.0)
COR_FUNDO            equ 0xFF0D081C     ; Roxo-obsidiana profundo
COR_HEADER_BG        equ 0xFF1B0F38     ; Barra superior
COR_ROXO_NEON        equ 0xFF9D4EDD     ; Borda / Destaque roxo
COR_CIANO_NEON       equ 0xFF00F5D4     ; Ciano neon
COR_TEXTO            equ 0xFFF1F5F9     ; Branco gelo legivel

; ============================================================================
; VETOR DE ENTRADA DUAL NO TOPO DE .text._start (FIXADO EM 0x8000)
; ============================================================================
section .text._start
BITS 16
_entry16:
    jmp     short _legacy_16_start
    nop

times 16 - ($ - _entry16) db 0x90

BITS 64
_entry64_uefi:
    cli
    cld
    lgdt    [rel gdt64_boot_desc]
    push    0x18
    lea     rax, [rel .reload_cs64]
    push    rax
    retfq

.reload_cs64:
    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    mov     ss, ax
    mov     rsp, KERNEL_STACK_TOP

    call    configurar_paginacao_64
    call    configurar_syscall_64

    mov     rbx, BOOTINFO_ADDR
    mov     rax, [rbx + 16]
    test    rax, rax
    jz      .ir_para_start
    mov     rdi, rax
    call    mapear_fb_regiao_64

.ir_para_start:
    jmp     start

; ============================================================================
; TRANSICAO LEGACY BIOS (16 -> 32 -> 64-BIT)
; ============================================================================
BITS 16
_legacy_16_start:
    cli
    xor     ax, ax
    mov     ds, ax
    mov     es, ax
    mov     ss, ax
    mov     sp, 0x7C00

    mov     di, BOOTINFO_ADDR
    mov     word [di + 0], 0x4442
    mov     word [di + 2], 0x4659
    mov     word [di + 4], BOOT_MODE_LEGACY
    mov     word [di + 6], 0
    mov     word [di + 8], 0
    mov     word [di + 10], 0
    mov     word [di + 12], 0
    mov     word [di + 14], 0
    mov     dword [di + 16], 0
    mov     dword [di + 20], 0

    ; ---- Tela automatica (V5.3.2): EDID (nativo) + enumeracao VBE ----
    ; Variaveis em 0x6500 (livre, abaixo da pilha 0x7C00):
    ;  +0 edid_w  +2 edid_h  +4 lista_off +6 lista_seg +8 restantes
    ;  +10 melhor_modo +12 melhor_w +14 melhor_h +16 melhor_pitch
    ;  +18 melhor_tier +20 origem +24 melhor_area(dword) +28 melhor_fb(dword)
    ;  +32 modo_atual +34 cand_w +36 cand_h +38 cand_pitch +40 cand_tier
    ;  +44 cand_area(dword) +48 cand_fb(dword) +52 vram_kb(dword)
    mov     di, 0x6500
    xor     ax, ax
    mov     cx, 32
    rep     stosw

    mov     dword [VBE_INFO_BUF], '2EBV'
    mov     di, VBE_INFO_BUF
    mov     ax, 0x4F00
    int     0x10
    cmp     ax, 0x004F
    jne     .sem_vesa

    ; VRAM total (blocos de 64 KiB em VBE_INFO+0x12) -> KiB
    movzx   eax, word [VBE_INFO_BUF + 0x12]
    shl     eax, 6
    mov     [0x6500 + 52], eax

    ; EDID via VBE/DDC: resolucao nativa do monitor (tela de 14" etc.)
    mov     ax, 0x4F15
    mov     bl, 0x01
    xor     cx, cx
    xor     dx, dx
    mov     di, 0x6400
    int     0x10
    cmp     ax, 0x004F
    jne     .sem_edid
    cmp     byte [0x6400 + 0], 0x00
    jne     .sem_edid
    cmp     byte [0x6400 + 1], 0xFF
    jne     .sem_edid
    cmp     word [0x6400 + 54], 0        ; pixel clock do timing preferido
    je      .sem_edid
    movzx   ax, byte [0x6400 + 54 + 2]
    movzx   bx, byte [0x6400 + 54 + 4]
    and     bx, 0xF0
    shl     bx, 4
    or      ax, bx
    mov     [0x6500 + 0], ax             ; edid_w
    movzx   ax, byte [0x6400 + 54 + 5]
    movzx   bx, byte [0x6400 + 54 + 7]
    and     bx, 0xF0
    shl     bx, 4
    or      ax, bx
    mov     [0x6500 + 2], ax             ; edid_h
.sem_edid:

    ; Lista de modos VBE (far ptr em VBE_INFO+0x0E)
    mov     ax, [VBE_INFO_BUF + 0x0E]
    mov     [0x6500 + 4], ax
    mov     ax, [VBE_INFO_BUF + 0x10]
    mov     [0x6500 + 6], ax
    mov     word [0x6500 + 8], 160

.loop_modos:
    cmp     word [0x6500 + 8], 0
    je      .fim_modos
    dec     word [0x6500 + 8]
    push    es
    mov     es, [0x6500 + 6]
    mov     si, [0x6500 + 4]
    mov     cx, [es:si]
    pop     es
    cmp     cx, 0xFFFF
    je      .fim_modos
    add     word [0x6500 + 4], 2
    mov     [0x6500 + 32], cx            ; modo_atual
    mov     di, VBE_MODE_BUF
    mov     ax, 0x4F01
    int     0x10
    cmp     ax, 0x004F
    jne     .loop_modos
    ; Atributos: suportado(0) + grafico(4) + LFB linear(7)
    mov     ax, [VBE_MODE_BUF + 0x00]
    test    ax, 0x0001
    jz      .loop_modos
    test    ax, 0x0010
    jz      .loop_modos
    test    ax, 0x0080
    jz      .loop_modos
    cmp     byte [VBE_MODE_BUF + 0x19], 32   ; bpp: desenho e 32-bit
    jne     .loop_modos
    mov     ax, [VBE_MODE_BUF + 0x12]        ; largura
    cmp     ax, 800
    jb      .loop_modos
    cmp     ax, 2560
    ja      .loop_modos
    mov     [0x6500 + 34], ax
    mov     ax, [VBE_MODE_BUF + 0x14]        ; altura
    cmp     ax, 600
    jb      .loop_modos
    cmp     ax, 1600
    ja      .loop_modos
    mov     [0x6500 + 36], ax
    mov     ax, [VBE_MODE_BUF + 0x10]        ; pitch (bytes/linha)
    mov     bx, [0x6500 + 34]
    shl     bx, 2
    cmp     ax, bx
    jb      .loop_modos
    mov     [0x6500 + 38], ax
    cmp     dword [VBE_MODE_BUF + 0x28], 0   ; PhysBasePtr
    je      .loop_modos
    ; Framebuffer cabe na VRAM?
    movzx   eax, word [0x6500 + 38]
    movzx   ebx, word [0x6500 + 36]
    mul     ebx                              ; eax = bytes do FB
    shr     eax, 10                          ; KiB
    cmp     dword [0x6500 + 52], 0
    je      .vram_ok
    cmp     eax, [0x6500 + 52]
    ja      .loop_modos
.vram_ok:
    ; Tier: 2 = nativo EDID exato; 1 = dentro do nativo (ou sem EDID);
    ;       0 = acima do nativo (so se nao houver nada melhor)
    mov     word [0x6500 + 40], 1
    cmp     word [0x6500 + 0], 0
    je      .tier_ok
    mov     ax, [0x6500 + 34]
    cmp     ax, [0x6500 + 0]
    jne     .nao_exato
    mov     ax, [0x6500 + 36]
    cmp     ax, [0x6500 + 2]
    jne     .nao_exato
    mov     word [0x6500 + 40], 2
    jmp     .tier_ok
.nao_exato:
    mov     ax, [0x6500 + 34]
    cmp     ax, [0x6500 + 0]
    ja      .acima_nativo
    mov     ax, [0x6500 + 36]
    cmp     ax, [0x6500 + 2]
    jbe     .tier_ok
.acima_nativo:
    mov     word [0x6500 + 40], 0
.tier_ok:
    movzx   eax, word [0x6500 + 34]
    movzx   ebx, word [0x6500 + 36]
    mul     ebx
    mov     [0x6500 + 44], eax               ; cand_area
    ; Melhor ate agora?
    cmp     word [0x6500 + 10], 0
    je      .aceita
    mov     ax, [0x6500 + 40]
    cmp     ax, [0x6500 + 18]
    ja      .aceita
    jb      .loop_modos
    mov     eax, [0x6500 + 44]
    cmp     eax, [0x6500 + 24]
    jbe     .loop_modos
.aceita:
    mov     ax, [0x6500 + 32]
    mov     [0x6500 + 10], ax
    mov     ax, [0x6500 + 34]
    mov     [0x6500 + 12], ax
    mov     ax, [0x6500 + 36]
    mov     [0x6500 + 14], ax
    mov     ax, [0x6500 + 38]
    mov     [0x6500 + 16], ax
    mov     ax, [0x6500 + 40]
    mov     [0x6500 + 18], ax
    mov     eax, [0x6500 + 44]
    mov     [0x6500 + 24], eax
    mov     eax, [VBE_MODE_BUF + 0x28]
    mov     [0x6500 + 28], eax
    jmp     .loop_modos

.fim_modos:
    cmp     word [0x6500 + 10], 0
    je      .fallback_modos
    ; Origem: 1 = nativo EDID, 2 = maior modo seguro enumerado
    mov     word [0x6500 + 20], 2
    cmp     word [0x6500 + 18], 2
    jne     .tenta_dispi
    mov     word [0x6500 + 20], 1
    jmp     .aplica_melhor
.tenta_dispi:
    ; Nativo EDID fora da lista VBE (ex.: 1366x768): Bochs/QEMU dispi
    ; aceita resolucao exata. Hardware real sem dispi cai no VBE abaixo.
    cmp     word [0x6500 + 0], 800
    jb      .aplica_melhor
    cmp     word [0x6500 + 0], 2560
    ja      .aplica_melhor
    cmp     word [0x6500 + 2], 600
    jb      .aplica_melhor
    cmp     word [0x6500 + 2], 1600
    ja      .aplica_melhor
    mov     dx, 0x1CE
    xor     ax, ax
    out     dx, ax
    mov     dx, 0x1CF
    in      ax, dx
    mov     [0x6500 + 54], ax
    cmp     ax, 0xB0C0
    jb      .aplica_melhor
    cmp     ax, 0xB0C5
    ja      .aplica_melhor
    mov     dx, 0x1CE
    mov     ax, 4
    out     dx, ax
    mov     dx, 0x1CF
    xor     ax, ax
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 1
    out     dx, ax
    mov     dx, 0x1CF
    mov     ax, [0x6500 + 0]
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 2
    out     dx, ax
    mov     dx, 0x1CF
    mov     ax, [0x6500 + 2]
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 3
    out     dx, ax
    mov     dx, 0x1CF
    mov     ax, 32
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 5
    out     dx, ax
    mov     dx, 0x1CF
    mov     ax, [0x6500 + 0]
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 4
    out     dx, ax
    mov     dx, 0x1CF
    mov     ax, 0x41
    out     dx, ax
    mov     dx, 0x1CE
    mov     ax, 1
    out     dx, ax
    mov     dx, 0x1CF
    in      ax, dx
    mov     [0x6500 + 56], ax
    ; Bochs/QEMU arredonda largura p/ multiplo de 8 (1366 -> 1360):
    ; aceita leitura a ate 8px do nativo, usando a largura real lida.
    cmp     ax, [0x6500 + 0]
    ja      .aplica_melhor
    mov     bx, [0x6500 + 0]
    sub     bx, 8
    cmp     ax, bx
    jb      .aplica_melhor
    mov     [0x6500 + 12], ax
    shl     ax, 2
    mov     [0x6500 + 16], ax
    mov     ax, [0x6500 + 2]
    mov     [0x6500 + 14], ax
    mov     word [0x6500 + 10], 0
    mov     word [0x6500 + 20], 1
    jmp     .grava_bootinfo
.aplica_melhor:
    mov     bx, [0x6500 + 10]
    or      bx, 0x4000
    mov     ax, 0x4F02
    int     0x10
    cmp     ax, 0x004F
    je      .grava_bootinfo

.fallback_modos:
    ; Modo seguro conhecido (comportamento anterior), origem = 3
    mov     word [0x6500 + 20], 3
    mov     bx, 0x0145
    mov     cx, bx
    mov     di, VBE_MODE_BUF
    mov     ax, 0x4F01
    int     0x10
    cmp     ax, 0x004F
    je      .fallback_ok
    mov     bx, 0x0118
    mov     cx, bx
    mov     di, VBE_MODE_BUF
    mov     ax, 0x4F01
    int     0x10
    cmp     ax, 0x004F
    jne     .sem_vesa
.fallback_ok:
    mov     [0x6500 + 10], bx
    mov     eax, [VBE_MODE_BUF + 0x28]
    mov     [0x6500 + 28], eax
    mov     ax, [VBE_MODE_BUF + 0x12]
    mov     [0x6500 + 12], ax
    mov     ax, [VBE_MODE_BUF + 0x14]
    mov     [0x6500 + 14], ax
    mov     ax, [VBE_MODE_BUF + 0x10]
    mov     [0x6500 + 16], ax
    or      bx, 0x4000
    mov     ax, 0x4F02
    int     0x10
    cmp     ax, 0x004F
    jne     .sem_vesa

.grava_bootinfo:
    mov     si, BOOTINFO_ADDR
    mov     eax, [0x6500 + 28]
    mov     [si + 16], eax
    mov     dword [si + 20], 0
    movzx   eax, word [0x6500 + 12]
    mov     [si + 24], eax
    movzx   eax, word [0x6500 + 14]
    mov     [si + 28], eax
    movzx   eax, word [0x6500 + 16]
    mov     [si + 32], eax
    mov     dword [si + 36], 32
    movzx   eax, word [0x6500 + 20]
    mov     [si + 56], eax               ; fb_origem
    movzx   eax, word [0x6500 + 10]
    mov     [si + 60], eax               ; fb_modo (VBE)
    ; Serial: TELA <w>x<h> origem=<n> edid=<w>x<h> (diagnostico/prova)
    mov     si, .msg_tela_serial
    call    .serial16_str
    mov     ax, [0x6500 + 12]
    call    .serial16_num
    mov     al, 'x'
    call    .serial16_ch
    mov     ax, [0x6500 + 14]
    call    .serial16_num
    mov     si, .msg_tela_serial2
    call    .serial16_str
    mov     ax, [0x6500 + 20]
    call    .serial16_num
    mov     si, .msg_tela_serial3
    call    .serial16_str
    mov     ax, [0x6500 + 0]
    call    .serial16_num
    mov     al, 'x'
    call    .serial16_ch
    mov     ax, [0x6500 + 2]
    call    .serial16_num
    mov     si, .msg_tela_serial4
    call    .serial16_str
    mov     ax, [0x6500 + 54]
    call    .serial16_num
    mov     si, .msg_tela_serial5
    call    .serial16_str
    mov     ax, [0x6500 + 56]
    call    .serial16_num
    mov     al, 13
    call    .serial16_ch
    mov     al, 10
    call    .serial16_ch
    jmp     .sem_vesa

.serial16_ch:
    push    dx
    mov     dx, 0x3F8
    out     dx, al
    pop     dx
    ret
.serial16_str:
    push    ax
    push    si
.serial_laco:
    mov     al, [si]
    test    al, al
    jz      .serial_fim
    call    .serial16_ch
    inc     si
    jmp     .serial_laco
.serial_fim:
    pop     si
    pop     ax
    ret
.serial16_num:
    push    bx
    push    cx
    push    dx
    xor     cx, cx
    mov     bx, 10
.serial_divide:
    xor     dx, dx
    div     bx
    push    dx
    inc     cx
    test    ax, ax
    jnz     .serial_divide
.serial_imprime:
    pop     ax
    add     al, '0'
    call    .serial16_ch
    dec     cx
    jnz     .serial_imprime
    pop     dx
    pop     cx
    pop     bx
    ret
.msg_tela_serial:  db 'TELA ', 0
.msg_tela_serial2: db ' origem=', 0
.msg_tela_serial3: db ' edid=', 0
.msg_tela_serial4: db ' dispi=', 0
.msg_tela_serial5: db ' leu=', 0

.sem_vesa:
    in      al, 0x92
    or      al, 2
    out     0x92, al

    lgdt    [gdt_boot_desc]
    mov     eax, cr0
    or      eax, 1
    mov     cr0, eax
    jmp     0x08:_entry32

BITS 32
_entry32:
    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    mov     ss, ax
    mov     esp, KERNEL_STACK_TOP

    mov     edi, PT_PML4_BASE
    xor     eax, eax
    mov     ecx, 6144
    rep     stosd

    mov     dword [PT_PML4_BASE + 0],  PT_PDPT_BASE + 3
    mov     dword [PT_PDPT_BASE + 0],  PT_PD0_BASE  + 3
    mov     dword [PT_PDPT_BASE + 8],  PT_PD1_BASE  + 3
    mov     dword [PT_PDPT_BASE + 16], PT_PD2_BASE  + 3
    mov     dword [PT_PDPT_BASE + 24], PT_PD3_BASE  + 3

    mov     edi, PT_PD0_BASE
    mov     eax, 0x00000083
    mov     ecx, 1024
.map_2gb_lo:
    mov     [edi], eax
    add     eax, 0x00200000
    add     edi, 8
    dec     ecx
    jnz     .map_2gb_lo

    mov     edi, PT_PD2_BASE
    mov     ecx, 512
.map_gb2:
    mov     [edi], eax
    add     eax, 0x00200000
    add     edi, 8
    dec     ecx
    jnz     .map_gb2

    mov     edi, PT_PD3_BASE
    mov     ecx, 512
.map_gb3:
    mov     [edi], eax
    add     eax, 0x00200000
    add     edi, 8
    dec     ecx
    jnz     .map_gb3

    mov     eax, PT_PML4_BASE
    mov     cr3, eax

    mov     eax, cr4
    or      eax, 1 << 5
    mov     cr4, eax

    mov     ecx, MSR_EFER
    rdmsr
    or      eax, 1 << 8
    or      eax, 1 << 0
    wrmsr

    mov     eax, cr0
    or      eax, 1 << 31
    mov     cr0, eax

    lgdt    [dword gdt64_boot_desc]
    jmp     0x18:start

; ============================================================================
; AUXILIARES DE PAGINACAO, SYSCALL E PS/2 64-BIT
; ============================================================================
BITS 64
configurar_paginacao_64:
    mov     rdi, PT_PML4_BASE
    xor     eax, eax
    mov     rcx, 3072
    rep     stosq

    mov     qword [PT_PML4_BASE + 0],  PT_PDPT_BASE + 3
    mov     qword [PT_PDPT_BASE + 0],  PT_PD0_BASE  + 3
    mov     qword [PT_PDPT_BASE + 8],  PT_PD1_BASE  + 3
    mov     qword [PT_PDPT_BASE + 16], PT_PD2_BASE  + 3
    mov     qword [PT_PDPT_BASE + 24], PT_PD3_BASE  + 3

    mov     rdi, PT_PD0_BASE
    mov     rax, 0x00000083
    mov     rcx, 1024
.u_lo:
    mov     [rdi], rax
    add     rax, 0x00200000
    add     rdi, 8
    dec     rcx
    jnz     .u_lo

    mov     rdi, PT_PD2_BASE
    mov     rcx, 512
.u_gb2:
    mov     [rdi], rax
    add     rax, 0x00200000
    add     rdi, 8
    dec     rcx
    jnz     .u_gb2

    mov     rdi, PT_PD3_BASE
    mov     rcx, 512
.u_gb3:
    mov     [rdi], rax
    add     rax, 0x00200000
    add     rdi, 8
    dec     rcx
    jnz     .u_gb3

    mov     rax, PT_PML4_BASE
    mov     cr3, rax
    ret

configurar_syscall_64:
    push    rax
    push    rcx
    push    rdx

    mov     ecx, MSR_EFER
    rdmsr
    or      eax, (1 << 0) | (1 << 8)
    wrmsr

    mov     ecx, MSR_STAR
    xor     eax, eax
    mov     edx, STAR_EDX_VAL
    wrmsr

    lea     rax, [rel syscall_handler]
    mov     rdx, rax
    shr     rdx, 32
    mov     ecx, MSR_LSTAR
    wrmsr

    mov     ecx, MSR_FMASK
    mov     eax, FMASK_IF_BIT
    xor     edx, edx
    wrmsr

    pop     rdx
    pop     rcx
    pop     rax
    ret

drenar_ps2_residua:
    push    rax
    push    rcx
    mov     ecx, PS2_POLL_LIMIT
.drain_loop:
    in      al, PS2_STATUS_PORT
    test    al, PS2_OBF_MASK
    jz      .drain_done
    in      al, PS2_DATA_PORT
    dec     ecx
    jnz     .drain_loop
.drain_done:
    pop     rcx
    pop     rax
    ret

mapear_fb_regiao_64:
    push    rbx
    push    rcx
    push    rdx
    push    rdi
    push    r8
    push    r9

    test    rdi, rdi
    jz      .fim_map_fb

    mov     rax, rdi
    and     rax, ~0x1FFFFF

    mov     qword [PT_PML4_BASE + 0], PT_PDPT_BASE + 3

    mov     rcx, 32
.loop_2mb:
    mov     r8, rax
    shr     r8, 30
    and     r8, 0x1FF

    mov     r9, [PT_PDPT_BASE + r8 * 8]
    test    r9, 1
    jnz     .pd_pronta

    mov     rbx, r8
    and     rbx, 3
    imul    rbx, FB_PD_POOL_STRIDE
    add     rbx, FB_PD_POOL_BASE

    push    rax
    push    rcx
    push    rdi
    mov     rdi, rbx
    xor     eax, eax
    mov     rcx, 512
    rep     stosq
    pop     rdi
    pop     rcx
    pop     rax

    lea     r9, [rbx + 3]
    mov     [PT_PDPT_BASE + r8 * 8], r9
    jmp     .preenche_pd

.pd_pronta:
    mov     rbx, r9
    and     rbx, ~0xFFF

.preenche_pd:
    mov     r9, rax
    shr     r9, 21
    and     r9, 0x1FF

    mov     rdx, rax
    or      rdx, 0x00000083
    mov     [rbx + r9 * 8], rdx

    add     rax, 0x00200000
    dec     rcx
    jnz     .loop_2mb

    mov     rax, cr3
    mov     cr3, rax

.fim_map_fb:
    pop     r9
    pop     r8
    pop     rdi
    pop     rdx
    pop     rcx
    pop     rbx
    ret

; ============================================================================
; VISUAL PROFISSIONAL DO FYDELTERM (Fundo Escuro + Cabecalho Neon + Tema Claro)
; ============================================================================
preparar_tela_fydelterm:
    push    rbp
    mov     rbp, rsp
    and     rsp, -16

    call    clear_screen

    mov     rsp, rbp
    pop     rbp
    ret

align 8
gdt_boot_start:
    dq 0x0000000000000000
    dq 0x00CF9A000000FFFF
    dq 0x00CF92000000FFFF
    dq 0x00AF9A000000FFFF
gdt_boot_end:

gdt_boot_desc:
    dw gdt_boot_end - gdt_boot_start - 1
    dd gdt_boot_start

gdt64_boot_desc:
    dw gdt_boot_end - gdt_boot_start - 1
    dq gdt_boot_start

; ============================================================================
; ENTRADA PRINCIPAL UNIFICADA DO KERNEL (64-BIT)
; ============================================================================
BITS 64
start:
    cli
    cld
    mov     rsp, KERNEL_STACK_TOP
    and     rsp, -16

    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    mov     ss, ax

    ; Sinal de vida cedo na serial + mascara PIC (IRQ0 sem remapear = vetor 8)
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
    lea     rsi, [rel msg_serial_boot]
.serial_banner:
    lodsb
    test    al, al
    jz      .serial_ok
    mov     dx, 0x3F8
    out     dx, al
    jmp     .serial_banner
.serial_ok:
    mov     al, 0xFF
    out     0x21, al
    out     0xA1, al

    cld
    lea     rdi, [rel __bss_start]
    lea     rcx, [rel __bss_end]
    cmp     rdi, 0x8000
    jb      .bss_limpo
    cmp     rcx, rdi
    jbe     .bss_limpo
    sub     rcx, rdi
    cmp     rcx, 0x2000000
    ja      .bss_limpo
    xor     eax, eax
    rep     stosb
.bss_limpo:

    mov     rsp, KERNEL_STACK_TOP
    and     rsp, -16
    ; GDT antes da IDT: seletor 0x08 da IDT precisa ser codigo 64-bit,
    ; senao interrupcao executa handler em modo 32-bit e corrompe a pilha.
    call    gdt_init
    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    mov     ss, ax
    call    idt_init
    call    timer_inicializar
    sti                     ; timer APIC periodico (vetor 32) conta ticks
    call    cpu_detectar
    call    cpu_ativar_recursos

    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    mov     ss, ax

    and     rsp, -16
    call    configurar_syscall_64

    SERIAL_MARK '0'

    mov     al, 0xFF
    out     0x21, al
    out     0xA1, al
    call    drenar_ps2_residua

    mov     rbx, BOOTINFO_ADDR
    cmp     dword [rbx + 0], BOOTINFO_MAGIC
    jne     .bootinfo_fallback

    mov     eax, [rbx + 4]
    mov     [rel boot_modo_atual], eax
    mov     eax, [rbx + 8]
    mov     [rel boot_secure_ativo], eax

    mov     rax, [rbx + 16]
    mov     [rel fb_base], rax
    mov     eax, [rbx + 24]
    mov     [rel fb_largura], eax
    mov     eax, [rbx + 28]
    mov     [rel fb_altura], eax
    mov     eax, [rbx + 32]
    mov     [rel fb_pitch], eax
    mov     eax, [rbx + 36]
    mov     [rel fb_bpp], eax
    mov     eax, [rbx + 56]
    mov     [rel fb_origem_tela], eax
    mov     eax, [rbx + 60]
    mov     [rel fb_modo_tela], eax
    jmp     .init_video

.bootinfo_fallback:
    mov     dword [rel boot_modo_atual], BOOT_MODE_LEGACY
    mov     dword [rel boot_secure_ativo], 0

.init_video:
    SERIAL_MARK 'V'
    mov     rdi, [rel fb_base]
    test    rdi, rdi
    jz      .pula_fb
    mov     rax, 0xFFFFFFFF
    cmp     rdi, rax
    ja      .pula_fb

    and     rsp, -16
    call    mapear_fb_regiao_64
    and     rsp, -16
    call    fb_inicializar

    mov     rdi, [rel fb_base]
    test    rdi, rdi
    jz      .pula_fb
    mov     rax, 0xFFFFFFFF
    cmp     rdi, rax
    ja      .pula_fb
    and     rsp, -16
    call    mapear_fb_regiao_64

.pula_fb:
    and     rsp, -16
    call    preparar_tela_fydelterm

    SERIAL_MARK 'T'
    CALL_PRINT_STR msg_cabecalho

    CALL_PRINT_STR msg_fw_label
    cmp     dword [rel boot_modo_atual], BOOT_MODE_UEFI
    je      .print_uefi
    CALL_PRINT_STR msg_fw_legacy
    jmp     .print_sb_status

.print_uefi:
    CALL_PRINT_STR msg_fw_uefi

.print_sb_status:
    cmp     dword [rel boot_secure_ativo], 1
    je      .print_sb_on
    CALL_PRINT_STR msg_sb_off
    jmp     .print_tela

.print_tela:
    CALL_PRINT_STR msg_tela_label
    mov     edi, [rel fb_largura]
    call    print_num
    CALL_PRINT_STR msg_tela_x
    mov     edi, [rel fb_altura]
    call    print_num
    CALL_PRINT_STR msg_tela_origem
    mov     edi, [rel fb_origem_tela]
    call    print_num
    call    print_newline
    jmp     .fase_cpu

.print_sb_on:
    CALL_PRINT_STR msg_sb_on
    jmp     .print_tela

    ; ========================================================================
    ; FASE 1 - CPU
    ; ========================================================================
.fase_cpu:
    SERIAL_MARK '1'
    CALL_PRINT_STR msg_fase_cpu
    call    cpu_verificar
    cmp     rax, 1
    jne     .cpu_erro

    CALL_PRINT_STR msg_cpu_info
    CALL_PRINT_STR cpu_vendor
    call    print_newline

    ; ========================================================================
    ; FASE 2 - MEMORIA REAL
    ; ========================================================================
.fase_mem:
    SERIAL_MARK '2'
    CALL_PRINT_STR msg_fase_mem
    and     rsp, -16
    call    pmm_inicializar
    and     rsp, -16
    call    mem_detect_e820

    mov     rax, [rel mem_total]
    mov     [rel mem_total_bytes], rax
    CALL_PRINT_STR msg_mem_total
    mov     rdi, [rel mem_total_bytes]
    call    bytes_para_gb
    mov     rdi, rax
    call    print_num
    CALL_PRINT_STR msg_gb_sufixo

    mov     rax, [rel mem_livre]
    mov     [rel mem_livre_bytes], rax
    CALL_PRINT_STR msg_mem_livre
    mov     rdi, [rel mem_livre_bytes]
    call    bytes_para_gb
    mov     rdi, rax
    call    print_num
    CALL_PRINT_STR msg_gb_sufixo

    ; ========================================================================
    ; FASE 3 - DISCO REAL
    ; ========================================================================
.fase_disco:
    SERIAL_MARK '3'
    CALL_PRINT_STR msg_fase_disco

    xor     rdi, rdi
    and     rsp, -16
    call    detectar_disco
    cmp     rax, 1
    jne     .sem_disco

    xor     rdi, rdi
    lea     rsi, [rel info_disco]
    and     rsp, -16
    call    identificar_disco

    and     rsp, -16
    call    obter_tamanho_disco
    mov     rdi, rax
    call    bytes_para_gb
    mov     [rel disco_tam_gb], eax

    CALL_PRINT_STR msg_disco_tam
    mov     edi, [rel disco_tam_gb]
    call    print_num
    CALL_PRINT_STR msg_gb_sufixo

    jmp     .montar_estrutura

.sem_disco:
    CALL_PRINT_STR msg_sem_disco

.montar_estrutura:
    ; ========================================================================
    ; FASE 4 - ESTRUTURA DE DIRETORIOS (/fyd) & SEGURANCA
    ; ========================================================================
    SERIAL_MARK '4'
    and     rsp, -16
    call    construir_estrutura_sistema
    and     rsp, -16
    call    hosts_inicializar
    and     rsp, -16
    call    fydlog_inicializar

    push    rbp
    mov     rbp, rsp
    and     rsp, -16

    call    cve_guard_iniciar

    lea     rdi, [rel cve_id_1]
    lea     rsi, [rel cve_pad_1]
    lea     rdx, [rel cve_msg_1]
    call    cve_guard_adicionar_regra

    lea     rdi, [rel cve_id_2]
    lea     rsi, [rel cve_pad_2]
    lea     rdx, [rel cve_msg_2]
    call    cve_guard_adicionar_regra

    lea     rdi, [rel cve_id_3]
    lea     rsi, [rel cve_pad_3]
    lea     rdx, [rel cve_msg_3]
    call    cve_guard_adicionar_regra

    lea     rdi, [rel cve_id_4]
    lea     rsi, [rel cve_pad_4]
    lea     rdx, [rel cve_msg_4]
    call    cve_guard_adicionar_regra

    mov     rsp, rbp
    pop     rbp

    ; ========================================================================
    ; FASE 5 - PERIFERICOS & REDE REAL
    ; ========================================================================
    SERIAL_MARK '5'
    CALL_PRINT_STR msg_fase_hw

    push    rbp
    mov     rbp, rsp
    and     rsp, -16

    call    audio_init

    call    bt_detectar_placa
    test    rax, rax
    jz      .sem_bt
    call    bt_inicializar
.sem_bt:

    call    inicializar_nic_mmio
    call    e1000_pci_inicializar
    call    net_inicializar

    mov     rsp, rbp
    pop     rbp

    call    drenar_ps2_residua

    CALL_PRINT_STR msg_hw_ok

.menu:
    SERIAL_MARK 'M'
    CALL_PRINT_STR msg_opcoes

.escolha:
    and     rsp, -16
    call    get_key
    cmp     al, '1'
    je      .modo_terminal
    cmp     al, '2'
    je      .modo_grafico
    pause
    jmp     .escolha

.cpu_erro:
    CALL_PRINT_STR msg_cpu_erro
    cli
    hlt

; ============================================================================
; MODO GRAFICO
; ============================================================================
.modo_grafico:
    and     rsp, -16
    call    clear_screen
    mov     rdi, COR_FUNDO
    and     rsp, -16
    call    gpu_preencher_tela

    push    rbp
    mov     rbp, rsp
    and     rsp, -16

    call    kernel_exec_bin

    mov     rsp, rbp
    pop     rbp

    and     rsp, -16
    call    preparar_tela_fydelterm
    CALL_PRINT_STR msg_encerrado
    call    print_newline
    jmp     .modo_terminal

; ============================================================================
; MODO TERMINAL
; ============================================================================
.modo_terminal:
    and     rsp, -16
    call    preparar_tela_fydelterm
    CALL_PRINT_STR msg_cabecalho

main_loop:
    and     rsp, -16
    call    reset_buffer
    CALL_PRINT_STR msg_prompt
    and     rsp, -16
    call    set_input_base
.le_tecla:
    and     rsp, -16
    call    get_key
    cmp     al, KEY_NULL
    jne     .processa_tecla
    pause
    jmp     .le_tecla
.processa_tecla:
    cmp     al, KEY_ENTER
    je      .executa
    cmp     al, KEY_BACKSPACE
    je      .trata_bs
    cmp     al, KEY_TAB
    je      .completar
    cmp     al, 0x20
    jb      .le_tecla
    cmp     al, 0x7E
    ja      .le_tecla
    push    rax
    mov     edi, eax
    call    add_char
    pop     rax
    mov     edi, eax
    call    print_char
    jmp     .le_tecla
.completar:
    lea     rdi, [rel buffer]
    mov     esi, BUFFER_SIZE
    call    fyd_commandas_completar
    test    eax, eax
    jz      .le_tecla
    lea     rsi, [rel buffer]
    xor     ecx, ecx
.completar_len:
    cmp     byte [rsi + rcx], 0
    je      .completar_ok
    inc     rcx
    jmp     .completar_len
.completar_ok:
    mov     [rel buf_head], rcx
    mov     edi, 0x0D
    call    print_char
    CALL_PRINT_STR msg_prompt
    lea     rsi, [rel buffer]
    call    print_string
    jmp     .le_tecla
.trata_bs:
    cmp     dword [rel buf_head], 0
    je      .le_tecla
    mov     al, KEY_BACKSPACE
    mov     edi, eax
    call    print_char
    mov     al, ' '
    mov     edi, eax
    call    print_char
    mov     al, KEY_BACKSPACE
    mov     edi, eax
    call    print_char
    dec     dword [rel buf_head]
    mov     eax, [rel buf_head]
    lea     rcx, [rel buffer]
    mov     byte [rcx + rax], 0
    jmp     .le_tecla
.executa:
    call    print_newline
    mov     eax, [rel buf_head]
    lea     rcx, [rel buffer]
    mov     byte [rcx + rax], 0
    cmp     dword [rel buf_head], 0
    je      main_loop

    push    rbp
    mov     rbp, rsp
    and     rsp, -16
    lea     rdi, [rel buffer]
    call    cve_guard_inspecionar_comando
    mov     rsp, rbp
    pop     rbp

    cmp     rax, 1
    je      .comando_bloqueado

    lea     rdi, [rel buffer]
    call    fyd_commandas_registrar
    mov     eax, KEY_ENTER
    mov     edi, eax
    call    add_char
    call    read_command
    test    rax, rax
    jz      main_loop
    push    rbp
    mov     rbp, rsp
    and     rsp, -16
    call    parse_line
    call    interpret_command
    mov     rsp, rbp
    pop     rbp
    jmp     main_loop

.comando_bloqueado:
    CALL_PRINT_STR msg_cve_bloqueado
    jmp     main_loop

; ============================================================================
; CONVERSAO DE UNIDADES & CPU
; ============================================================================
section .text
bytes_para_gb:
    mov     rax, rdi
    mov     rcx, GB_MULT
    xor     rdx, rdx
    div     rcx
    ret

print_num:
    push    rbx
    push    rcx
    push    rdx
    push    rbp
    mov     rbp, rsp
    sub     rsp, 32
    and     rsp, -16

    mov     rax, rdi
    mov     rcx, 10
    lea     rbx, [rsp + 31]
    mov     byte [rbx], 0
    dec     rbx

.converte:
    xor     rdx, rdx
    div     rcx
    add     dl, '0'
    mov     [rbx], dl
    dec     rbx
    test    rax, rax
    jnz     .converte

    inc     rbx
    mov     rdi, rbx
    mov     rsi, rbx
    call    print_string

    mov     rsp, rbp
    pop     rbp
    pop     rdx
    pop     rcx
    pop     rbx
    ret

cpu_verificar:
    push    rbx
    pushfq
    pushfq
    xor     qword [rsp], 1 << 21
    popfq
    pushfq
    pop     rax
    xor     rax, [rsp]
    jz      .sem_cpuid
    popfq

    xor     rax, rax
    cpuid
    cmp     rax, 1
    jb      .erro

    xor     rax, rax
    cpuid
    mov     [rel cpu_vendor], ebx
    mov     [rel cpu_vendor + 4], edx
    mov     [rel cpu_vendor + 8], ecx
    mov     byte [cpu_vendor + 12], 0

    mov     rax, 1
    cpuid
    pop     rbx
    mov     rax, 1
    ret

.sem_cpuid:
    popfq
.erro:
    popfq
    pop     rbx
    xor     rax, rax
    ret

; ============================================================================
; MENSAGENS (.rodata)
; ============================================================================
section .rodata
msg_serial_boot:   db 'FYDELISTECH OS V5.4.2-https-energia kernel 64-bit OK',13,10,0
msg_cabecalho:     db '  ============================================================',10
                   db '    FYDELISTECH OS V5.4.2  |  BEM VINDO          ',10
                   db '    Salvador - Bahia     |  FydelTerm Shell                   ',10
                   db '  ============================================================',10,10,0

msg_fw_label:      db '  [FW] Firmware: ', 0
msg_fw_legacy:     db 'Legacy BIOS (MBR)', 0
msg_fw_uefi:       db 'UEFI 64-bit (GPT)', 0
msg_sb_on:         db ' | Secure Boot: HABILITADO', 10, 0
msg_sb_off:        db ' | Secure Boot: DESABILITADO', 10, 0
msg_tela_label:    db '  [OK] Tela automatica: ', 0
msg_tela_x:        db 'x', 0
msg_tela_origem:   db ' origem=', 0

msg_fase_cpu:      db '  [*] Verificando processador...',0
msg_fase_mem:      db '  [*] Inicializando memoria...',0
msg_fase_disco:    db '  [*] Detectando armazenamento...',0
msg_fase_hw:       db '  [*] Inicializando Audio, Bluetooth e Rede E1000...',0
msg_hw_ok:         db ' OK',10,0

msg_cpu_info:      db '  [OK] Processador: ',0
msg_mem_total:     db '  [OK] Memoria Total: ',0
msg_mem_livre:     db '  [OK] Memoria Livre: ',0
msg_disco_tam:     db '  [OK] Tamanho Total: ',0
msg_gb_sufixo:     db ' GB',10,0

msg_opcoes:        db 10,'  Selecione o modo de operacao:',10
                   db '    [1] Terminal FydelTerm',10
                   db '    [2] Area de Trabalho Grafica',10,10,'  fydelterm> ',0
msg_prompt:        db 'fydelterm> ',0
msg_sem_disco:     db '  [!] Disco nao detectado',10,0
msg_cpu_erro:      db '  [X] CPU incompativel',10,0
msg_encerrado:     db '  Sessao grafica encerrada.',10,0

msg_cve_bloqueado: db '  [CVE-GUARD] Execucao bloqueada: assinatura maliciosa detectada!',10,0

cve_id_1:          db 'CVE-2024-3094',0
cve_pad_1:         db '*xz-backdoor*',0
cve_msg_1:         db 'Payload backdoor XZ comprometido',0

cve_id_2:          db 'CVE-2021-44228',0
cve_pad_2:         db '*jndi:ldap*',0
cve_msg_2:         db 'Tentativa de exploracao Log4Shell',0

cve_id_3:          db 'FYD-MEM-001',0
cve_pad_3:         db '*0x90909090*',0
cve_msg_3:         db 'Deteccao de NOP sled em memoria',0

cve_id_4:          db 'FYD-SYS-002',0
cve_pad_4:         db '*rm -rf /*',0
cve_msg_4:         db 'Comando destrutivo bloqueado',0

; ============================================================================
; DADOS (.bss)
; ============================================================================
section .bss
align 4
boot_modo_atual:   resd 1
boot_secure_ativo: resd 1
fb_origem_tela:    resd 1   ; 0=nenhuma 1=EDID 2=maior modo 3=fallback 4=GOP
fb_modo_tela:      resd 1
cpu_vendor:        resb 16
mem_total_bytes:   resq 1
mem_livre_bytes:   resq 1
disco_tam_gb:      resd 1

align 16
info_disco:        resw 256
