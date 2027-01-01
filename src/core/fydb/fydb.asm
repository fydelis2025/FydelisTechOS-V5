; ==========================================================
;  FYDB v2 — NÚCLEO DO BANCO DE DADOS NATIVO DO FYDELISTECHOS
;  Extensão: .fydb
;  Depende de: fydperm.asm + fs_* (camada de arquivos)
;
;  Formato físico do arquivo .fydb:
;    [0..63]    Cabeçalho (64 bytes)
;    [64..]     Slots contíguos de (1 + tam_registro) bytes:
;                 byte [0]          -> Estado (0x00 = livre, 0x01 = ocupado)
;                 bytes [1..tam]    -> Dados do registro
;
;  Build (Linux):  nasm -f elf64 fydb.asm -o fydb.o
; ==========================================================

[BITS 64]
DEFAULT REL

; ── Exportar funções para linkagem com C / Kernel ─────────
[GLOBAL fydb_init]
[GLOBAL fydb_ler]
[GLOBAL fydb_escrever]
[GLOBAL fydb_inserir]
[GLOBAL fydb_remover]
[GLOBAL fydb_buscar]
[GLOBAL fydb_contar]
[GLOBAL fydb_capacidade]
[GLOBAL fydb_proteger]
[GLOBAL fydb_sincronizar]
[GLOBAL fydb_definir_credenciais]

; ── Importar funções externas (camada FS + FydPerm) ───────
EXTERN fydperm_verificar        ; int fydperm_verificar(uint32_t uid, uint32_t gid, void *perm_ptr, uint32_t acesso)
EXTERN fydperm_definir          ; int fydperm_definir(void *perm_ptr, uint32_t modo, uint32_t uid, uint32_t gid)
EXTERN fydperm_bloquear_fydb    ; int fydperm_bloquear_fydb(void *perm_ptr)
EXTERN fs_lseek                 ; long fs_lseek(int fd, long offset, int origem)
EXTERN fs_ler                   ; long fs_ler(int fd, void *buf, size_t tam)
EXTERN fs_escrever              ; long fs_escrever(int fd, const void *buf, size_t tam)
EXTERN fs_fechar                ; long fs_fechar(int fd)
EXTERN fs_fsync                 ; long fs_fsync(int fd)

; ── Constantes internas ──────────────────────────────────
FYDB_ASSINATURA     equ 0x42445946      ; "FYDB" little-endian
FYDB_VERSAO         equ 2
FYDB_CABECALHO      equ 64
FYDB_TAM_MAX_REG    equ 512
FYDB_SLOT_HEADER    equ 1               ; 1 byte de status por slot
FYDB_SLOT_MAX       equ (FYDB_TAM_MAX_REG + FYDB_SLOT_HEADER)

SLOT_LIVRE          equ 0x00
SLOT_OCUPADO        equ 0x01
INDICE_INVALIDO     equ 0xFFFFFFFF

; Bits de acesso idênticos ao fydperm.asm (estilo POSIX)
PERM_EXEC           equ 0x01
PERM_ESCRITA        equ 0x02
PERM_LEITURA        equ 0x04
FYDB_MODO_PADRAO    equ 0x180           ; 0600 octal (rw-------: dono lê/escreve)

; Códigos de retorno
FYDB_OK             equ 0
FYDB_ERRO_IO        equ -1
FYDB_NAO_ENCONTRADO equ -2
FYDB_CHEIO          equ -3
FYDB_ERRO_PARAM     equ -4
FYDB_ERRO_PERM      equ -5

; ── Offsets dentro do cabeçalho (64 bytes exatos) ─────────
CAB_ASSINATURA      equ 0       ; dd (4 bytes: 0..3)
CAB_VERSAO          equ 4       ; db (1 byte:  4)
CAB_TAM_REGISTRO    equ 5       ; dw (2 bytes: 5..6)
CAB_FLAGS           equ 7       ; db (1 byte:  7)
CAB_MAX_REGISTROS   equ 8       ; dd (4 bytes: 8..11)
CAB_QTD_ATUAL       equ 12      ; dd (4 bytes: 12..15)
CAB_PROXIMO_LIVRE   equ 16      ; dd (4 bytes: 16..19)
CAB_CRIPTO_FLAG     equ 20      ; db (1 byte:  20)
CAB_IV              equ 21      ; 16 bytes (21..36)
CAB_PERMISSOES      equ 37      ; 16 bytes FydPerm (37..52)
CAB_RESERVADO       equ 53      ; 11 bytes (53..63)

