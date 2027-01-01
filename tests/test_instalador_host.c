/* Instalador: logica pura + instalacao completa em discos falsos
   (host, sem QEMU). Autor: Adiel Santos Fontes (fyd_).
   Compilar e rodar:
     gcc -O2 -Wall -Wextra -DFYD_INSTALADOR_HOST_TEST -Iinclude \
         tests/test_instalador_host.c src/core/fyd_instalador.c \
         -o /tmp/test_instalador_host && /tmp/test_instalador_host */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "core/fyd_instalador.h"
#include "security/fyd_audit.h"

static int falhas = 0;
static void ok(const char *nome, int cond) {
    printf("%s %s\n", cond ? "OK " : "FALHA ", nome);
    if (!cond) falhas++;
}

/* ---------- discos falsos (stubs do driver ATA) ---------- */
typedef struct { uint8_t *dados; uint64_t setores; int presente; } Fake;
static Fake fyd_fake[2];
static int fyd_selecionado = 0;
volatile uint8_t disco_flush_adiado = 0;

uint64_t disco_selecionar(int indice) {
    fyd_selecionado = indice & 1;
    return fyd_fake[fyd_selecionado].presente ? 1 : 0;
}
uint64_t disco_obter_selecionado(void) { return (uint64_t)fyd_selecionado; }
uint64_t obter_tamanho_disco(void) {
    return fyd_fake[fyd_selecionado].presente
               ? fyd_fake[fyd_selecionado].setores : 0;
}
uint64_t disco_ler_setor(uint64_t lba, void *buf) {
    Fake *d = &fyd_fake[fyd_selecionado];
    if (!d->presente || lba >= d->setores) return 0;
    memcpy(buf, d->dados + lba * 512, 512);
    return 1;
}
uint64_t disco_escrever_setor(uint64_t lba, const void *buf) {
    Fake *d = &fyd_fake[fyd_selecionado];
    if (!d->presente || lba >= d->setores) return 0;
    memcpy(d->dados + lba * 512, buf, 512);
    return 1;
}
uint64_t flush_disco(void) { return 1; }
void audit_registrar(Audit_TipoEvento t, Audit_Nivel n,
                     const char *c, const char *m) {
    (void)t; (void)n; (void)c; (void)m;
}
static void por_identify(uint8_t *id, int palavra, const char *texto) {
    for (int i = 0; texto[i] && texto[i + 1]; i += 2) {
        id[(palavra + i / 2) * 2 + 1] = (uint8_t)texto[i];     /* alto */
        id[(palavra + i / 2) * 2] = (uint8_t)texto[i + 1];     /* baixo */
    }
}
uint64_t identificar_disco(int indice, void *buf512) {
    if (!fyd_fake[indice & 1].presente) return 0;
    uint8_t *id = buf512;
    memset(id, ' ', 512);
    if (indice == 0) {
        por_identify(id, 27, "DISCO ORIGEM TESTE      ");
        por_identify(id, 10, "FYD-ORIGEM-001    ");
    } else {
        por_identify(id, 27, "DISCO ALVO TESTE        ");
        por_identify(id, 10, "FYD-ALVO-002      ");
    }
    return 1;
}

