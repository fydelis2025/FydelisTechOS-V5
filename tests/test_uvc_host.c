/* Teste hospedado do modulo webcam UVC (fyd_): maquina de estados
   da busca sem travar (prazo/cancelar), portas falsas xHCI/EHCI e
   parsers de descritores. Nao prova camera fisica nem streaming.
   Compilar e rodar:
     gcc -DFYD_UVC_HOST -Iinclude -Wall -Wextra \
       -o /tmp/test_uvc_host tests/test_uvc_host.c \
       src/drivers/char/fyd_uvc.c && /tmp/test_uvc_host
   Autor: Adiel Santos Fontes. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "drivers/fyd_uvc.h"
#include "security/fyd_audit.h"

void audit_registrar(Audit_TipoEvento t, Audit_Nivel n,
                     const char *c, const char *m) {
    (void)t; (void)n; (void)c; (void)m;
}
static int falhas = 0;
static void ok(const char *nome, int cond) {
    printf("%s %s\n", cond ? "OK   " : "FALHA", nome);
    if (!cond) falhas++;
}

/* Descritores de exemplo: dispositivo + configuracao com interface
   VideoControl, VideoStreaming MJPEG 640x480 e YUY2 320x240. */
static const uint8_t disp_camera[18] = {
    18, 0x01, 0x00, 0x02, 0xEF, 0x02, 0x01, 64,
    0x6F, 0x0C, /* VID 0x0c6f */ 0x29, 0x63, /* PID 0x6329 */
    0x00, 0x01, 1, 2, 0, 1
};
static const uint8_t cfg_camera[] = {
    9, 0x02, 0, 0, 2, 1, 0, 0x80, 250,                 /* config */
    9, 0x04, 0, 0, 1, 0x0E, 0x01, 0x00, 0,             /* VC */
    9, 0x04, 1, 0, 0, 0x0E, 0x02, 0x00, 0,             /* VS */
    11, 0x24, 0x06, 1, 1, 0, 0, 0, 0, 0, 0,            /* FORMAT_MJPEG */
    26, 0x24, 0x07, 1, 0, 0x80, 0x02, 0xE0, 0x01,      /* 640x480 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,
    27, 0x24, 0x04, 2, 1, 'Y','U','Y','2',             /* UNCOMPRESSED */
    0,0,0,0,0,0,0,0,0,0,0,0, 16, 1, 0,0,0,0,
    26, 0x24, 0x05, 1, 0, 0x40, 0x01, 0xF0, 0x00,      /* 320x240 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0
};

int main(void) {
    const FydUvcEstado *u;

    /* 1. Sem controlador: busca termina, estado honesto, sem camera. */
    fyd_uvc_host_limpar();
    fyd_uvc_escanear();
    u = fyd_uvc_estado();
    ok("sem controlador termina", !u->buscando && u->progresso_pct == 100);
    ok("sem controlador fase/msg",
       u->fase == FYD_UVC_SEM_CONTROLADOR &&
       strstr(fyd_uvc_msg(), "Sem controlador USB") != NULL);
    ok("sem controlador sem camera/streaming", !u->camera && !u->streaming);
    ok("varredura enxuta (so fn0 de ausentes)",
       u->leituras_pci <= 8 * 32 + 8);

    /* 2. xHCI com dispositivo na porta 2 (high-speed), comando PCI
       com memoria desligada: driver liga o bit, le a porta, mas NAO
       inventa camera (sem HCD nao ha enumeracao). */
    fyd_uvc_host_limpar();
    /* classe 0x0C/0x03 prog-if 0x30 = xHCI; BAR MMIO; comando=0 */
    fyd_uvc_host_pci(0, 20, 0, 0x9D2F8086u, 0x0C033000u,
                     0xFED00000u, 0x0000, 0x00);
    fyd_uvc_host_mmio(0x00, 0x01000020u);        /* CAPLENGTH=0x20 */
    fyd_uvc_host_mmio(0x04, 4u << 24);           /* 4 portas */
    fyd_uvc_host_mmio(0x20 + 0x400 + 16,         /* PORTSC porta 2 */
                      1u | 2u | (3u << 10));     /* CCS+PED+high-speed */
    fyd_uvc_escanear();
    u = fyd_uvc_estado();
    ok("xHCI detectado", u->controladores == 1 &&
       strcmp(u->tipo, "xHCI") == 0 && u->vid == 0x8086);
    ok("xHCI portas", u->portas == 4 && u->portas_conectadas == 1 &&
       u->porta_conectada == 2 && u->portas_habilitadas == 1);
    ok("xHCI velocidade", strcmp(u->velocidade, "high-speed") == 0);
    ok("dispositivo nao vira camera sem enumeracao",
       !u->camera && !u->streaming &&
       u->fase == FYD_UVC_DISPOSITIVO_SEM_ENUMERACAO &&
       strstr(fyd_uvc_msg(), "sem imagem") != NULL);

    /* 3. EHCI com portas vazias: mensagem rapida e honesta. */
    fyd_uvc_host_limpar();
    fyd_uvc_host_pci(0, 26, 0, 0x9D2D8086u, 0x0C032000u,
                     0xFED10000u, 0x0002, 0x00);
    fyd_uvc_host_mmio(0x00, 0x00010020u);        /* CAPLENGTH=0x20 */
    fyd_uvc_host_mmio(0x04, 6);                  /* 6 portas */
    fyd_uvc_escanear();
    u = fyd_uvc_estado();
    ok("EHCI sem dispositivo", u->controladores == 1 &&
       u->portas == 6 && u->portas_conectadas == 0 &&
       u->fase == FYD_UVC_SEM_DISPOSITIVO);

    /* 4. Controlador ilegivel (MMIO todo 0xFF): conta e segue,
       sem dereferenciar lixo nem travar. */
    fyd_uvc_host_limpar();
    fyd_uvc_host_pci(0, 20, 0, 0x9D2F8086u, 0x0C033000u,
                     0xFED00000u, 0x0002, 0x00);
    fyd_uvc_host_mmio(0x00, 0xFFFFFFFFu);
    fyd_uvc_escanear();
    u = fyd_uvc_estado();
    ok("MMIO ilegivel nao trava nem inventa porta",
       u->controladores == 1 && u->controladores_ilegiveis == 1 &&
       u->portas == 0 && !u->buscando);

    /* 5. Prazo: PCI lento (ticks avancam a cada leitura) encerra a
       busca com resultado parcial em vez de congelar a tela. */
    fyd_uvc_host_limpar();
    fyd_uvc_host_ticks_por_leitura(10); /* 10 ticks/leitura: estoura 50 */
    fyd_uvc_escanear();
    u = fyd_uvc_estado();
    ok("prazo encerra busca lenta", !u->buscando &&
       u->duracao_ticks > FYD_UVC_ORCAMENTO_TICKS &&
       u->leituras_pci < 8 * 32 &&
       strstr(fyd_uvc_msg(), "prazo") != NULL);

    /* 6. Passos + progresso + cancelar volta na hora. */
    fyd_uvc_host_limpar();
    fyd_uvc_escanear_inicio();
    u = fyd_uvc_estado();
    ok("inicio mostra progresso", u->buscando &&
       u->fase == FYD_UVC_PROCURANDO &&
       strstr(fyd_uvc_msg(), "Procurando camera") != NULL);
    ok("passo nao termina de uma vez", fyd_uvc_escanear_passo() == 0);
    fyd_uvc_cancelar();
    u = fyd_uvc_estado();
    ok("cancelar volta na hora", !u->buscando &&
       u->fase == FYD_UVC_CANCELADA &&
       fyd_uvc_escanear_passo() == 1 &&
       strstr(fyd_uvc_msg(), "cancelada") != NULL);

    /* 7. Permissao e streaming honesto sem camera. */
    fyd_uvc_host_limpar();
    fyd_uvc_escanear();
    ok("iniciar sem permissao nega", fyd_uvc_iniciar() == -1 &&
       !fyd_uvc_estado()->streaming);
    ok("permissao do dono", fyd_uvc_pedir_permissao() == 0 &&
       fyd_uvc_estado()->permissao == 1);
    ok("com permissao mas sem camera nao liga",
       fyd_uvc_iniciar() == -2 && !fyd_uvc_estado()->streaming);
    fyd_uvc_parar("teste");
    ok("parar retira permissao", fyd_uvc_estado()->permissao == 0);

    /* 8. Parsers: dispositivo, configuracao UVC e rejeicoes. */
    uint16_t vid = 0, pid = 0;
    ok("parser dispositivo", fyd_uvc_parser_dispositivo(
           disp_camera, sizeof(disp_camera), &vid, &pid, NULL, NULL) == 0 &&
       vid == 0x0c6f && pid == 0x6329);
    char resumo[160];
    int interfaces = 0;
    int formatos = fyd_uvc_analisar_configuracao(
        cfg_camera, sizeof(cfg_camera), resumo, sizeof(resumo), &interfaces);
    ok("parser configuracao UVC", formatos == 2 && interfaces == 2 &&
       strstr(resumo, "MJPEG 640x480") != NULL &&
       strstr(resumo, "YUY2 320x240") != NULL);
    static const uint8_t cfg_teclado[] = {
        9, 0x02, 0, 0, 1, 1, 0, 0x80, 50,
        9, 0x04, 0, 0, 1, 0x03, 0x01, 0x01, 0 /* HID, nao video */
    };
    ok("configuracao nao-UVC nao e camera",
       fyd_uvc_analisar_configuracao(cfg_teclado, sizeof(cfg_teclado),
                                     resumo, sizeof(resumo),
                                     &interfaces) == 0 && interfaces == 0);
    static const uint8_t quebrado[] = { 30, 0x24, 0x06, 1 };
    ok("descritor cortado rejeitado",
       fyd_uvc_parser_descritores(quebrado, sizeof(quebrado),
                                  resumo, sizeof(resumo)) == -1);
    static const uint8_t blen_zero[] = { 0, 0x24, 0x06, 1 };
    ok("bLength zero nao gira em loop",
       fyd_uvc_parser_descritores(blen_zero, sizeof(blen_zero),
                                  resumo, sizeof(resumo)) == -1);

    /* 9. Registrar descritores reais (caminho do futuro HCD):
       camera=1 com formatos, mas streaming continua recusado. */
    fyd_uvc_host_limpar();
    fyd_uvc_escanear();
    ok("registrar descritores UVC",
       fyd_uvc_registrar_descritores(disp_camera, sizeof(disp_camera),
                                     cfg_camera, sizeof(cfg_camera)) == 0 &&
       fyd_uvc_estado()->camera == 1 &&
       fyd_uvc_estado()->disp_vid == 0x0c6f &&
       strstr(fyd_uvc_estado()->formatos, "MJPEG 640x480") != NULL);
    fyd_uvc_pedir_permissao();
    ok("enumerada sem streaming provado nao finge imagem",
       fyd_uvc_iniciar() == -3 && !fyd_uvc_estado()->streaming);
    ok("registrar nao-UVC nao marca camera",
       fyd_uvc_registrar_descritores(disp_camera, sizeof(disp_camera),
                                     cfg_teclado, sizeof(cfg_teclado)) == -2 &&
       fyd_uvc_estado()->camera == 0);

    printf("RESULTADO uvc-host: %s (%d falhas)\n",
           falhas ? "FALHA" : "OK", falhas);
    return falhas ? 1 : 0;
}
