/* Instalador guiado (fyd_). Autor: Adiel Santos Fontes.
   Copia a imagem do sistema (boot+kernel+ESP+FAT32 com admin/fydb)
   do disco de boot para o OUTRO disco ATA. Nunca o principal.

   Ordem segura de fyd_instalador_executar:
     1. travas (confirmacao APAGAR, alvo != boot, tamanhos);
     2. varredura do alvo (CRC32 + detectar vazio) e, ao mesmo tempo,
        copia de backup dos setores que serao sobrescritos para a
        area de backup (origem alem da imagem ou alvo alem dos
        64 MiB) -- sem espaco p/ backup minimo e alvo com dados,
        recusa sem apagar nada;
     3. verificacao do backup por releitura (CRC32) + manifesto;
     4. copia do sistema com CRC32 da origem;
     5. verificacao pos-instalacao (MBR/tabela, FAT32, pastas,
        usuarios.fydb, CRC32 integral do alvo == origem).
   Roteiro de prova em disco real: INSTALADOR.md. */
#include "core/fyd_instalador.h"
#include "security/fyd_audit.h"
#ifdef FYD_INSTALADOR_HOST_TEST
static int fyd_iso_origem_presente(void) { return 0; }
static int fyd_iso_ler_setor512(uint64_t lba, void *buf) {
    (void)lba; (void)buf; return 0;
}
#else
#include "core/fyd_iso.h"
#endif
#include <stdint.h>

#ifndef FYD_INSTALADOR_HOST_TEST
static uint8_t fyd_inb(uint16_t porta){uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(porta));return v;}
static void fyd_outb(uint16_t porta,uint8_t v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(porta));}
#endif

extern uint64_t disco_selecionar(int indice);
extern uint64_t disco_obter_selecionado(void);
extern uint64_t obter_tamanho_disco(void);
extern uint64_t disco_ler_setor(uint64_t lba, void *buf);
extern uint64_t disco_escrever_setor(uint64_t lba, const void *buf);
extern uint64_t identificar_disco(int indice, void *buf512);
extern uint64_t flush_disco(void);
extern volatile uint8_t disco_flush_adiado;

/* ---------------- texto (sem libc) ---------------- */
static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static size_t app(char *o, size_t m, size_t p, const char *s) {
    while (s && *s && p + 1 < m) o[p++] = *s++;
    if (m) o[p] = 0;
    return p;
}
static size_t appn(char *o, size_t m, size_t p, uint64_t v) {
    char b[24]; int n = 0;
    if (!v) b[n++] = '0';
    while (v) { b[n++] = (char)('0' + v % 10); v /= 10; }
    while (n && p + 1 < m) o[p++] = b[--n];
    if (m) o[p] = 0;
    return p;
}
static size_t apphex32(char *o, size_t m, size_t p, uint32_t v) {
    static const char *H = "0123456789abcdef";
    p = app(o, m, p, "0x");
    for (int i = 7; i >= 0; i--) {
        char c[2] = { H[(v >> (i * 4)) & 0xF], 0 };
        p = app(o, m, p, c);
    }
    return p;
}
static int eq(const char *a, const char *b) {
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}
#ifdef FYD_INSTALADOR_HOST_TEST
static void serial(const char *s) { (void)s; } /* host: sem porta 0x3F8 */
#else
static void serial(const char *s) {
    for (int i = 0; s && s[i]; i++) {
        while ((fyd_inb(0x3FD) & 0x20) == 0) { }
        fyd_outb(0x3F8, (uint8_t)s[i]);
    }
}
#endif
static uint16_t ler16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t ler32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t ler64(const uint8_t *p) {
    return (uint64_t)ler32(p) | ((uint64_t)ler32(p + 4) << 32);
}
static void gravar32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void gravar64(uint8_t *p, uint64_t v) {
    gravar32(p, (uint32_t)v); gravar32(p + 4, (uint32_t)(v >> 32));
}