section .bss
align 16
    buf_cabecalho:  resb FYDB_CABECALHO
    buf_slot:       resb FYDB_SLOT_MAX
    fd_atual:       resd 1
    uid_atual:      resd 1      ; Inicia em 0 (root/sistema)
    gid_atual:      resd 1      ; Inicia em 0 (grupo sistema)

section .text

; ═══════════════════════════════════════════════════════════
;  fydb_definir_credenciais(edi = uid, esi = gid)
;  Define o contexto de usuário/grupo ativo para checagens
;  do FydPerm nas operações subsequentes.
; ═══════════════════════════════════════════════════════════
fydb_definir_credenciais:
    mov [uid_atual], edi
    mov [gid_atual], esi
    xor eax, eax
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: carregar_cabecalho(rdi = fd)
; ═══════════════════════════════════════════════════════════
carregar_cabecalho:
    push r12
    mov r12, rdi

    mov rdi, r12
    xor esi, esi                    ; offset = 0
    xor edx, edx                    ; SEEK_SET = 0
    call fs_lseek
    test rax, rax
    js .erro

    mov rdi, r12
    lea rsi, [buf_cabecalho]
    mov rdx, FYDB_CABECALHO
    call fs_ler
    cmp rax, FYDB_CABECALHO
    jne .erro

    lea rax, [fd_atual]
    mov [rax], r12d
    mov eax, FYDB_OK
    pop r12
    ret

.erro:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: salvar_cabecalho(rdi = fd)
; ═══════════════════════════════════════════════════════════
salvar_cabecalho:
    push r12
    mov r12, rdi

    mov rdi, r12
    xor esi, esi                    ; offset = 0
    xor edx, edx                    ; SEEK_SET = 0
    call fs_lseek
    test rax, rax
    js .erro

    mov rdi, r12
    lea rsi, [buf_cabecalho]
    mov rdx, FYDB_CABECALHO
    call fs_escrever
    cmp rax, FYDB_CABECALHO
    jne .erro

    mov rdi, r12
    call fs_fsync
    test rax, rax
    js .erro

    lea rax, [fd_atual]
    mov [rax], r12d
    mov eax, FYDB_OK
    pop r12
    ret

.erro:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: garantir_cabecalho(rdi = fd)
; ═══════════════════════════════════════════════════════════
garantir_cabecalho:
    push r12
    mov r12, rdi

    ; V5: varios bancos (usuarios/auditoria/config) podem reutilizar o
    ; mesmo numero de fd. Recarregar sempre evita usar cabecalho alheio.
.recarrega:
    mov rdi, r12
    call carregar_cabecalho
    test eax, eax
    jnz .erro

    lea r8, [buf_cabecalho]
    cmp dword [r8 + CAB_ASSINATURA], FYDB_ASSINATURA
    jne .erro
    cmp byte [r8 + CAB_VERSAO], FYDB_VERSAO
    jne .erro

    mov eax, FYDB_OK
    pop r12
    ret

.erro:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: checar_permissao(ecx = acesso_solicitado)
;  Assinatura alvo no fydperm.asm:
;    fydperm_verificar(edi = uid, esi = gid, rdx = perm_ptr, ecx = acesso)
;  Retorna: 0 = permitido, FYDB_ERRO_PERM (-5) = negado
; ═══════════════════════════════════════════════════════════
checar_permissao:
    sub rsp, 8                      ; alinha rsp a 16 bytes
    mov edi, [uid_atual]
    mov esi, [gid_atual]
    lea rdx, [buf_cabecalho + CAB_PERMISSOES]
    ; ecx já contém PERM_LEITURA (0x04) ou PERM_ESCRITA (0x02)
    call fydperm_verificar
    test eax, eax
    jnz .negado
    add rsp, 8
    mov eax, FYDB_OK
    ret