/* ---------- montagem dos discos falsos ---------- */
static void liberar(void) {
    for (int i = 0; i < 2; i++) {
        free(fyd_fake[i].dados);
        fyd_fake[i].dados = NULL; fyd_fake[i].setores = 0;
        fyd_fake[i].presente = 0;
    }
    fyd_selecionado = 0;
}
static void criar(int indice, uint64_t setores, uint8_t semente) {
    fyd_fake[indice].dados = calloc((size_t)setores, 512);
    fyd_fake[indice].setores = setores;
    fyd_fake[indice].presente = 1;
    if (!semente) return; /* zeros */
    for (uint64_t lba = 0; lba < setores; lba++) {
        uint8_t *s = fyd_fake[indice].dados + lba * 512;
        memset(s, (int)((lba * 7 + semente) & 0xFF), 512);
        memcpy(s, &lba, 8);
        s[8] = semente;
    }
}
static void entrada_mbr(uint8_t *mbr, int i, uint8_t tipo,
                        uint32_t lba, uint32_t setores) {
    uint8_t *e = mbr + 446 + i * 16;
    memset(e, 0, 16);
    e[4] = tipo;
    memcpy(e + 8, &lba, 4);
    memcpy(e + 12, &setores, 4);
}
static void entrada_dir(uint8_t *setor, int i, const char *nome11,
                        uint8_t attr, uint32_t cluster, uint32_t tam) {
    uint8_t *e = setor + i * 32;
    memset(e, 0, 32);
    memcpy(e, nome11, 11);
    e[11] = attr;
    e[20] = (uint8_t)(cluster >> 16); e[21] = (uint8_t)(cluster >> 24);
    e[26] = (uint8_t)cluster;         e[27] = (uint8_t)(cluster >> 8);
    memcpy(e + 28, &tam, 4);
}
static void entrada_lfn(uint8_t *setor, int i, const char *nome) {
    uint8_t *e = setor + i * 32;
    static const uint8_t pos[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
    memset(e, 0xFF, 32);
    e[0] = 0x41; e[11] = 0x0F; e[12] = 0; e[13] = 0x5A;
    e[26] = e[27] = 0;
    for (int k = 0; k < 13; k++) {
        uint16_t ch = nome[k] ? (uint8_t)nome[k] : 0;
        e[pos[k]] = (uint8_t)ch; e[pos[k] + 1] = (uint8_t)(ch >> 8);
        if (!nome[k]) break;
    }
}
/* Origem valida: MBR (ESP+FAT32), BPB e /fyd/seguranca/usuarios.fydb */
static void montar_origem(uint64_t setores) {
    criar(0, setores, 0xA0);
    uint8_t *d = fyd_fake[0].dados;
    uint8_t *mbr = d;
    memset(mbr + 446, 0, 64);
    entrada_mbr(mbr, 0, 0xEF, 32768, 8192);
    entrada_mbr(mbr, 1, 0x0C, 40960, 90112);
    mbr[510] = 0x55; mbr[511] = 0xAA;
    uint8_t *bpb = d + 40960ULL * 512;
    memset(bpb, 0, 512);
    bpb[11] = 0; bpb[12] = 2;          /* 512 bytes/setor */
    bpb[13] = 8;                       /* setores/cluster */
    bpb[14] = 32; bpb[15] = 0;         /* reservados */
    bpb[16] = 2;                       /* FATs */
    uint32_t spf = 100, raiz = 2;
    memcpy(bpb + 36, &spf, 4);
    memcpy(bpb + 44, &raiz, 4);
    memcpy(bpb + 82, "FAT32   ", 8);
    bpb[510] = 0x55; bpb[511] = 0xAA;
    uint64_t dados = 40960 + 32 + 2 * 100;      /* cluster 2 = raiz */
    uint8_t *raiz_dir = d + dados * 512;
    memset(raiz_dir, 0, 512);
    entrada_dir(raiz_dir, 0, "FYD        ", 0x10, 3, 0);
    uint8_t *fyd_dir = d + (dados + 8) * 512;   /* cluster 3 */
    memset(fyd_dir, 0, 512);
    /* fs.asm trunca em 8.3 sem LFN: seguranca -> SEGURANC */
    entrada_dir(fyd_dir, 0, "SEGURANC   ", 0x10, 4, 0);
    uint8_t *seg_dir = d + (dados + 16) * 512;  /* cluster 4 */
    memset(seg_dir, 0, 512);
    entrada_dir(seg_dir, 0, "USUARIOSFYD", 0x20, 5, 12345);
}
static uint32_t crc_buffer(const uint8_t *p, uint64_t setores) {
    return fyd_instalador_crc32(p, (size_t)setores * 512, 0);
}

int main(void) {
    char saida[4096];
    FydInstBackupPlano plano;

    /* ---- logica pura ---- */
    ok("confirmacao APAGAR exata",
       fyd_instalador_confirmacao_ok("APAGAR") &&
       !fyd_instalador_confirmacao_ok("apagar") &&
       !fyd_instalador_confirmacao_ok("APAGAR ") &&
       !fyd_instalador_confirmacao_ok(NULL));
    ok("alvo e o outro disco, nunca o boot",
       fyd_instalador_escolher_alvo(0, 1, 131072, 1, 131072) == 1 &&
       fyd_instalador_escolher_alvo(1, 1, 131072, 1, 131072) == 0);
    ok("travas: sem alvo / alvo pequeno / boot invalido",
       fyd_instalador_escolher_alvo(0, 1, 131072, 0, 0) == -3 &&
       fyd_instalador_escolher_alvo(0, 1, 131072, 1, 1000) == -4 &&
       fyd_instalador_escolher_alvo(0, 0, 0, 1, 131072) == -2 &&
       fyd_instalador_escolher_alvo(0, 1, 1000, 1, 131072) == -2);
    fyd_instalador_planejar_backup(131073, 131072, 0, &plano);
    ok("backup completo na origem",
       plano.onde == FYD_INST_BACKUP_ORIGEM && plano.completo &&
       plano.setores == 131072 && plano.base_lba == 131072);
    fyd_instalador_planejar_backup(0, 262145, 0, &plano);
    ok("backup completo no alvo quando origem nao tem area",
       plano.onde == FYD_INST_BACKUP_ALVO && plano.completo);
    fyd_instalador_planejar_backup(2049, 131072, 0, &plano);
    ok("backup minimo cabecalho 1 MiB",
       plano.onde == FYD_INST_BACKUP_ORIGEM && !plano.completo &&
       plano.setores == 2048);
    fyd_instalador_planejar_backup(1000, 131072 + 1000, 0, &plano);
    ok("sem espaco minimo = NENHUM (recusa)",
       plano.onde == FYD_INST_BACKUP_NENHUM);
    fyd_instalador_planejar_backup(0, 131072, 1, &plano);
    ok("alvo vazio dispensa area de backup",
       plano.onde == FYD_INST_BACKUP_VAZIO && plano.completo);
    fyd_instalador_planejar_backup(3001, 131072, 0, &plano);
    ok("backup arredonda p/ lote de 128 setores",
       plano.setores == 2944);
    ok("crc32 conhecido e incremental",
       fyd_instalador_crc32("123456789", 9, 0) == 0xCBF43926u &&
       fyd_instalador_crc32("56789", 5,
           fyd_instalador_crc32("1234", 4, 0)) == 0xCBF43926u);
    {
        uint8_t id[512]; char modelo[48], serial_num[28];
        memset(id, ' ', sizeof(id));
        por_identify(id, 27, "QEMU HARDDISK           ");
        por_identify(id, 10, "QM00001           ");
        fyd_instalador_parse_identify(id, modelo, sizeof(modelo),
                                      serial_num, sizeof(serial_num));
        ok("identify modelo/serial",
           strcmp(modelo, "QEMU HARDDISK") == 0 &&
           strcmp(serial_num, "QM00001") == 0);
        memset(id, ' ', sizeof(id));
        fyd_instalador_parse_identify(id, modelo, sizeof(modelo),
                                      serial_num, sizeof(serial_num));
        ok("identify vazio = nao exposto", !modelo[0] && !serial_num[0]);
    }
    {
        uint8_t mbr[512]; uint64_t lba = 0, tam = 0;
        memset(mbr, 0, sizeof(mbr));
        entrada_mbr(mbr, 0, 0xEF, 32768, 8192);
        entrada_mbr(mbr, 1, 0x0C, 40960, 90112);
        mbr[510] = 0x55; mbr[511] = 0xAA;
        ok("mbr capacidade livre apos imagem",
           fyd_instalador_mbr_capacidade_livre(mbr, 131072, 262145) ==
               131073);
        ok("mbr particao fat32 localizada",
           fyd_instalador_mbr_particao_fat32(mbr, &lba, &tam) &&
           lba == 40960 && tam == 90112);
        entrada_mbr(mbr, 2, 0x83, 200000, 1000);
        ok("mbr capacidade para antes da proxima particao",
           fyd_instalador_mbr_capacidade_livre(mbr, 131072, 262145) ==
               200000 - 131072);
        entrada_mbr(mbr, 2, 0x83, 100000, 100000);
        ok("mbr base ocupada = sem area",
           fyd_instalador_mbr_capacidade_livre(mbr, 131072, 262145) == 0);
        entrada_mbr(mbr, 2, 0xEE, 1, 262144);
        ok("mbr GPT protetivo = sem area (nao adivinha)",
           fyd_instalador_mbr_capacidade_livre(mbr, 131072, 262145) == 0);
    }
    {
        uint8_t setor[512]; uint32_t cluster = 0, tam = 0; uint8_t attr = 0;
        memset(setor, 0, sizeof(setor));
        entrada_dir(setor, 0, "FYD        ", 0x10, 3, 0);
        entrada_lfn(setor, 1, "usuarios.fydb");
        entrada_dir(setor, 2, "USUARI~1FYD", 0x20, 5, 12345);
        ok("dir achar 8.3 e LFN",
           fyd_instalador_dir_achar(setor, "fyd", &cluster, &tam, &attr) &&
           cluster == 3 && attr == 0x10 &&
           fyd_instalador_dir_achar(setor, "usuarios.fydb", &cluster,
                                    &tam, &attr) &&
           cluster == 5 && tam == 12345 &&
           !fyd_instalador_dir_achar(setor, "naoexiste", 0, 0, 0));
        setor[0] = 0xE5;
        ok("dir ignora apagado",
           !fyd_instalador_dir_achar(setor, "fyd", 0, 0, 0));
    }
    {
        uint8_t man[512]; uint64_t setores = 0; uint32_t crc = 0;
        int completo = 0, vazio = 0;
        fyd_instalador_backup_manifesto(man, 2048, 0xDEADBEEF, 0, 0,
                                        999999, "MODELO X", "SER123");
        ok("manifesto roundtrip",
           fyd_instalador_backup_manifesto_ler(man, &setores, &crc,
                                               &completo, &vazio) &&
           setores == 2048 && crc == 0xDEADBEEF && !completo && !vazio &&
           strcmp((char *)man + 40, "MODELO X") == 0 &&
           strcmp((char *)man + 88, "SER123") == 0);
        man[0] = 'X';
        ok("manifesto magic invalido recusado",
           !fyd_instalador_backup_manifesto_ler(man, 0, 0, 0, 0));
    }

    /* ---- E2E: backup completo na origem ---- */
    montar_origem(131072 + 131073);
    criar(1, 131072, 0x50);
    uint32_t crc_alvo_original = crc_buffer(fyd_fake[1].dados, 131072);
    uint32_t crc_origem_imagem = crc_buffer(fyd_fake[0].dados, 131072);
    ok("detectar mostra modelo/serial/resumo/backup",
       fyd_instalador_detectar(saida, sizeof(saida)) == 0 &&
       strstr(saida, "DISCO ALVO TESTE") &&
       strstr(saida, "FYD-ALVO-002") &&
       strstr(saida, "RESUMO DO QUE SERA APAGADO") &&
       strstr(saida, "BACKUP antes de apagar") &&
       strstr(saida, "completo") &&
       strstr(saida, "instalar APAGAR"));
    ok("executar com backup completo na origem",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == 0);
    printf("--- relatorio (backup completo) ---\n%s\n---\n", saida);
    ok("alvo instalado == imagem da origem",
       crc_buffer(fyd_fake[1].dados, 131072) == crc_origem_imagem);
    ok("imagem da origem intacta",
       crc_buffer(fyd_fake[0].dados, 131072) == crc_origem_imagem);
    {
        uint64_t setores = 0; uint32_t crc = 0; int completo = 0, vazio = 0;
        const uint8_t *man = fyd_fake[0].dados + 131072ULL * 512;
        ok("backup na origem: manifesto + dados == alvo original",
           fyd_instalador_backup_manifesto_ler(man, &setores, &crc,
                                               &completo, &vazio) &&
           setores == 131072 && completo && !vazio &&
           crc == crc_alvo_original &&
           crc_buffer(man + 512, 131072) == crc_alvo_original);
    }
    ok("relatorio pos-instalacao completo",
       strstr(saida, "RELATORIO DA INSTALACAO") &&
       strstr(saida, "usuarios.fydb OK (12345 bytes)") &&
       strstr(saida, "admin/fydb preservados") &&
       strstr(saida, "Instalado e verificado"));
    liberar();

    /* ---- E2E: sem espaco + alvo com dados = recusa, nada apaga ---- */
    montar_origem(131072);
    criar(1, 131072, 0x50);
    crc_alvo_original = crc_buffer(fyd_fake[1].dados, 131072);
    ok("sem espaco p/ backup recusa sem apagar",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == -8 &&
       strstr(saida, "RECUSADO") && strstr(saida, "NADA foi apagado") &&
       crc_buffer(fyd_fake[1].dados, 131072) == crc_alvo_original);
    liberar();

    /* ---- E2E: alvo vazio 64+64 MiB (cenario do teste QEMU) ---- */
    montar_origem(131072);
    criar(1, 131072, 0);
    crc_origem_imagem = crc_buffer(fyd_fake[0].dados, 131072);
    ok("alvo vazio instala sem area de backup",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == 0 &&
       strstr(saida, "alvo estava vazio") &&
       crc_buffer(fyd_fake[1].dados, 131072) == crc_origem_imagem);
    liberar();

    /* ---- E2E: backup completo no proprio alvo ---- */
    montar_origem(131072);
    criar(1, 131072 + 131073, 0x50);
    crc_alvo_original = crc_buffer(fyd_fake[1].dados, 131072);
    crc_origem_imagem = crc_buffer(fyd_fake[0].dados, 131072);
    ok("backup completo no alvo alem dos 64 MiB",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == 0 &&
       crc_buffer(fyd_fake[1].dados, 131072) == crc_origem_imagem &&
       crc_buffer(fyd_fake[1].dados + 131073ULL * 512, 131072) ==
           crc_alvo_original);
    liberar();

    /* ---- E2E: backup so cabecalho ---- */
    montar_origem(131072 + 2049);
    criar(1, 131072, 0x50);
    {
        uint32_t crc_cabeca = crc_buffer(fyd_fake[1].dados, 2048);
        ok("backup cabecalho 1 MiB verificado",
           fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == 0 &&
           strstr(saida, "so cabecalho") &&
           crc_buffer(fyd_fake[0].dados + 131073ULL * 512, 2048) ==
               crc_cabeca);
    }
    liberar();

    /* ---- travas E2E ---- */
    montar_origem(262145);
    criar(1, 131072, 0x50);
    crc_alvo_original = crc_buffer(fyd_fake[1].dados, 131072);
    ok("confirmacao errada nao apaga",
       fyd_instalador_executar("sim", saida, sizeof(saida)) == -1 &&
       crc_buffer(fyd_fake[1].dados, 131072) == crc_alvo_original);
    fyd_fake[1].presente = 0;
    ok("sem alvo nao apaga (principal protegido)",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == -3 &&
       fyd_instalador_detectar(saida, sizeof(saida)) == -2 &&
       strstr(saida, "protege o disco principal"));
    liberar();
    montar_origem(262145);
    criar(1, 1000, 0x50);
    ok("alvo pequeno nao apaga",
       fyd_instalador_executar("APAGAR", saida, sizeof(saida)) == -4);
    liberar();

    printf("RESULTADO instalador-host: %s (%d falha)\n",
           falhas ? "FALHA" : "OK", falhas);
    return falhas ? 1 : 0;
}
