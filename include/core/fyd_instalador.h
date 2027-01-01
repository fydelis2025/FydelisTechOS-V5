/* Instalador guiado do FydelisTechOS (fyd_): detecta discos ATA,
   nunca instala no disco de boot/principal por padrao e so apaga o
   disco alvo apos confirmacao explicita digitada (APAGAR).

   Backup antes de apagar: antes de escrever no alvo, os setores que
   serao sobrescritos sao copiados para uma area de backup (disco de
   origem alem da imagem do sistema, ou disco alvo alem da regiao
   instalada), com manifesto + CRC32 verificados por releitura.
   Backup completo = todos os 64 MiB sobrescritos; minimo aceito =
   cabecalho (MBR/tabela de particao/GPT + primeiros setores, 1 MiB).
   Se nao couber nem o minimo e o alvo nao estiver vazio (zeros),
   o instalador recusa e NAO apaga nada. Ver INSTALADOR.md.

   Autor: Adiel Santos Fontes. */
#ifndef FYD_INSTALADOR_H
#define FYD_INSTALADOR_H
#include <stddef.h>
#include <stdint.h>

/* Imagem do sistema copiada: 64 MiB (Makefile, fydelterm.img). */
#define FYD_INST_SETORES_SISTEMA        131072ULL
/* Backup minimo: MBR/GPT (33 setores) + boot + primeiros setores. */
#define FYD_INST_BACKUP_MIN_SETORES     2048ULL
/* Driver ATA atual endereca LBA28: ultimo setor enderecavel. */
#define FYD_INST_LBA28_MAX              0x0FFFFFFFULL
/* Manifesto do backup ocupa 1 setor antes dos dados salvos. */
#define FYD_INST_BACKUP_MANIF_MAGIC     "FYDBKP01"

typedef enum {
    FYD_INST_BACKUP_NENHUM = 0, /* sem espaco: recusa se alvo tem dados */
    FYD_INST_BACKUP_ORIGEM = 1, /* area alem da imagem, no disco de boot */
    FYD_INST_BACKUP_ALVO   = 2, /* area alem dos 64 MiB, no disco alvo   */
    FYD_INST_BACKUP_VAZIO  = 3  /* alvo so tinha zeros: registro + CRC   */
} FydInstBackupOnde;

typedef struct {
    FydInstBackupOnde onde;
    uint64_t base_lba;   /* setor do manifesto; dados comecam em +1   */
    uint64_t setores;    /* setores de dados salvos (sem o manifesto) */
    int      completo;   /* 1 = todos os setores sobrescritos salvos  */
} FydInstBackupPlano;

/* API usada pelo terminal (commands.asm). Saida em texto, tam >= 1.
   detectar: 0 = alvo pronto; -2 = sem alvo apto (nada e apagado).
   executar: 0 = instalado e verificado;
     -1 confirmacao diferente de APAGAR   -2 boot nao identificado
     -3 sem disco alvo                    -4 alvo menor que 64 MiB
     -5 erro de leitura da origem         -6 erro de escrita no alvo
     -7 MBR do alvo nao conferiu          -8 sem espaco p/ backup
     -9 backup falhou/nao verificou       -10 verificacao pos falhou
   Em -5/-6/-7/-10 a copia pode estar parcial: o backup (quando
   gravado) continua onde o relatorio indica. */
int fyd_instalador_detectar(char *saida, size_t tam);
int fyd_instalador_executar(const char *confirmacao, char *saida, size_t tam);

/* ---- Logica pura (testavel no host: tests/test_instalador_host.c) ---- */

/* Confirmacao digitada exata. */
int fyd_instalador_confirmacao_ok(const char *confirmacao);

/* Trava de selecao: alvo e sempre o OUTRO disco (nunca o de boot).
   Retorna o indice do alvo (0/1) ou -2/-3/-4 como acima. */
int fyd_instalador_escolher_alvo(int boot, int boot_presente,
                                uint64_t boot_setores, int outro_presente,
                                uint64_t outro_setores);

/* Plano de backup. origem_capacidade = setores livres na origem a
   partir de FYD_INST_SETORES_SISTEMA (0 se particao/GPT ocupa).
   alvo_vazio so e conhecido apos varrer o alvo (executar); em
   detectar passe 0 (pior caso). Retorna 0 e preenche *plano;
   plano->onde == NENHUM significa recusar se o alvo tiver dados. */
int fyd_instalador_planejar_backup(uint64_t origem_capacidade,
                                   uint64_t alvo_setores, int alvo_vazio,
                                   FydInstBackupPlano *plano);

/* CRC32 (IEEE, o mesmo de zip/PNG), incremental: comece com 0. */
uint32_t fyd_instalador_crc32(const void *dados, size_t tam, uint32_t crc);

/* Modelo/serial do bloco ATA IDENTIFY (512 bytes), ja sem espacos
   sobrando. String vazia = disco nao expoe. */
void fyd_instalador_parse_identify(const uint8_t identify[512],
                                   char *modelo, size_t tam_modelo,
                                   char *serial, size_t tam_serial);

/* Setores livres a partir de `base` sem invadir particao do MBR.
   GPT protetivo (0xEE) ou MBR invalido retornam 0 (nao arrisca). */
uint64_t fyd_instalador_mbr_capacidade_livre(const uint8_t mbr[512],
                                             uint64_t base,
                                             uint64_t total_setores);

/* Particao FAT32 (0x0B/0x0C) do MBR: 1 achou, 0 nao achou. */
int fyd_instalador_mbr_particao_fat32(const uint8_t mbr[512],
                                      uint64_t *lba_inicio,
                                      uint64_t *setores);

/* BPB FAT32 valido: 1 ok (preenche saidas nao-NULL), 0 invalido. */
int fyd_instalador_fat32_bpb_ok(const uint8_t setor[512],
                                uint32_t *setores_por_cluster,
                                uint32_t *reservados, uint32_t *num_fats,
                                uint32_t *setores_por_fat,
                                uint32_t *cluster_raiz);

/* Procura nome (LFN ou 8.3, sem diferenciar caixa) num setor de
   diretorio FAT32: 1 achou (cluster/tamanho/atributo), 0 nao. */
int fyd_instalador_dir_achar(const uint8_t setor[512], const char *nome,
                             uint32_t *cluster, uint32_t *tamanho,
                             uint8_t *atributo);

/* Manifesto do backup (1 setor, formato em INSTALADOR.md). */
void fyd_instalador_backup_manifesto(uint8_t setor[512], uint64_t setores,
                                     uint32_t crc32, int completo,
                                     int alvo_vazio, uint64_t alvo_setores,
                                     const char *modelo, const char *serial);
int fyd_instalador_backup_manifesto_ler(const uint8_t setor[512],
                                        uint64_t *setores, uint32_t *crc32,
                                        int *completo, int *alvo_vazio);

#endif