.negado:
    add rsp, 8
    mov eax, FYDB_ERRO_PERM
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: tamanho_slot() -> eax = 1 + CAB_TAM_REGISTRO
; ═══════════════════════════════════════════════════════════
tamanho_slot:
    lea r8, [buf_cabecalho]
    movzx eax, word [r8 + CAB_TAM_REGISTRO]
    add eax, FYDB_SLOT_HEADER
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: offset_slot(rdi = indice) -> rax = offset absoluto
; ═══════════════════════════════════════════════════════════
offset_slot:
    lea r8, [buf_cabecalho]
    movzx rax, word [r8 + CAB_TAM_REGISTRO]
    add rax, FYDB_SLOT_HEADER
    imul rax, rdi
    add rax, FYDB_CABECALHO
    ret

; ═══════════════════════════════════════════════════════════
;  INTERNO: encontrar_slot_livre(rdi = fd) -> eax = indice ou -3
; ═══════════════════════════════════════════════════════════
encontrar_slot_livre:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 8

    mov r12, rdi
    lea r8, [buf_cabecalho]
    mov r13d, [r8 + CAB_MAX_REGISTROS]
    mov ebx, [r8 + CAB_PROXIMO_LIVRE]
    cmp ebx, r13d
    jb .inicia_varredura
    xor ebx, ebx

.inicia_varredura:
    xor r14d, r14d

.loop_livre:
    cmp r14d, r13d
    jae .cheio

    mov rdi, rbx
    call offset_slot

    mov rdi, r12
    mov rsi, rax
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_io

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, FYDB_SLOT_HEADER
    call fs_ler
    cmp rax, FYDB_SLOT_HEADER
    jne .erro_io

    lea r9, [buf_slot]
    cmp byte [r9], SLOT_LIVRE
    je .achou

    inc ebx
    cmp ebx, r13d
    jb .prox_iter
    xor ebx, ebx

.prox_iter:
    inc r14d
    jmp .loop_livre

.achou:
    mov eax, ebx
    jmp .fim

.cheio:
    mov eax, FYDB_CHEIO
    jmp .fim

.erro_io:
    mov eax, FYDB_ERRO_IO

.fim:
    add rsp, 8
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_init(fd, tam_registro, max_registros)
; ═══════════════════════════════════════════════════════════
fydb_init:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 8

    mov r12, rdi                    ; fd
    mov r13, rsi                    ; tam_registro
    mov r14, rdx                    ; max_registros

    test r13, r13
    jz .param_invalido
    cmp r13, FYDB_TAM_MAX_REG
    ja .param_invalido
    test r14, r14
    jz .param_invalido

    lea rax, [fd_atual]
    mov [rax], r12d

    mov rdi, r12
    call carregar_cabecalho
    test eax, eax
    jnz .criar_novo

    lea r8, [buf_cabecalho]
    cmp dword [r8 + CAB_ASSINATURA], FYDB_ASSINATURA
    jne .criar_novo
    cmp byte [r8 + CAB_VERSAO], FYDB_VERSAO
    jne .criar_novo

    movzx rax, word [r8 + CAB_TAM_REGISTRO]
    cmp rax, r13
    jne .param_invalido
    mov eax, [r8 + CAB_MAX_REGISTROS]
    cmp rax, r14
    jne .param_invalido

    ; Verifica permissão de leitura ao abrir banco existente
    mov ecx, PERM_LEITURA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    mov eax, FYDB_OK
    jmp .fim_init

.criar_novo:
    lea rdi, [buf_cabecalho]
    xor eax, eax
    mov ecx, FYDB_CABECALHO
    rep stosb

    lea r8, [buf_cabecalho]
    mov dword [r8 + CAB_ASSINATURA], FYDB_ASSINATURA
    mov byte  [r8 + CAB_VERSAO], FYDB_VERSAO
    mov [r8 + CAB_TAM_REGISTRO], r13w
    mov byte  [r8 + CAB_FLAGS], 0
    mov [r8 + CAB_MAX_REGISTROS], r14d
    mov dword [r8 + CAB_QTD_ATUAL], 0
    mov dword [r8 + CAB_PROXIMO_LIVRE], 0
    mov byte  [r8 + CAB_CRIPTO_FLAG], 0

    ; Inicializa estrutura FydPerm no cabeçalho: modo 0600, dono=uid_atual, grupo=gid_atual
    lea rdi, [buf_cabecalho + CAB_PERMISSOES]
    mov esi, FYDB_MODO_PADRAO
    mov edx, [uid_atual]
    mov ecx, [gid_atual]
    call fydperm_definir
    test eax, eax
    jnz .erro_perm

    ; Prepara slot zerado (SLOT_LIVRE)
    lea rdi, [buf_slot]
    xor eax, eax
    mov ecx, FYDB_SLOT_MAX
    rep stosb

    mov rdi, r12
    mov rsi, FYDB_CABECALHO
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_io

    xor ebx, ebx