/* ---------------- logica pura ---------------- */
int fyd_instalador_confirmacao_ok(const char *confirmacao) {
    return eq(confirmacao, "APAGAR");
}
int fyd_instalador_escolher_alvo(int boot, int boot_presente,
                                uint64_t boot_setores, int outro_presente,
                                uint64_t outro_setores) {
    if (boot != 0 && boot != 1) return -2;
    if (!boot_presente || boot_setores < FYD_INST_SETORES_SISTEMA)
        return -2; /* origem nao identificada: nao arrisca */
    if (!outro_presente || outro_setores == 0) return -3;
    if (outro_setores < FYD_INST_SETORES_SISTEMA) return -4;
    return boot ^ 1; /* alvo e sempre o outro: nunca o principal */
}
int fyd_instalador_planejar_backup(uint64_t origem_capacidade,
                                   uint64_t alvo_setores, int alvo_vazio,
                                   FydInstBackupPlano *plano) {
    if (!plano) return -1;
    plano->onde = FYD_INST_BACKUP_NENHUM;
    plano->base_lba = FYD_INST_SETORES_SISTEMA;
    plano->setores = 0;
    plano->completo = 0;
    if (alvo_vazio) { /* nada a perder: registro com CRC basta */
        plano->onde = FYD_INST_BACKUP_VAZIO;
        plano->setores = FYD_INST_SETORES_SISTEMA;
        plano->completo = 1;
        return 0;
    }
    uint64_t teto = (FYD_INST_LBA28_MAX + 1) - FYD_INST_SETORES_SISTEMA;
    uint64_t cap_o = origem_capacidade > teto ? teto : origem_capacidade;
    uint64_t cap_a = 0;
    if (alvo_setores > FYD_INST_SETORES_SISTEMA) {
        uint64_t fim = alvo_setores > FYD_INST_LBA28_MAX + 1
                           ? FYD_INST_LBA28_MAX + 1 : alvo_setores;
        cap_a = fim - FYD_INST_SETORES_SISTEMA;
    }
    /* 1 setor de manifesto + dados; salva o maximo que couber. */
    uint64_t dados_o = cap_o ? cap_o - 1 : 0;
    uint64_t dados_a = cap_a ? cap_a - 1 : 0;
    if (dados_o > FYD_INST_SETORES_SISTEMA)
        dados_o = FYD_INST_SETORES_SISTEMA;
    if (dados_a > FYD_INST_SETORES_SISTEMA)
        dados_a = FYD_INST_SETORES_SISTEMA;
    /* Lotes de 128 setores na copia: arredonda para baixo. */
    dados_o &= ~127ULL;
    dados_a &= ~127ULL;
    /* Mais setores salvos vence; empate fica na origem (sobrevive
       mesmo se o alvo falhar e nao mexe alem do que sera apagado). */
    if (dados_o >= dados_a && dados_o >= FYD_INST_BACKUP_MIN_SETORES) {
        plano->onde = FYD_INST_BACKUP_ORIGEM;
        plano->setores = dados_o;
    } else if (dados_a >= FYD_INST_BACKUP_MIN_SETORES) {
        plano->onde = FYD_INST_BACKUP_ALVO;
        plano->setores = dados_a;
    } else {
        return 0; /* NENHUM: chamador recusa se o alvo tiver dados */
    }
    plano->completo = plano->setores >= FYD_INST_SETORES_SISTEMA;
    return 0;
}
uint32_t fyd_instalador_crc32(const void *dados, size_t tam, uint32_t crc) {
    static uint32_t tabela[256];
    static int pronta = 0;
    if (!pronta) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tabela[i] = c;
        }
        pronta = 1;
    }
    const uint8_t *p = (const uint8_t *)dados;
    uint32_t c = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; p && i < tam; i++)
        c = tabela[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static void extrair_identify(const uint8_t *id, int palavra, int palavras,
                             char *saida, size_t tam) {
    if (!saida || !tam) return;
    saida[0] = 0;
    if (!id) return;
    char bruto[48];
    int n = palavras * 2;
    if (n > (int)sizeof(bruto) - 1) n = (int)sizeof(bruto) - 1;
    for (int i = 0; i < palavras && i * 2 < n; i++) {
        /* ATA: 1o caractere no byte alto da palavra. */
        char a = (char)id[(palavra + i) * 2 + 1];
        char b = (char)id[(palavra + i) * 2];
        bruto[i * 2] = (a >= 32 && a < 127) ? a : ' ';
        if (i * 2 + 1 < n)
            bruto[i * 2 + 1] = (b >= 32 && b < 127) ? b : ' ';
    }
    bruto[n] = 0;
    int ini = 0, fim = n;
    while (ini < fim && bruto[ini] == ' ') ini++;
    while (fim > ini && bruto[fim - 1] == ' ') fim--;
    size_t p = 0;
    for (int i = ini; i < fim && p + 1 < tam; i++) saida[p++] = bruto[i];
    saida[p] = 0;
}
void fyd_instalador_parse_identify(const uint8_t identify[512],
                                   char *modelo, size_t tam_modelo,
                                   char *serial_num, size_t tam_serial) {
    extrair_identify(identify, 27, 20, modelo, tam_modelo);   /* modelo */
    extrair_identify(identify, 10, 10, serial_num, tam_serial); /* serial */
}
uint64_t fyd_instalador_mbr_capacidade_livre(const uint8_t mbr[512],
                                             uint64_t base,
                                             uint64_t total_setores) {
    if (!mbr || mbr[510] != 0x55 || mbr[511] != 0xAA) return 0;
    if (total_setores <= base || base > FYD_INST_LBA28_MAX) return 0;
    uint64_t cap = total_setores - base;
    uint64_t teto = (FYD_INST_LBA28_MAX + 1) - base;
    if (cap > teto) cap = teto;
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = mbr + 446 + i * 16;
        uint8_t tipo = e[4];
        if (tipo == 0xEE) return 0; /* GPT: nao adivinha area livre */
        uint64_t ini = ler32(e + 8), tam = ler32(e + 12);
        if (!tipo || !tam) continue;
        if (ini <= base && base < ini + tam) return 0; /* base ocupada */
        if (ini > base && ini - base < cap) cap = ini - base;
    }
    return cap;
}
int fyd_instalador_mbr_particao_fat32(const uint8_t mbr[512],
                                      uint64_t *lba_inicio,
                                      uint64_t *setores) {
    if (!mbr || mbr[510] != 0x55 || mbr[511] != 0xAA) return 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = mbr + 446 + i * 16;
        if ((e[4] == 0x0B || e[4] == 0x0C) && ler32(e + 12)) {
            if (lba_inicio) *lba_inicio = ler32(e + 8);
            if (setores) *setores = ler32(e + 12);
            return 1;
        }
    }
    return 0;
}
int fyd_instalador_fat32_bpb_ok(const uint8_t setor[512],
                                uint32_t *setores_por_cluster,
                                uint32_t *reservados, uint32_t *num_fats,
                                uint32_t *setores_por_fat,
                                uint32_t *cluster_raiz) {
    if (!setor || setor[510] != 0x55 || setor[511] != 0xAA) return 0;
    if (ler16(setor + 11) != 512) return 0;         /* bytes/setor */
    uint32_t spc = setor[13];
    if (!spc || (spc & (spc - 1))) return 0;        /* potencia de 2 */
    uint32_t res = ler16(setor + 14), fats = setor[16];
    uint32_t spf = ler32(setor + 36), raiz = ler32(setor + 44);
    if (!res || !fats || !spf || raiz < 2) return 0;
    const char *sig = "FAT32   ";
    for (int i = 0; i < 8; i++)
        if (setor[82 + i] != (uint8_t)sig[i]) return 0;
    if (setores_por_cluster) *setores_por_cluster = spc;
    if (reservados) *reservados = res;
    if (num_fats) *num_fats = fats;
    if (setores_por_fat) *setores_por_fat = spf;
    if (cluster_raiz) *cluster_raiz = raiz;
    return 1;
}
static char minuscula(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}
static int nome_igual(const char *a, const char *b) {
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] && b[i]) {
        if (minuscula(a[i]) != minuscula(b[i])) return 0;
        i++;
    }
    return a[i] == b[i];
}
int fyd_instalador_dir_achar(const uint8_t setor[512], const char *nome,
                             uint32_t *cluster, uint32_t *tamanho,
                             uint8_t *atributo) {
    if (!setor || !nome || !nome[0]) return 0;
    /* Forma 8.3 do nome pedido, truncando como o fs.asm grava
       (seguranca -> SEGURANC, usuarios.fydb -> USUARIOSFYD). */
    char curto[12];
    for (int i = 0; i < 11; i++) curto[i] = ' ';
    curto[11] = 0;
    size_t i = 0;
    for (; nome[i] && nome[i] != '.'; i++) {
        if (i >= 8) continue;
        char c = nome[i];
        curto[i] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    if (nome[i] == '.') {
        size_t j = 0;
        for (i++; nome[i]; i++, j++) {
            if (j >= 3) continue;
            char c = nome[i];
            curto[8 + j] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
        }
    }
    char lfn[256];
    lfn[0] = 0;
    for (int e = 0; e < 16; e++) {
        const uint8_t *ent = setor + e * 32;
        if (ent[0] == 0x00) return 0;          /* fim do diretorio */
        if (ent[0] == 0xE5) { lfn[0] = 0; continue; } /* apagado */
        if (ent[11] == 0x0F) {                 /* entrada LFN */
            int seq = ent[0] & 0x1F;
            if (seq >= 1 && seq <= 20) {
                static const uint8_t pos[13] =
                    {1,3,5,7,9,14,16,18,20,22,24,28,30};
                int base = (seq - 1) * 13;
                for (int k = 0; k < 13; k++) {
                    uint16_t ch = ler16(ent + pos[k]);
                    lfn[base + k] = (ch && ch < 128) ? (char)ch : 0;
                }
                lfn[base + 13] = 0;
            }
            continue;
        }
        int achou = nome_igual(lfn, nome);
        if (!achou) {
            achou = 1;
            for (int k = 0; k < 11; k++)
                if (ent[k] != (uint8_t)curto[k]) achou = 0;
        }
        lfn[0] = 0;
        if (achou) {
            if (cluster)
                *cluster = ((uint32_t)ler16(ent + 20) << 16) |
                           ler16(ent + 26);
            if (tamanho) *tamanho = ler32(ent + 28);
            if (atributo) *atributo = ent[11];
            return 1;
        }
    }
    return 0;
}
void fyd_instalador_backup_manifesto(uint8_t setor[512], uint64_t setores,
                                     uint32_t crc32, int completo,
                                     int alvo_vazio, uint64_t alvo_setores,
                                     const char *modelo,
                                     const char *serial_num) {
    if (!setor) return;
    for (int i = 0; i < 512; i++) setor[i] = 0;
    for (int i = 0; i < 8; i++)
        setor[i] = (uint8_t)FYD_INST_BACKUP_MANIF_MAGIC[i];
    gravar32(setor + 8, 1);                    /* versao */
    gravar32(setor + 12, completo ? 1 : 0);
    gravar64(setor + 16, setores);             /* setores salvos */
    gravar32(setor + 24, crc32);               /* CRC32 dos dados */
    gravar32(setor + 28, alvo_vazio ? 1 : 0);
    gravar64(setor + 32, alvo_setores);
    cp((char *)setor + 40, modelo ? modelo : "", 48);
    cp((char *)setor + 88, serial_num ? serial_num : "", 24);
}
int fyd_instalador_backup_manifesto_ler(const uint8_t setor[512],
                                        uint64_t *setores, uint32_t *crc32,
                                        int *completo, int *alvo_vazio) {
    if (!setor) return 0;
    for (int i = 0; i < 8; i++)
        if (setor[i] != (uint8_t)FYD_INST_BACKUP_MANIF_MAGIC[i]) return 0;
    if (ler32(setor + 8) != 1) return 0;
    if (setores) *setores = ler64(setor + 16);
    if (crc32) *crc32 = ler32(setor + 24);
    if (completo) *completo = ler32(setor + 12) != 0;
    if (alvo_vazio) *alvo_vazio = ler32(setor + 28) != 0;
    return 1;
}

/* ---------------- acesso aos discos ---------------- */
typedef struct {
    int presente;
    uint64_t setores;
    char modelo[48];
    char serial_num[28];
} FydInstDisco;

static uint8_t fyd_lote[128 * 512];
static uint8_t fyd_setor[512];
static uint8_t fyd_setor2[512];

static void identificar(int indice, FydInstDisco *d) {
    d->presente = 0; d->setores = 0; d->modelo[0] = 0; d->serial_num[0] = 0;
    if (!disco_selecionar(indice)) return;
    d->setores = obter_tamanho_disco();
    d->presente = d->setores > 0;
    if (d->presente) {
        static uint8_t id[512];
        if (identificar_disco(indice, id))
            fyd_instalador_parse_identify(id, d->modelo, sizeof(d->modelo),
                                          d->serial_num,
                                          sizeof(d->serial_num));
    }
}
static size_t app_disco(char *o, size_t m, size_t p, int indice,
                        const FydInstDisco *d) {
    p = app(o, m, p, indice ? "ATA slave" : "ATA master");
    if (!d->presente) return app(o, m, p, " (nao encontrado)");
    p = app(o, m, p, " ");
    p = appn(o, m, p, d->setores / 2048);
    p = app(o, m, p, " MiB");
    if (d->modelo[0]) { p = app(o, m, p, " | "); p = app(o, m, p, d->modelo); }
    if (d->serial_num[0]) {
        p = app(o, m, p, " | serial ");
        p = app(o, m, p, d->serial_num);
    }
    if (!d->modelo[0] && !d->serial_num[0])
        p = app(o, m, p, " | modelo/serial nao expostos pelo ATA");
    return p;
}
/* CRC32 de uma regiao; opcionalmente diz se e so zeros. 1 ok, 0 erro. */
static int crc_regiao(int disco, uint64_t base, uint64_t setores,
                      uint32_t *crc, int *so_zeros) {
    uint32_t c = 0;
    int zeros = 1;
    for (uint64_t feito = 0; feito < setores; ) {
        uint64_t n = setores - feito;
        if (n > 128) n = 128;
        disco_selecionar(disco);
        for (uint64_t i = 0; i < n; i++)
            if (!disco_ler_setor(base + feito + i, fyd_lote + i * 512))
                return 0;
        c = fyd_instalador_crc32(fyd_lote, (size_t)n * 512, c);
        if (zeros)
            for (uint64_t i = 0; i < n * 512; i++)
                if (fyd_lote[i]) { zeros = 0; break; }
        feito += n;
    }
    if (crc) *crc = c;
    if (so_zeros) *so_zeros = zeros;
    return 1;
}
/* Anda /fyd/seguranca/usuarios.fydb no FAT32 do alvo (so leitura).
   Retorna mascara: 1=fyd, 2=seguranca, 4=usuarios.fydb. */
static int conferir_estrutura(int disco, uint64_t fat_lba,
                              const uint8_t bpb[512],
                              uint32_t *tam_usuarios) {
    uint32_t spc, res, fats, spf, raiz;
    if (!fyd_instalador_fat32_bpb_ok(bpb, &spc, &res, &fats, &spf, &raiz))
        return 0;
    uint64_t dados = fat_lba + res + (uint64_t)fats * spf;
    const char *nomes[3] = { "fyd", "seguranca", "usuarios.fydb" };
    uint32_t cluster = raiz;
    int mascara = 0;
    for (int nivel = 0; nivel < 3; nivel++) {
        int achou = 0;
        uint32_t proximo = 0, tam = 0;
        for (int volta = 0; volta < 128 && cluster >= 2 &&
                            cluster < 0x0FFFFFF8u && !achou; volta++) {
            uint64_t lba = dados + (uint64_t)(cluster - 2) * spc;
            for (uint32_t s = 0; s < spc && !achou; s++) {
                disco_selecionar(disco);
                if (!disco_ler_setor(lba + s, fyd_setor)) return mascara;
                achou = fyd_instalador_dir_achar(fyd_setor, nomes[nivel],
                                                 &proximo, &tam, 0);
            }
            if (achou) break;
            uint64_t fat_setor = fat_lba + res + (cluster * 4ULL) / 512;
            disco_selecionar(disco);
            if (!disco_ler_setor(fat_setor, fyd_setor)) return mascara;
            cluster = ler32(fyd_setor + (cluster * 4) % 512) & 0x0FFFFFFFu;
        }
        if (!achou) return mascara;
        mascara |= 1 << nivel;
        if (nivel == 2 && tam_usuarios) *tam_usuarios = tam;
        cluster = proximo;
    }
    return mascara;
}


/* Disco ja tem o sistema? (MBR com ESP+FAT32 nos LBAs da imagem) */
static int disco_tem_sistema(int indice) {
    disco_selecionar(indice);
    if (!disco_ler_setor(0, fyd_setor2)) return 0;
    if (fyd_setor2[510] != 0x55 || fyd_setor2[511] != 0xAA) return 0;
    int esp = 0, fat = 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = fyd_setor2 + 446 + i * 16;
        if (e[4] == 0xEF && ler32(e + 8) == 32768) esp = 1;
        if ((e[4] == 0x0B || e[4] == 0x0C) && ler32(e + 8) == 40960)
            fat = 1;
    }
    return esp && fat;
}
/* Origem ISO: boot pelo CD, alvo e o disco ATA presente que ainda
   NAO tem o sistema. Disco com sistema nunca vira alvo da ISO
   (protege o principal quando a ISO esta anexada na VM). */
