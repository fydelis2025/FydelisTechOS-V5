/* Driver de webcam UVC do FydelisTechOS (fyd_) — fase honesta:
   detecta controlador USB (UHCI/OHCI/EHCI/xHCI) e portas conectadas,
   interpreta descritores UVC (formatos/resolucoes) e guarda a
   permissao do dono. Imagem so aparece com streaming real provado;
   sem camera, estado honesto, nada de imagem falsa.

   Busca SEM travar (2027-01-01): a varredura PCI e uma maquina de
   estados com orcamento de tempo curto. fyd_uvc_escanear() continua
   sincrono para quem ja usa, mas termina sempre (prazo em ticks +
   teto duro de leituras). Quem desenha tela pode usar
   fyd_uvc_escanear_inicio()/fyd_uvc_escanear_passo() um passo por
   quadro, mostrar fyd_uvc_msg() (progresso) e cancelar com
   fyd_uvc_cancelar().
   Autor: Adiel Santos Fontes. */
#ifndef FYD_UVC_H
#define FYD_UVC_H
#include <stdint.h>

/* Orcamento da busca: ticks do timer do kernel (100 Hz => 50 = 0,5 s).
   Mesmo se o timer parar, o teto de leituras PCI encerra a busca. */
#define FYD_UVC_ORCAMENTO_TICKS   50
#define FYD_UVC_MAX_LEITURAS_PCI  6000
#define FYD_UVC_SONDA_POR_PASSO   24  /* dispositivos PCI por passo */

typedef enum {
    FYD_UVC_NAO_PROCURADA = 0,
    FYD_UVC_PROCURANDO,
    FYD_UVC_SEM_CONTROLADOR,
    FYD_UVC_SEM_DISPOSITIVO,        /* controlador ok, porta vazia */
    FYD_UVC_DISPOSITIVO_SEM_ENUMERACAO, /* algo conectado, sem HCD */
    FYD_UVC_CAMERA_ENUMERADA,       /* descritores UVC reais lidos */
    FYD_UVC_CANCELADA,
    FYD_UVC_TEMPO_ESGOTADO,         /* resultado parcial, sem travar */
    FYD_UVC_ERRO
} FydUvcFase;

typedef struct {
    int controladores;
    char tipo[16];          /* xHCI/EHCI/UHCI/OHCI do primeiro */
    uint16_t vid, pid;      /* do controlador (nao da camera) */
    int portas;
    int portas_conectadas;
    int camera;             /* 1 so com UVC enumerado de verdade */
    char formatos[160];     /* formatos/resolucoes anunciados */
    int permissao;          /* dono permitiu nesta sessao */
    int streaming;          /* 1 so com quadro real chegando */
    /* --- campos novos (no fim: nao deslocam os antigos) --- */
    FydUvcFase fase;
    int progresso_pct;      /* 0..100 durante a busca */
    int buscando;           /* 1 enquanto a maquina de estados roda */
    int porta_conectada;    /* 1a porta com dispositivo (1-based, 0=nenhuma) */
    int portas_habilitadas; /* conectadas e habilitadas pelo controlador */
    int controladores_ilegiveis; /* BAR/MMIO nao acessivel com seguranca */
    char velocidade[16];    /* velocidade da 1a porta conectada */
    uint16_t disp_vid, disp_pid; /* da camera, so apos enumeracao real */
    int interfaces_video;   /* interfaces UVC (VC+VS) no descritor */
    uint32_t duracao_ticks; /* quanto a ultima busca levou */
    uint32_t leituras_pci;  /* sondas PCI da ultima busca */
} FydUvcEstado;

/* Busca sincrona com prazo: nunca trava, sempre volta com estado. */
void fyd_uvc_escanear(void);
/* Busca em passos (para a tela nao congelar): inicio, depois passo
   ate retornar 1 (terminou). Cancelar volta na hora. */
void fyd_uvc_escanear_inicio(void);
int  fyd_uvc_escanear_passo(void);   /* 1 = terminou, 0 = continue */
void fyd_uvc_cancelar(void);
const FydUvcEstado *fyd_uvc_estado(void);
const char *fyd_uvc_msg(void);
/* Parser de descritores UVC (testavel): retorna nº de formatos ou -1. */
int fyd_uvc_parser_descritores(const uint8_t *desc, int tam,
                               char *resumo, int tam_resumo);
/* Descritor de dispositivo USB (18 bytes): 0 ok, -1 invalido.
   Qualquer saida pode ser NULL. */
int fyd_uvc_parser_dispositivo(const uint8_t *desc, int tam,
                               uint16_t *vid, uint16_t *pid,
                               uint8_t *classe, uint8_t *subclasse);
/* Descritor de configuracao completo: conta interfaces de video
   (classe 0x0E) e resume formatos/resolucoes. Retorna nº de
   formatos, -1 se o descritor estiver quebrado. */
int fyd_uvc_analisar_configuracao(const uint8_t *desc, int tam,
                                  char *resumo, int tam_resumo,
                                  int *interfaces_video);
/* Ponto de entrada do futuro HCD: so ele chama isto, com bytes lidos
   de verdade do endpoint 0. Marca camera=1 apenas se houver interface
   VideoStreaming e ao menos um formato. Nao liga streaming. */
int fyd_uvc_registrar_descritores(const uint8_t *disp, int tam_disp,
                                  const uint8_t *cfg, int tam_cfg);
int fyd_uvc_pedir_permissao(void); /* clique explicito do dono */
int fyd_uvc_iniciar(void);         /* so liga com permissao + camera */
void fyd_uvc_parar(const char *motivo);

#ifdef FYD_UVC_HOST
/* Ganchos SOMENTE do teste hospedado (tests/test_uvc_host.c):
   PCI/MMIO/timer falsos para provar a maquina de estados sem travar.
   Nao existem no kernel. */
void fyd_uvc_host_limpar(void);
void fyd_uvc_host_pci(int bus, int dev, int fn, uint32_t id,
                      uint32_t classe, uint32_t bar0, uint16_t comando,
                      uint8_t cabecalho);
void fyd_uvc_host_mmio(uint32_t deslocamento, uint32_t valor);
void fyd_uvc_host_ticks_por_leitura(uint32_t n);
#endif

#endif