.loop_prealoca:
    cmp rbx, r14
    jae .grava_cab_novo

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, r13
    add rdx, FYDB_SLOT_HEADER
    call fs_escrever

    mov rcx, r13
    add rcx, FYDB_SLOT_HEADER
    cmp rax, rcx
    jne .erro_io

    inc rbx
    jmp .loop_prealoca

.grava_cab_novo:
    mov rdi, r12
    call salvar_cabecalho
    test eax, eax
    jnz .erro_io

    mov eax, FYDB_OK
    jmp .fim_init

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_init

.param_invalido:
    mov eax, FYDB_ERRO_PARAM
    jmp .fim_init

.erro_io:
    mov eax, FYDB_ERRO_IO

.fim_init:
    add rsp, 8
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_ler(fd, indice, buffer)
; ═══════════════════════════════════════════════════════════
fydb_ler:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 8

    mov r12, rdi
    mov r13, rsi
    mov r14, rdx

    test r14, r14
    jz .erro_param

    mov rdi, r12
    call garantir_cabecalho
    test eax, eax
    jnz .erro_ler

    mov ecx, PERM_LEITURA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    cmp r13, 0
    jl .erro_param
    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_MAX_REGISTROS]
    cmp r13, rax
    jae .erro_param

    mov rdi, r13
    call offset_slot

    mov rdi, r12
    mov rsi, rax
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_ler

    call tamanho_slot
    mov rbx, rax

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, rbx
    call fs_ler
    cmp rax, rbx
    jne .erro_ler

    lea rsi, [buf_slot]
    cmp byte [rsi], SLOT_OCUPADO
    jne .nao_encontrado

    inc rsi
    mov rdi, r14
    lea r8, [buf_cabecalho]
    movzx ecx, word [r8 + CAB_TAM_REGISTRO]
    rep movsb

    mov eax, FYDB_OK
    jmp .fim_ler

.nao_encontrado:
    mov eax, FYDB_NAO_ENCONTRADO
    jmp .fim_ler

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_ler

.erro_param:
    mov eax, FYDB_ERRO_PARAM
    jmp .fim_ler

.erro_ler:
    mov eax, FYDB_ERRO_IO

.fim_ler:
    add rsp, 8
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_escrever(fd, indice, registro)
; ═══════════════════════════════════════════════════════════
fydb_escrever:
    push rbx
    push r12
    push r13
    push r14
    push r15

    mov r12, rdi
    mov r13, rsi
    mov r14, rdx

    test r14, r14
    jz .erro_param

    mov rdi, r12
    call garantir_cabecalho
    test eax, eax
    jnz .erro_esc

    mov ecx, PERM_ESCRITA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    cmp r13, 0
    jl .erro_param
    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_MAX_REGISTROS]
    cmp r13, rax
    jae .erro_param

    mov rdi, r13
    call offset_slot
    mov r15, rax

    mov rdi, r12
    mov rsi, r15
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_esc

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, FYDB_SLOT_HEADER
    call fs_ler
    cmp rax, FYDB_SLOT_HEADER
    jne .erro_esc

    lea r9, [buf_slot]
    movzx ebx, byte [r9]

    mov byte [r9], SLOT_OCUPADO
    lea rdi, [r9 + FYDB_SLOT_HEADER]
    mov rsi, r14
    lea r8, [buf_cabecalho]
    movzx ecx, word [r8 + CAB_TAM_REGISTRO]
    rep movsb

    mov rdi, r12
    mov rsi, r15
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_esc

    call tamanho_slot
    mov r15, rax

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, r15
    call fs_escrever
    cmp rax, r15
    jne .erro_esc

    cmp bl, SLOT_LIVRE
    jne .sync_somente

    lea r8, [buf_cabecalho]
    inc dword [r8 + CAB_QTD_ATUAL]
    mov rdi, r12
    call salvar_cabecalho
    test eax, eax
    jnz .erro_esc
    jmp .ok_esc