static int escolher_alvo_iso(int boot, const FydInstDisco *dboot,
                             const FydInstDisco *dalvo, int *alvo_out) {
    int outro = boot ^ 1;
    int candidato = -1;
    const FydInstDisco *dcand = 0;
    if (dboot->presente) { candidato = boot; dcand = dboot; }
    else if (dalvo->presente) { candidato = outro; dcand = dalvo; }
    if (candidato < 0 || dcand->setores < FYD_INST_SETORES_SISTEMA)
        return 0;
    if (disco_tem_sistema(candidato)) return 0;
    if (!fyd_iso_origem_presente()) return 0;
    *alvo_out = candidato;
    return 1;
}

/* ---------------- detectar (so leitura) ---------------- */
int fyd_instalador_detectar(char *saida, size_t tam) {
    if (!saida || !tam) return -1;
    int boot = (int)disco_obter_selecionado();
    if (boot != 0 && boot != 1) boot = 0;
    int outro = boot ^ 1;
    FydInstDisco dboot, dalvo;
    identificar(boot, &dboot);
    identificar(outro, &dalvo);
    int alvo = fyd_instalador_escolher_alvo(boot, dboot.presente,
                                            dboot.setores, dalvo.presente,
                                            dalvo.setores);
    int modo_iso = 0;
    if (alvo < 0 && escolher_alvo_iso(boot, &dboot, &dalvo, &alvo))
        modo_iso = 1;
    size_t p = 0;
    p = app(saida, tam, p, "INSTALADOR FYDELISTECHOS\n");
    if (modo_iso) {
        p = app(saida, tam, p,
                "Origem: ISO de boot (/BOOT/BOOT.IMG, nao sera apagada)\n"
                "Disco alvo: ");
        p = app_disco(saida, tam, p, alvo,
                      alvo == boot ? &dboot : &dalvo);
        p = app(saida, tam, p, "\n");
    } else {
        p = app(saida, tam, p, "Disco de boot (NAO sera apagado): ");
        p = app_disco(saida, tam, p, boot, &dboot);
        p = app(saida, tam, p, "\nDisco alvo: ");
        p = app_disco(saida, tam, p, outro, &dalvo);
        p = app(saida, tam, p, "\n");
    }
    if (alvo == -2) {
        p = app(saida, tam, p,
                "Disco de boot nao identificado ou menor que 64 MiB: "
                "o instalador nao apaga nada.\n");
        disco_selecionar(boot);
        return -2;
    }
    if (alvo == -3) {
        p = app(saida, tam, p,
                "Sem segundo disco o instalador nao apaga nada "
                "(protege o disco principal).\n"
                "Ligue um disco alvo de teste e rode instalar de novo.\n");
        disco_selecionar(boot);
        return -2;
    }
    if (alvo == -4) {
        p = app(saida, tam, p,
                "Alvo pequeno demais (minimo 64 MiB): nada sera apagado.\n");
        disco_selecionar(boot);
        return -2;
    }
    /* Plano de backup (pior caso: alvo com dados). Na ISO a origem
       e somente leitura: backup so no alvo, alem dos 64 MiB. */
    if (modo_iso && alvo == boot) dalvo = dboot;
    uint64_t origem_cap = 0;
    if (!modo_iso) {
        disco_selecionar(boot);
        if (disco_ler_setor(0, fyd_setor))
            origem_cap = fyd_instalador_mbr_capacidade_livre(
                fyd_setor, FYD_INST_SETORES_SISTEMA, dboot.setores);
    }
    FydInstBackupPlano plano;
    fyd_instalador_planejar_backup(origem_cap, dalvo.setores, 0, &plano);
    p = app(saida, tam, p,
            "RESUMO DO QUE SERA APAGADO: primeiros 64 MiB do disco alvo "
            "(setores 0 a 131071). O resto do alvo nao e tocado");
    if (plano.onde == FYD_INST_BACKUP_ALVO) {
        p = app(saida, tam, p,
                ", exceto a area de backup nos setores ");
        p = appn(saida, tam, p, plano.base_lba);
        p = app(saida, tam, p, " a ");
        p = appn(saida, tam, p, plano.base_lba + plano.setores);
    }
    p = app(saida, tam, p, ".\n");
    if (plano.onde == FYD_INST_BACKUP_NENHUM) {
        p = app(saida, tam, p,
                "BACKUP: sem espaco livre alem dos 64 MiB na origem e "
                "no alvo. Se o alvo tiver dados, a instalacao sera "
                "RECUSADA sem apagar nada (so prossegue se o alvo "
                "estiver vazio/zerado). Para backup use origem ou alvo "
                "com pelo menos +1 MiB livres (+64 MiB = backup "
                "completo).\n");
    } else {
        p = app(saida, tam, p, "BACKUP antes de apagar: ");
        p = app(saida, tam, p,
                plano.onde == FYD_INST_BACKUP_ORIGEM
                    ? "no disco de origem, setores "
                    : "no disco alvo, setores ");
        p = appn(saida, tam, p, plano.base_lba);
        p = app(saida, tam, p, " a ");
        p = appn(saida, tam, p, plano.base_lba + plano.setores);
        p = app(saida, tam, p, " (");
        p = appn(saida, tam, p, plano.setores / 2048);
        p = app(saida, tam, p, " MiB, ");
        p = app(saida, tam, p, plano.completo
                    ? "completo: tudo que sera sobrescrito"
                    : "so cabecalho/primeiros setores: NAO restaura "
                      "arquivos alem disso");
        p = app(saida, tam, p, "), com CRC32 verificado.\n");
        /* Backup anterior na area sera substituido: avisa antes. */
        disco_selecionar(plano.onde == FYD_INST_BACKUP_ORIGEM ? boot : alvo);
        if (disco_ler_setor(plano.base_lba, fyd_setor) &&
            fyd_instalador_backup_manifesto_ler(fyd_setor, 0, 0, 0, 0))
            p = app(saida, tam, p,
                    "ATENCAO: ja existe um backup nessa area; ele sera "
                    "substituido (so o ultimo backup e mantido).\n");
    }
    p = app(saida, tam, p, modo_iso
            ? "Sistema novo da ISO (admin criado no primeiro boot "
              "do disco instalado).\n"
            : "Admin/fydb atuais sao preservados (copia integral).\n");
    p = app(saida, tam, p,
            "Confira modelo/serial/tamanho do alvo acima. Para "
            "confirmar digite: instalar APAGAR\n");
    disco_selecionar(modo_iso ? alvo : boot);
    return 0;
}