.sync_somente:
    mov rdi, r12
    call fs_fsync
    test rax, rax
    js .erro_esc

.ok_esc:
    mov eax, FYDB_OK
    jmp .fim_esc

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_esc

.erro_param:
    mov eax, FYDB_ERRO_PARAM
    jmp .fim_esc

.erro_esc:
    mov eax, FYDB_ERRO_IO

.fim_esc:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_inserir(fd, registro) -> retorna índice >= 0 ou erro
; ═══════════════════════════════════════════════════════════
fydb_inserir:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 8

    mov r12, rdi
    mov r13, rsi

    test r13, r13
    jz .erro_param

    mov rdi, r12
    call garantir_cabecalho
    test eax, eax
    jnz .erro_io

    mov ecx, PERM_ESCRITA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_QTD_ATUAL]
    cmp eax, [r8 + CAB_MAX_REGISTROS]
    jae .cheio

    mov rdi, r12
    call encontrar_slot_livre
    cmp eax, 0
    jl .fim_inserir
    mov r14d, eax

    mov rdi, r12
    mov rsi, r14
    mov rdx, r13
    call fydb_escrever
    test eax, eax
    jnz .fim_inserir

    lea r8, [buf_cabecalho]
    lea eax, [r14d + 1]
    cmp eax, [r8 + CAB_MAX_REGISTROS]
    jb .salva_hint
    xor eax, eax

.salva_hint:
    mov [r8 + CAB_PROXIMO_LIVRE], eax
    mov rdi, r12
    call salvar_cabecalho
    test eax, eax
    jnz .erro_io

    mov eax, r14d
    jmp .fim_inserir

.cheio:
    mov eax, FYDB_CHEIO
    jmp .fim_inserir

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_inserir

.erro_param:
    mov eax, FYDB_ERRO_PARAM
    jmp .fim_inserir

.erro_io:
    mov eax, FYDB_ERRO_IO

.fim_inserir:
    add rsp, 8
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_remover(fd, indice)
; ═══════════════════════════════════════════════════════════
fydb_remover:
    push rbx
    push r12
    push r13
    push r14
    sub rsp, 8

    mov r12, rdi
    mov r13, rsi

    mov rdi, r12
    call garantir_cabecalho
    test eax, eax
    jnz .erro_io

    mov ecx, PERM_ESCRITA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    cmp r13, 0
    jl .nao_existe
    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_MAX_REGISTROS]
    cmp r13, rax
    jae .nao_existe

    mov rdi, r13
    call offset_slot
    mov r14, rax

    mov rdi, r12
    mov rsi, r14
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_io

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, FYDB_SLOT_HEADER
    call fs_ler
    cmp rax, FYDB_SLOT_HEADER
    jne .erro_io

    lea r9, [buf_slot]
    cmp byte [r9], SLOT_OCUPADO
    jne .nao_existe

    call tamanho_slot
    mov ebx, eax
    lea rdi, [buf_slot]
    xor eax, eax
    mov ecx, ebx
    rep stosb

    mov rdi, r12
    mov rsi, r14
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_io

    mov rdi, r12
    lea rsi, [buf_slot]
    mov rdx, rbx
    call fs_escrever
    cmp rax, rbx
    jne .erro_io

    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_QTD_ATUAL]
    test eax, eax
    jz .atualiza_hint
    dec eax
    mov [r8 + CAB_QTD_ATUAL], eax

.atualiza_hint:
    cmp r13d, [r8 + CAB_PROXIMO_LIVRE]
    jae .persiste_cab
    mov [r8 + CAB_PROXIMO_LIVRE], r13d

.persiste_cab:
    mov rdi, r12
    call salvar_cabecalho
    test eax, eax
    jnz .erro_io

    mov eax, FYDB_OK
    jmp .fim_rem

.nao_existe:
    mov eax, FYDB_NAO_ENCONTRADO
    jmp .fim_rem

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_rem

.erro_io:
    mov eax, FYDB_ERRO_IO

.fim_rem:
    add rsp, 8
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_buscar(fd, chave, offset_campo, tam_campo)
; ═══════════════════════════════════════════════════════════
fydb_buscar:
    push rbx
    push r12
    push r13
    push r14
    push r15

    mov r12, rdi
    mov r13, rsi
    mov r14, rdx
    mov r15, rcx

    test r13, r13
    jz .erro_param
    test r15, r15
    jz .erro_param

    mov rdi, r12
    call garantir_cabecalho
    test eax, eax
    jnz .erro_io

    mov ecx, PERM_LEITURA
    call checar_permissao
    test eax, eax
    jnz .erro_perm

    lea r8, [buf_cabecalho]
    movzx eax, word [r8 + CAB_TAM_REGISTRO]
    mov rcx, r14
    add rcx, r15
    cmp rcx, rax
    ja .erro_param

    mov rdi, r12
    mov rsi, FYDB_CABECALHO
    xor edx, edx
    call fs_lseek
    test rax, rax
    js .erro_io

    xor ebx, ebx

.busca_loop:
    lea r8, [buf_cabecalho]
    cmp ebx, [r8 + CAB_MAX_REGISTROS]
    jae .nao_encontrado

    call tamanho_slot
    mov rdx, rax
    push rdx
    mov rdi, r12
    lea rsi, [buf_slot]
    call fs_ler
    pop rcx
    cmp rax, rcx
    jne .erro_io

    lea r9, [buf_slot]
    cmp byte [r9], SLOT_OCUPADO
    jne .proximo

    lea rdi, [r9 + FYDB_SLOT_HEADER]
    add rdi, r14
    mov rsi, r13
    mov rcx, r15
    repe cmpsb
    je .encontrado

.proximo:
    inc ebx
    jmp .busca_loop

.encontrado:
    mov eax, ebx
    jmp .fim_busca

.nao_encontrado:
    mov eax, FYDB_NAO_ENCONTRADO
    jmp .fim_busca

.erro_perm:
    mov eax, FYDB_ERRO_PERM
    jmp .fim_busca

.erro_param:
    mov eax, FYDB_ERRO_PARAM
    jmp .fim_busca

.erro_io:
    mov eax, FYDB_ERRO_IO

.fim_busca:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_contar(fd) -> retorna qtd_atual ou erro negativo
; ═══════════════════════════════════════════════════════════
fydb_contar:
    push r12
    mov r12, rdi

    call garantir_cabecalho
    test eax, eax
    jnz .erro_c

    mov ecx, PERM_LEITURA
    call checar_permissao
    test eax, eax
    jnz .erro_perm_c

    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_QTD_ATUAL]
    pop r12
    ret

.erro_perm_c:
    mov eax, FYDB_ERRO_PERM
    pop r12
    ret

.erro_c:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_capacidade(fd) -> retorna max_registros ou erro negativo
; ═══════════════════════════════════════════════════════════
fydb_capacidade:
    push r12
    mov r12, rdi

    call garantir_cabecalho
    test eax, eax
    jnz .erro_k

    mov ecx, PERM_LEITURA
    call checar_permissao
    test eax, eax
    jnz .erro_perm_k

    lea r8, [buf_cabecalho]
    mov eax, [r8 + CAB_MAX_REGISTROS]
    pop r12
    ret

.erro_perm_k:
    mov eax, FYDB_ERRO_PERM
    pop r12
    ret

.erro_k:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_proteger(fd) -> ativa bloqueio via FydPerm e persiste
; ═══════════════════════════════════════════════════════════
fydb_proteger:
    push r12
    mov r12, rdi

    call garantir_cabecalho
    test eax, eax
    jnz .erro_p

    mov ecx, PERM_ESCRITA
    call checar_permissao
    test eax, eax
    jnz .erro_perm_p

    lea rdi, [buf_cabecalho + CAB_PERMISSOES]
    call fydperm_bloquear_fydb
    test eax, eax
    jnz .erro_perm_p

    mov rdi, r12
    call salvar_cabecalho
    test eax, eax
    jnz .erro_p

    mov eax, FYDB_OK
    pop r12
    ret

.erro_perm_p:
    mov eax, FYDB_ERRO_PERM
    pop r12
    ret

.erro_p:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret

; ═══════════════════════════════════════════════════════════
;  fydb_sincronizar(fd) -> força flush físico no disco
; ═══════════════════════════════════════════════════════════
fydb_sincronizar:
    push r12
    mov r12, rdi

    call fs_fsync
    test rax, rax
    js .erro_s

    mov eax, FYDB_OK
    pop r12
    ret

.erro_s:
    mov eax, FYDB_ERRO_IO
    pop r12
    ret