/* ---------------- executar ---------------- */
int fyd_instalador_executar(const char *confirmacao, char *saida, size_t tam) {
    if (!saida || !tam) return -1;
    if (!fyd_instalador_confirmacao_ok(confirmacao)) {
        cp(saida, "Nada apagado. Confirmacao exige digitar: instalar APAGAR",
           tam);
        return -1;
    }
    int boot = (int)disco_obter_selecionado();
    if (boot != 0 && boot != 1) boot = 0;
    int outro = boot ^ 1;
    FydInstDisco dboot, dalvo;
    identificar(boot, &dboot);
    identificar(outro, &dalvo);
    int alvo = fyd_instalador_escolher_alvo(boot, dboot.presente,
                                            dboot.setores, dalvo.presente,
                                            dalvo.setores);
    int modo_iso = 0;
    if (alvo < 0 && escolher_alvo_iso(boot, &dboot, &dalvo, &alvo)) {
        modo_iso = 1;
        if (alvo == boot) dalvo = dboot;
        boot = alvo; /* selecao padrao passa a ser o alvo */
    }
    if (alvo == -2) {
        cp(saida, "Disco de boot nao identificado: nada apagado", tam);
        disco_selecionar(boot);
        return -2;
    }
    if (alvo == -3) {
        cp(saida, "Sem disco alvo: nada apagado (principal protegido)", tam);
        disco_selecionar(boot);
        return -3;
    }
    if (alvo == -4) {
        cp(saida, "Disco alvo menor que 64 MiB: nada apagado", tam);
        disco_selecionar(boot);
        return -4;
    }
    /* MBR da origem: layout conhecido + area livre p/ backup. */
    static uint8_t mbr_origem[512];
    disco_selecionar(boot);
    if (!(modo_iso ? fyd_iso_ler_setor512(0, mbr_origem)
                   : (int)disco_ler_setor(0, mbr_origem)) ||
        mbr_origem[510] != 0x55 || mbr_origem[511] != 0xAA) {
        cp(saida, "MBR do disco de boot nao reconhecido: nada apagado", tam);
        disco_selecionar(boot);
        return -2;
    }
    uint64_t origem_cap = modo_iso ? 0 :
        fyd_instalador_mbr_capacidade_livre(
            mbr_origem, FYD_INST_SETORES_SISTEMA, dboot.setores);
    FydInstBackupPlano plano;
    fyd_instalador_planejar_backup(origem_cap, dalvo.setores, 0, &plano);
    int disco_backup = plano.onde == FYD_INST_BACKUP_ORIGEM ? boot : alvo;

    audit_registrar(AUDIT_INSTALACAO, AUDIT_AVISO, "instalador",
                    "instalacao confirmada pelo dono no disco alvo");
    serial("INSTALADOR INICIO\n");

    /* 1) Varre o alvo (CRC + vazio?) gravando o backup ao mesmo
       tempo. Ainda nao apaga nada do alvo: so escreve na area de
       backup alem dos 64 MiB (origem ou alvo, conforme o plano). */
    uint32_t crc_alvo_antes = 0, crc_backup = 0;
    int alvo_vazio = 1;
    disco_flush_adiado = 1;
    for (uint64_t base = 0; base < FYD_INST_SETORES_SISTEMA; base += 128) {
        disco_selecionar(alvo);
        for (int i = 0; i < 128; i++) {
            if (!disco_ler_setor(base + (uint64_t)i, fyd_lote + i * 512)) {
                disco_flush_adiado = 0;
                disco_selecionar(boot);
                cp(saida, "Erro lendo disco alvo no backup: nada apagado",
                   tam);
                serial("INSTALADOR ERRO BACKUP LEITURA\n");
                return -9;
            }
        }
        crc_alvo_antes = fyd_instalador_crc32(fyd_lote, sizeof(fyd_lote),
                                              crc_alvo_antes);
        if (alvo_vazio)
            for (size_t i = 0; i < sizeof(fyd_lote); i++)
                if (fyd_lote[i]) { alvo_vazio = 0; break; }
        if (plano.onde != FYD_INST_BACKUP_NENHUM && base < plano.setores) {
            crc_backup = fyd_instalador_crc32(fyd_lote, sizeof(fyd_lote),
                                              crc_backup);
            disco_selecionar(disco_backup);
            for (int i = 0; i < 128; i++) {
                if (!disco_escrever_setor(plano.base_lba + 1 + base +
                                              (uint64_t)i,
                                          fyd_lote + i * 512)) {
                    disco_flush_adiado = 0;
                    disco_selecionar(boot);
                    cp(saida, "Erro gravando backup: nada apagado no alvo",
                       tam);
                    serial("INSTALADOR ERRO BACKUP ESCRITA\n");
                    return -9;
                }
            }
        }
        if ((base & 0x3FFF) == 0) serial("INSTALADOR BACKUP\n");
    }
    disco_flush_adiado = 0;

    if (plano.onde == FYD_INST_BACKUP_NENHUM && !alvo_vazio) {
        size_t p = 0;
        p = app(saida, tam, p,
                "RECUSADO: o alvo tem dados e nao ha espaco para backup "
                "(origem e alvo sem area livre alem dos 64 MiB). "
                "NADA foi apagado.\nUse um disco de origem ou alvo com "
                "pelo menos +1 MiB livres (+64 MiB para backup "
                "completo), ou apague o alvo antes por sua conta.\n"
                "CRC32 dos 64 MiB do alvo: ");
        p = apphex32(saida, tam, p, crc_alvo_antes);
        disco_selecionar(boot);
        serial("INSTALADOR ERRO BACKUP SEM ESPACO\n");
        return -8;
    }
    if (plano.onde == FYD_INST_BACKUP_NENHUM) { /* vazio: registro basta */
        plano.onde = FYD_INST_BACKUP_VAZIO;
        plano.setores = FYD_INST_SETORES_SISTEMA;
        plano.completo = 1;
        crc_backup = crc_alvo_antes;
    } else {
        /* 2) Verifica o backup relendo a area gravada. */
        disco_selecionar(disco_backup);
        flush_disco();
        uint32_t crc_releitura = 0;
        if (!crc_regiao(disco_backup, plano.base_lba + 1, plano.setores,
                        &crc_releitura, 0) ||
            crc_releitura != crc_backup) {
            cp(saida, "Backup nao verificou (CRC32): nada apagado no alvo",
               tam);
            disco_selecionar(boot);
            serial("INSTALADOR ERRO BACKUP CRC\n");
            return -9;
        }
        /* Manifesto por ultimo: so existe backup valido com ele. */
        fyd_instalador_backup_manifesto(
            fyd_setor, plano.setores, crc_backup,
            plano.completo || alvo_vazio, alvo_vazio, dalvo.setores,
            dalvo.modelo, dalvo.serial_num);
        disco_selecionar(disco_backup);
        if (!disco_escrever_setor(plano.base_lba, fyd_setor)) {
            cp(saida, "Erro gravando manifesto do backup: nada apagado",
               tam);
            disco_selecionar(boot);
            serial("INSTALADOR ERRO BACKUP MANIFESTO\n");
            return -9;
        }
        disco_selecionar(disco_backup);
        flush_disco();
        uint64_t man_setores = 0;
        uint32_t man_crc = 0;
        disco_selecionar(disco_backup);
        if (!disco_ler_setor(plano.base_lba, fyd_setor2) ||
            !fyd_instalador_backup_manifesto_ler(fyd_setor2, &man_setores,
                                                 &man_crc, 0, 0) ||
            man_setores != plano.setores || man_crc != crc_backup) {
            cp(saida, "Manifesto do backup nao verificou: nada apagado",
               tam);
            disco_selecionar(boot);
            serial("INSTALADOR ERRO BACKUP MANIFESTO\n");
            return -9;
        }
    }
    serial("INSTALADOR BACKUP OK\n");
    audit_registrar(AUDIT_INSTALACAO, AUDIT_INFO, "instalador",
                    "backup do alvo gravado e verificado (CRC32)");

    /* 3) Copia o sistema (64 MiB) com CRC32 da origem. */
    uint32_t crc_origem = 0;
    disco_flush_adiado = 1;
    for (uint64_t base = 0; base < FYD_INST_SETORES_SISTEMA; base += 128) {
        disco_selecionar(boot);
        for (int i = 0; i < 128; i++) {
            int leu = modo_iso
                ? fyd_iso_ler_setor512(base + (uint64_t)i,
                                       fyd_lote + i * 512)
                : (int)disco_ler_setor(base + (uint64_t)i,
                                       fyd_lote + i * 512);
            if (!leu) {
                disco_flush_adiado = 0;
                disco_selecionar(boot);
                cp(saida, modo_iso ? "Erro lendo a ISO: instalacao "
                                   : "Erro lendo disco de boot: instalacao "
                          "interrompida (backup preservado)", tam);
                serial("INSTALADOR ERRO LEITURA\n");
                return -5;
            }
        }
        crc_origem = fyd_instalador_crc32(fyd_lote, sizeof(fyd_lote),
                                          crc_origem);
        disco_selecionar(alvo);
        for (int i = 0; i < 128; i++) {
            if (!disco_escrever_setor(base + (uint64_t)i,
                                      fyd_lote + i * 512)) {
                disco_flush_adiado = 0;
                disco_selecionar(boot);
                cp(saida, "Erro escrevendo disco alvo: instalacao "
                          "interrompida (backup preservado)", tam);
                serial("INSTALADOR ERRO ESCRITA\n");
                return -6;
            }
        }
        if ((base & 0x3FFF) == 0) serial("INSTALADOR COPIANDO\n");
    }
    disco_flush_adiado = 0;
    disco_selecionar(alvo);
    flush_disco();

    /* 4) Verificacao pos-instalacao (so leitura no alvo). */
    disco_selecionar(alvo);
    int mbr_ok = disco_ler_setor(0, fyd_setor) &&
                 fyd_setor[510] == 0x55 && fyd_setor[511] == 0xAA;
    int tabela_ok = mbr_ok;
    if (tabela_ok)
        for (int i = 446; i < 512; i++)
            if (fyd_setor[i] != mbr_origem[i]) tabela_ok = 0;
    uint64_t fat_lba = 0, fat_setores = 0;
    int tem_fat = fyd_instalador_mbr_particao_fat32(mbr_origem, &fat_lba,
                                                    &fat_setores);
    int fat_ok = 0, estrutura = 0;
    uint32_t tam_usuarios = 0;
    if (tem_fat) {
        disco_selecionar(alvo);
        if (disco_ler_setor(fat_lba, fyd_setor) &&
            fyd_instalador_fat32_bpb_ok(fyd_setor, 0, 0, 0, 0, 0)) {
            fat_ok = 1;
            estrutura = conferir_estrutura(alvo, fat_lba, fyd_setor,
                                           &tam_usuarios);
        }
    }
    uint32_t crc_alvo_depois = 0;
    int crc_ok = crc_regiao(alvo, 0, FYD_INST_SETORES_SISTEMA,
                            &crc_alvo_depois, 0) &&
                 crc_alvo_depois == crc_origem;
    disco_selecionar(boot);

    size_t p = 0;
    p = app(saida, tam, p, "RELATORIO DA INSTALACAO\nAlvo: ");
    p = app_disco(saida, tam, p, alvo, &dalvo);
    p = app(saida, tam, p, "\nBackup: ");
    if (plano.onde == FYD_INST_BACKUP_VAZIO) {
        p = app(saida, tam, p,
                "alvo estava vazio (so zeros); registro com CRC32 ");
        p = apphex32(saida, tam, p, crc_backup);
        p = app(saida, tam, p, " (voltar = zerar os 64 MiB)\n");
    } else {
        p = app(saida, tam, p,
                plano.onde == FYD_INST_BACKUP_ORIGEM
                    ? "disco de origem, setores "
                    : "disco alvo, setores ");
        p = appn(saida, tam, p, plano.base_lba);
        p = app(saida, tam, p, " a ");
        p = appn(saida, tam, p, plano.base_lba + plano.setores);
        p = app(saida, tam, p, " (manifesto + ");
        p = appn(saida, tam, p, plano.setores / 2048);
        p = app(saida, tam, p, " MiB, ");
        p = app(saida, tam, p,
                (plano.completo || alvo_vazio)
                    ? "completo" : "so cabecalho/primeiros setores");
        p = app(saida, tam, p, "), CRC32 ");
        p = apphex32(saida, tam, p, crc_backup);
        p = app(saida, tam, p, " verificado\n");
    }
    p = app(saida, tam, p, "Verificacao pos-instalacao:\n");
    p = app(saida, tam, p, mbr_ok && tabela_ok
                ? "  [OK] boot sector 0x55AA + tabela de particoes igual "
                  "a origem\n"
                : "  [FALHA] boot sector/tabela de particoes\n");
    p = app(saida, tam, p, fat_ok
                ? "  [OK] particao FAT32 (assinatura/BPB)\n"
                : "  [FALHA] particao FAT32 nao conferiu\n");
    p = app(saida, tam, p, "  pastas: /fyd ");
    p = app(saida, tam, p, (estrutura & 1) ? "OK" : "nao localizada");
    p = app(saida, tam, p, ", /fyd/seguranca ");
    p = app(saida, tam, p, (estrutura & 2) ? "OK" : "nao localizada");
    p = app(saida, tam, p, ", usuarios.fydb ");
    if (estrutura & 4) {
        p = app(saida, tam, p, "OK (");
        p = appn(saida, tam, p, tam_usuarios);
        p = app(saida, tam, p, " bytes)");
    } else {
        p = app(saida, tam, p,
                "nao localizado (admin ainda nao criado?)");
    }
    p = app(saida, tam, p, "\n  CRC32 do sistema instalado: ");
    p = apphex32(saida, tam, p, crc_alvo_depois);
    p = app(saida, tam, p, crc_ok
                ? (modo_iso ? " == origem (copia integral da ISO)\n"
                            : " == origem (admin/fydb preservados, "
                              "copia integral)\n")
                : " != origem [FALHA]\n");

    if (!mbr_ok || !tabela_ok) {
        p = app(saida, tam, p,
                "Copia feita mas MBR do alvo nao conferiu. Nao ligue "
                "pelo alvo; backup acima permite voltar.\n");
        serial("INSTALADOR ERRO MBR\n");
        return -7;
    }
    if (!fat_ok || !crc_ok) {
        p = app(saida, tam, p,
                "Verificacao falhou: nao confie no disco instalado. "
                "Backup acima permite voltar (INSTALADOR.md).\n");
        serial("INSTALADOR ERRO VERIFICACAO\n");
        return -10;
    }
    audit_registrar(AUDIT_INSTALACAO, AUDIT_INFO, "instalador",
                    "sistema instalado no disco alvo com admin/fydb");
    serial("INSTALADOR VERIFICACAO OK\n");
    serial("INSTALADOR OK\n");
    p = app(saida, tam, p,
            "Instalado e verificado no disco alvo.\n"
            "Desligue, tire o disco de boot e ligue pelo disco "
            "instalado. Guarde este relatorio (CRC32 do backup).");
    (void)ln;
    return 0;
}
