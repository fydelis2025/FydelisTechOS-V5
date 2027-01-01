/* Driver de webcam UVC (fyd_) — deteccao real, sem imagem falsa.
   Autor: Adiel Santos Fontes.

   O que e real hoje:
   - Varredura PCI de controladores USB (xHCI/EHCI/OHCI/UHCI) como
     maquina de estados com prazo curto: procurar camera NUNCA trava
     a tela (orcamento em ticks + teto duro de leituras + cancelar).
   - Leitura das portas (conectada/habilitada/velocidade) sem resetar
     o controlador, so com BAR e comando PCI validados.
   - Parsers de descritor de dispositivo e de configuracao UVC
     (interfaces de video, formatos e resolucoes reais).

   Limite exato (sem fingir): ainda NAO existe stack USB/HCD neste
   kernel (sem alocador DMA, sem transferencias de controle no
   endpoint 0, sem isocrono). Logo nao ha como ler os descritores de
   uma camera fisica nem receber quadro. Quando o HCD existir, ele
   entrega os bytes reais em fyd_uvc_registrar_descritores() e so
   entao camera=1. Streaming so com quadro provado: ate la
   fyd_uvc_iniciar() recusa com mensagem honesta e o LED CAM fica
   apagado. Ver WEBCAM-UVC.md. */
#include "drivers/fyd_uvc.h"
#include "security/fyd_audit.h"
#include <stddef.h>

#ifndef FYD_UVC_HOST
static uint8_t fyd_inb(uint16_t porta){uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(porta));return v;}
static void fyd_outb(uint16_t porta,uint8_t v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(porta));}
static uint32_t fyd_inl(uint16_t porta){uint32_t v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(porta));return v;}
static void fyd_outl(uint16_t porta,uint32_t v){__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(porta));}
static uint16_t fyd_inw(uint16_t porta){uint16_t v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(porta));return v;}
extern uint64_t timer_ler_ticks(void) __attribute__((weak));
#endif

static FydUvcEstado fyd_uvc;
static char fyd_uvc_mensagem[192] = "Camera ainda nao procurada";

/* ---------- texto pequeno (sem libc) ---------- */
static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static void cat(char *d, size_t m, const char *s) {
    size_t p = ln(d); if (p < m) cp(d + p, s, m - p);
}
static void cat_num(char *d, size_t m, int v) {
    char b[12]; int n = 0;
    if (v == 0) b[n++] = '0';
    char inv[12]; int k = 0;
    while (v > 0) { inv[k++] = (char)('0' + v % 10); v /= 10; }
    while (k) b[n++] = inv[--k];
    b[n] = 0; cat(d, m, b);
}
static void cat_hex16(char *d, size_t m, uint16_t v) {
    static const char *h = "0123456789abcdef";
    char b[5] = { h[(v >> 12) & 15], h[(v >> 8) & 15],
                  h[(v >> 4) & 15], h[v & 15], 0 };
    cat(d, m, b);
}
static void msg(const char *s) { cp(fyd_uvc_mensagem, s, sizeof(fyd_uvc_mensagem)); }
static void msg_cat(const char *s) { cat(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem), s); }

/* Serial COM1 com espera LIMITADA. Antes era
   while ((inb(0x3FD) & 0x20) == 0) { } sem teto: UART ausente ou
   travada prendia a busca para sempre no fim da varredura.
   Agora cada caractere espera no maximo 20000 leituras e a linha
   inteira e abandonada se a UART nao responder. */
static void serial(const char *s) {
#ifdef FYD_UVC_HOST
    (void)s;
#else
    for (int i = 0; s && s[i]; i++) {
        int espera = 0;
        while ((fyd_inb(0x3FD) & 0x20) == 0) {
            if (++espera > 20000) return; /* desiste, nao trava */
        }
        fyd_outb(0x3F8, (uint8_t)s[i]);
    }
#endif
}

/* ---------- relogio / orcamento ---------- */
#ifdef FYD_UVC_HOST
static uint64_t fyd_host_ticks;
static uint32_t fyd_host_ticks_por_leitura;
static uint64_t agora_ticks(void) { return fyd_host_ticks; }
#else
static uint64_t agora_ticks(void) {
    return timer_ler_ticks ? timer_ler_ticks() : 0;
}
#endif

/* ---------- PCI (real no kernel, falso so no teste hospedado) ---------- */
#ifdef FYD_UVC_HOST
typedef struct {
    int usado, bus, dev, fn;
    uint32_t id, classe, bar0;
    uint16_t comando;
    uint8_t cabecalho;
} FydHostPci;
static FydHostPci fyd_host_pci_tab[16];
static uint32_t fyd_host_mmio_tab[1024];
void fyd_uvc_host_limpar(void) {
    for (size_t i = 0; i < sizeof(fyd_host_pci_tab); i++)
        ((uint8_t *)fyd_host_pci_tab)[i] = 0;
    for (size_t i = 0; i < sizeof(fyd_host_mmio_tab) / 4; i++)
        fyd_host_mmio_tab[i] = 0;
    fyd_host_ticks = 0;
    fyd_host_ticks_por_leitura = 0;
}
void fyd_uvc_host_pci(int bus, int dev, int fn, uint32_t id,
                      uint32_t classe, uint32_t bar0, uint16_t comando,
                      uint8_t cabecalho) {
    for (int i = 0; i < 16; i++) if (!fyd_host_pci_tab[i].usado) {
        fyd_host_pci_tab[i].usado = 1;
        fyd_host_pci_tab[i].bus = bus; fyd_host_pci_tab[i].dev = dev;
        fyd_host_pci_tab[i].fn = fn;   fyd_host_pci_tab[i].id = id;
        fyd_host_pci_tab[i].classe = classe;
        fyd_host_pci_tab[i].bar0 = bar0;
        fyd_host_pci_tab[i].comando = comando;
        fyd_host_pci_tab[i].cabecalho = cabecalho;
        return;
    }
}
void fyd_uvc_host_mmio(uint32_t off, uint32_t valor) {
    if (off / 4 < 1024) fyd_host_mmio_tab[off / 4] = valor;
}
void fyd_uvc_host_ticks_por_leitura(uint32_t n) {
    fyd_host_ticks_por_leitura = n;
}
static FydHostPci *host_pci(int bus, int dev, int fn) {
    for (int i = 0; i < 16; i++)
        if (fyd_host_pci_tab[i].usado && fyd_host_pci_tab[i].bus == bus &&
            fyd_host_pci_tab[i].dev == dev && fyd_host_pci_tab[i].fn == fn)
            return &fyd_host_pci_tab[i];
    return NULL;
}
#endif

static uint32_t pci_ler(int bus, int dev, int fn, int off) {
    fyd_uvc.leituras_pci++;
#ifdef FYD_UVC_HOST
    fyd_host_ticks += fyd_host_ticks_por_leitura;
    FydHostPci *p = host_pci(bus, dev, fn);
    if (!p) return 0xFFFFFFFFu;
    switch (off & 0xFC) {
        case 0x00: return p->id;
        case 0x04: return p->comando;
        case 0x08: return p->classe;
        case 0x0C: return (uint32_t)p->cabecalho << 16;
        case 0x10: return p->bar0;
        default:   return 0;
    }
#else
    uint32_t end = 0x80000000u | ((uint32_t)bus << 16) |
                   ((uint32_t)dev << 11) | ((uint32_t)fn << 8) |
                   (uint32_t)(off & 0xFC);
    fyd_outl(0xCF8, end);
    return fyd_inl(0xCFC);
#endif
}
static void pci_escrever16(int bus, int dev, int fn, int off, uint16_t v) {
#ifdef FYD_UVC_HOST
    FydHostPci *p = host_pci(bus, dev, fn);
    if (p && (off & 0xFC) == 0x04) p->comando = v;
#else
    uint32_t end = 0x80000000u | ((uint32_t)bus << 16) |
                   ((uint32_t)dev << 11) | ((uint32_t)fn << 8) |
                   (uint32_t)(off & 0xFC);
    fyd_outl(0xCF8, end);
    uint32_t atual = fyd_inl(0xCFC);
    atual = (atual & 0xFFFF0000u) | v;
    fyd_outl(0xCF8, end);
    fyd_outl(0xCFC, atual);
#endif
}
static uint32_t mmio_ler(uint64_t bar, uint32_t off) {
#ifdef FYD_UVC_HOST
    (void)bar;
    return off / 4 < 1024 ? fyd_host_mmio_tab[off / 4] : 0xFFFFFFFFu;
#else
    return *(volatile uint32_t *)(uintptr_t)(bar + off);
#endif
}
static uint16_t io_ler16(uint16_t porta) {
#ifdef FYD_UVC_HOST
    (void)porta;
    return 0xFFFF;
#else
    return fyd_inw(porta);
#endif
}

/* ---------- portas dos controladores (so leitura) ---------- */
static void registrar_porta(int numero, int conectada, int habilitada,
                            const char *velocidade) {
    fyd_uvc.portas++;
    if (!conectada) return;
    fyd_uvc.portas_conectadas++;
    if (habilitada) fyd_uvc.portas_habilitadas++;
    if (!fyd_uvc.porta_conectada) {
        fyd_uvc.porta_conectada = numero;
        cp(fyd_uvc.velocidade, velocidade, sizeof(fyd_uvc.velocidade));
    }
}
static const char *vel_xhci(uint32_t portsc) {
    switch ((portsc >> 10) & 0xF) { /* PORTSC Port Speed */
        case 1: return "full-speed";
        case 2: return "low-speed";
        case 3: return "high-speed";
        case 4: return "super-speed";
        case 5: return "super-speed+";
        default: return "velocidade?";
    }
}
/* Le portas de um controlador ja validado. Registrador todo 0xFF ou
   comprimento de capacidade absurdo = nao legivel: conta e segue,
   nunca dereferencia endereco duvidoso. */
static void ler_portas(const char *tipo, uint64_t bar, int io) {
    if (tipo[0] == 'x') { /* xHCI */
        uint32_t cap = mmio_ler(bar, 0);
        uint32_t op = cap & 0xFF; /* CAPLENGTH */
        if (cap == 0xFFFFFFFFu || op < 0x20 || op > 0x100) {
            fyd_uvc.controladores_ilegiveis++; return;
        }
        int portas = (int)(mmio_ler(bar, 4) >> 24); /* HCSPARAMS1 */
        if (portas <= 0 || portas > 64) {
            fyd_uvc.controladores_ilegiveis++; return;
        }
        if (portas > 32) portas = 32;
        for (int i = 0; i < portas; i++) {
            uint32_t ps = mmio_ler(bar, op + 0x400 + (uint32_t)i * 16);
            registrar_porta(i + 1, (ps & 1) != 0, (ps & 2) != 0,
                            vel_xhci(ps));
        }
    } else if (tipo[0] == 'E') { /* EHCI */
        uint32_t cap = mmio_ler(bar, 0);
        uint32_t op = cap & 0xFF;
        if (cap == 0xFFFFFFFFu || op < 0x10 || op > 0x80) {
            fyd_uvc.controladores_ilegiveis++; return;
        }
        int portas = (int)(mmio_ler(bar, 4) & 0x0F); /* HCSPARAMS */
        if (portas <= 0 || portas > 16) {
            fyd_uvc.controladores_ilegiveis++; return;
        }
        for (int i = 0; i < portas; i++) {
            uint32_t ps = mmio_ler(bar, op + 0x44 + (uint32_t)i * 4);
            /* CCS bit0, Port Enabled bit2, Line Status bits 10-11
               (01 = dispositivo low-speed numa porta EHCI) */
            registrar_porta(i + 1, (ps & 1) != 0, (ps & 4) != 0,
                            ((ps >> 10) & 3) == 1 ? "low-speed"
                                                  : "high/full-speed");
        }
    } else if (tipo[0] == 'U' && io) { /* UHCI: portas em I/O */
        for (int i = 0; i < 2; i++) {
            uint16_t v = io_ler16((uint16_t)(bar + 0x10 + i * 2));
            if (v == 0xFFFF) { fyd_uvc.controladores_ilegiveis++; return; }
            registrar_porta(i + 1, (v & 1) != 0, (v & 4) != 0,
                            (v & 0x100) ? "low-speed" : "full-speed");
        }
    } else if (tipo[0] == 'O') { /* OHCI */
        uint32_t desc_a = mmio_ler(bar, 0x48); /* HcRhDescriptorA */
        int portas = (int)(desc_a & 0xFF);
        if (desc_a == 0xFFFFFFFFu || portas <= 0 || portas > 16) {
            fyd_uvc.controladores_ilegiveis++; return;
        }
        for (int i = 0; i < portas; i++) {
            uint32_t st = mmio_ler(bar, 0x54 + (uint32_t)i * 4);
            registrar_porta(i + 1, (st & 1) != 0, (st & 2) != 0,
                            (st & 0x200) ? "low-speed" : "full-speed");
        }
    }
}
/* Valida BAR/comando antes de tocar no controlador. Se o firmware
   deixou a decodificacao desligada, liga so o bit de memoria (ou I/O)
   e confere; sem isso, nao dereferencia nada. */
static void tratar_controlador(int bus, int dev, int fn, uint32_t id,
                               uint8_t prog_if) {
    const char *tipo = prog_if == 0x30 ? "xHCI" :
                       prog_if == 0x20 ? "EHCI" :
                       prog_if == 0x10 ? "OHCI" :
                       prog_if == 0x00 ? "UHCI" : "USB";
    if (fyd_uvc.controladores == 0) {
        cp(fyd_uvc.tipo, tipo, sizeof(fyd_uvc.tipo));
        fyd_uvc.vid = (uint16_t)id;
        fyd_uvc.pid = (uint16_t)(id >> 16);
    }
    fyd_uvc.controladores++;
    if (fyd_uvc.controladores > 8) return; /* teto: resto so contado */

    uint32_t bar0 = pci_ler(bus, dev, fn, 0x10);
    uint32_t bar1 = pci_ler(bus, dev, fn, 0x14);
    int io = (bar0 & 1) != 0;
    uint64_t bar = io ? (bar0 & ~3u) :
                   ((uint64_t)(bar0 & ~0xFu) |
                    (((bar0 >> 1) & 3) == 2 ? ((uint64_t)bar1 << 32) : 0));
    /* Sem BAR, BAR acima de 4 GiB (mapa identidade atual nao alcanca)
       ou desalinhado: nao toca. */
    if (!bar || bar >= 0x100000000ULL || (!io && (bar & 0xFFF)) ||
        (io && bar >= 0x10000)) {
        fyd_uvc.controladores_ilegiveis++;
        return;
    }
    uint16_t comando = (uint16_t)pci_ler(bus, dev, fn, 0x04);
    uint16_t precisa = io ? 0x0001 : 0x0002; /* IO Space / Memory Space */
    if (!(comando & precisa)) {
        pci_escrever16(bus, dev, fn, 0x04, (uint16_t)(comando | precisa));
        comando = (uint16_t)pci_ler(bus, dev, fn, 0x04);
        if (!(comando & precisa)) {
            fyd_uvc.controladores_ilegiveis++;
            return;
        }
    }
    ler_portas(tipo, bar, io);
}

/* ---------- maquina de estados da busca ---------- */
static int fyd_bus, fyd_dev, fyd_fn, fyd_multifunc;
static uint64_t fyd_inicio_ticks;
static int fyd_cancelar_pedido;

static void progresso_msg(void) {
    msg("Procurando camera... ");
    cat_num(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem),
            fyd_uvc.progresso_pct);
    msg_cat("% (nao liga nada; Desligar cancela)");
}
static void finalizar_busca(FydUvcFase fase) {
    fyd_uvc.buscando = 0;
    fyd_uvc.fase = fase;
    fyd_uvc.duracao_ticks =
        (uint32_t)(agora_ticks() - fyd_inicio_ticks);
    if (fase != FYD_UVC_CANCELADA && fase != FYD_UVC_TEMPO_ESGOTADO)
        fyd_uvc.progresso_pct = 100;
    if (fase == FYD_UVC_CANCELADA) {
        msg("Busca de camera cancelada; nada foi ligado");
    } else if (!fyd_uvc.controladores) {
        fyd_uvc.fase = FYD_UVC_SEM_CONTROLADOR;
        msg(fase == FYD_UVC_TEMPO_ESGOTADO
            ? "Busca interrompida pelo prazo; nenhum controlador USB achado ate aqui"
            : "Sem controlador USB nesta maquina/VM (sem camera)");
    } else if (!fyd_uvc.portas_conectadas) {
        fyd_uvc.fase = FYD_UVC_SEM_DISPOSITIVO;
        msg("Controlador "); msg_cat(fyd_uvc.tipo);
        msg_cat(" presente, nenhuma camera USB conectada");
        if (fyd_uvc.controladores_ilegiveis)
            msg_cat(" (algum controlador nao legivel)");
    } else {
        fyd_uvc.fase = FYD_UVC_DISPOSITIVO_SEM_ENUMERACAO;
        msg("Dispositivo USB na porta ");
        cat_num(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem),
                fyd_uvc.porta_conectada);
        msg_cat(" ("); msg_cat(fyd_uvc.velocidade);
        msg_cat("); ainda sem enumeracao UVC, sem imagem");
    }
    if (fase == FYD_UVC_TEMPO_ESGOTADO &&
        fyd_uvc.fase != FYD_UVC_SEM_CONTROLADOR)
        msg_cat(" [resultado parcial: prazo da busca]");
    serial("UVC controladores=");
    { char b[16] = ""; cat_num(b, sizeof(b), fyd_uvc.controladores);
      serial(b); }
    serial(" tipo="); serial(fyd_uvc.tipo);
    serial(" portas=");
    { char b[16] = ""; cat_num(b, sizeof(b), fyd_uvc.portas); serial(b); }
    serial(" conectadas=");
    { char b[16] = ""; cat_num(b, sizeof(b), fyd_uvc.portas_conectadas);
      serial(b); }
    serial(" camera=0 streaming=0\n");
    audit_registrar(AUDIT_CAMERA, AUDIT_INFO, fyd_uvc.tipo,
                    fase == FYD_UVC_CANCELADA
                        ? "busca de camera cancelada pelo dono"
                        : "busca de camera USB/UVC (sem ligar nada)");
}
void fyd_uvc_escanear_inicio(void) {
    if (fyd_uvc.buscando) return;
    int permissao = fyd_uvc.permissao;
    for (size_t i = 0; i < sizeof(fyd_uvc); i++)
        ((uint8_t *)&fyd_uvc)[i] = 0;
    fyd_uvc.permissao = permissao;
    cp(fyd_uvc.tipo, "nenhum", sizeof(fyd_uvc.tipo));
    fyd_uvc.fase = FYD_UVC_PROCURANDO;
    fyd_uvc.buscando = 1;
    fyd_bus = 0; fyd_dev = 0; fyd_fn = 0; fyd_multifunc = 0;
    fyd_cancelar_pedido = 0;
    fyd_inicio_ticks = agora_ticks();
    progresso_msg();
}
static void avancar_cursor(void) {
    if (fyd_fn > 0 && fyd_fn < 7) { fyd_fn++; return; }
    fyd_fn = 0; fyd_multifunc = 0;
    if (++fyd_dev >= 32) { fyd_dev = 0; fyd_bus++; }
}
int fyd_uvc_escanear_passo(void) {
    if (!fyd_uvc.buscando) return 1;
    if (fyd_cancelar_pedido) { finalizar_busca(FYD_UVC_CANCELADA); return 1; }
    /* Prazo curto + teto duro: mesmo com timer parado ou PCI lento,
       a busca encerra e devolve o que ja achou. */
    if (agora_ticks() - fyd_inicio_ticks > FYD_UVC_ORCAMENTO_TICKS ||
        fyd_uvc.leituras_pci > FYD_UVC_MAX_LEITURAS_PCI) {
        finalizar_busca(FYD_UVC_TEMPO_ESGOTADO);
        return 1;
    }
    for (int sonda = 0; sonda < FYD_UVC_SONDA_POR_PASSO; sonda++) {
        if (fyd_bus >= 8) { finalizar_busca(FYD_UVC_PROCURANDO); return 1; }
        int bus = fyd_bus, dev = fyd_dev, fn = fyd_fn;
        uint32_t id = pci_ler(bus, dev, fn, 0);
        if ((id & 0xFFFF) == 0xFFFF) { /* ausente: pula o dispositivo */
            fyd_fn = 0; fyd_multifunc = 0;
            if (++fyd_dev >= 32) { fyd_dev = 0; fyd_bus++; }
            continue;
        }
        if (fn == 0) {
            uint32_t cab = pci_ler(bus, dev, fn, 0x0C);
            fyd_multifunc = (cab & 0x00800000u) != 0; /* header type */
        }
        uint32_t classe = pci_ler(bus, dev, fn, 8);
        uint8_t prog_if = (uint8_t)(classe >> 8);
        uint8_t sub = (uint8_t)(classe >> 16);
        uint8_t cls = (uint8_t)(classe >> 24);
        if (cls == 0x0C && sub == 0x03)
            tratar_controlador(bus, dev, fn, id, prog_if);
        /* Antes sondava as 8 funcoes de TODO dispositivo presente,
           mesmo nao-multifuncao: 8x leituras PCI a toa na tela. */
        if (fn == 0 && !fyd_multifunc) {
            fyd_fn = 0;
            if (++fyd_dev >= 32) { fyd_dev = 0; fyd_bus++; }
        } else {
            avancar_cursor();
        }
    }
    int feito = fyd_bus * 32 + fyd_dev;
    fyd_uvc.progresso_pct = feito * 100 / (8 * 32);
    if (fyd_uvc.progresso_pct > 99) fyd_uvc.progresso_pct = 99;
    progresso_msg();
    return 0;
}
void fyd_uvc_escanear(void) {
    /* Sincrono para os chamadores atuais, mas cada passo e curto e o
       prazo/teto garantem retorno: no pior caso ~0,5 s, nunca trava. */
    fyd_uvc_escanear_inicio();
    while (!fyd_uvc_escanear_passo()) { }
}
void fyd_uvc_cancelar(void) {
    if (fyd_uvc.buscando) {
        fyd_cancelar_pedido = 1;
        finalizar_busca(FYD_UVC_CANCELADA);
    }
}
const FydUvcEstado *fyd_uvc_estado(void) { return &fyd_uvc; }
const char *fyd_uvc_msg(void) { return fyd_uvc_mensagem; }

/* ---------- parsers de descritores (puros, testaveis) ---------- */
int fyd_uvc_parser_descritores(const uint8_t *desc, int tam,
                               char *resumo, int tam_resumo) {
    if (!desc || tam < 2 || !resumo || tam_resumo < 8) return -1;
    resumo[0] = 0;
    int pos = 0, formatos = 0;
    char formato_atual[24] = "";
    while (pos + 2 <= tam) {
        int blen = desc[pos];
        int btype = desc[pos + 1];
        if (blen < 2 || pos + blen > tam) return -1;
        if (btype == 0x24 && blen >= 3) { /* class-specific interface */
            int sub = desc[pos + 2];
            const char *nome = NULL;
            if (sub == 0x06) nome = "MJPEG";          /* VS_FORMAT_MJPEG */
            else if (sub == 0x10) nome = "FrameBased";
            else if (sub == 0x13) nome = "H264";      /* UVC 1.5 */
            else if (sub == 0x15) nome = "VP8";
            else if (sub == 0x17) nome = "VP9";
            if (nome) { cp(formato_atual, nome, sizeof(formato_atual)); formatos++; }
            else if (sub == 0x04 && blen >= 21) {
                /* GUID do formato nao comprimido: 4 letras (YUY2, NV12...) */
                char guid[5];
                for (int i = 0; i < 4; i++) {
                    char c = (char)desc[pos + 5 + i];
                    guid[i] = (c >= 32 && c < 127) ? c : '?';
                }
                guid[4] = 0;
                cp(formato_atual, guid, sizeof(formato_atual));
                formatos++;
            }
            else if ((sub == 0x07 || sub == 0x05 || sub == 0x11 ||
                      sub == 0x14 || sub == 0x16 || sub == 0x18) &&
                     blen >= 26) { /* VS_FRAME_* */
                int w = desc[pos + 5] | (desc[pos + 6] << 8);
                int h = desc[pos + 7] | (desc[pos + 8] << 8);
                if (formato_atual[0] && w > 0 && h > 0) {
                    if (resumo[0]) cat(resumo, (size_t)tam_resumo, "; ");
                    cat(resumo, (size_t)tam_resumo, formato_atual);
                    cat(resumo, (size_t)tam_resumo, " ");
                    cat_num(resumo, (size_t)tam_resumo, w);
                    cat(resumo, (size_t)tam_resumo, "x");
                    cat_num(resumo, (size_t)tam_resumo, h);
                }
            }
        }
        pos += blen;
    }
    return formatos;
}
int fyd_uvc_parser_dispositivo(const uint8_t *desc, int tam,
                               uint16_t *vid, uint16_t *pid,
                               uint8_t *classe, uint8_t *subclasse) {
    if (!desc || tam < 18 || desc[0] < 18 || desc[1] != 0x01) return -1;
    if (vid) *vid = (uint16_t)(desc[8] | (desc[9] << 8));
    if (pid) *pid = (uint16_t)(desc[10] | (desc[11] << 8));
    if (classe) *classe = desc[4];
    if (subclasse) *subclasse = desc[5];
    return 0;
}
int fyd_uvc_analisar_configuracao(const uint8_t *desc, int tam,
                                  char *resumo, int tam_resumo,
                                  int *interfaces_video) {
    if (!desc || tam < 2 || !resumo || tam_resumo < 8) return -1;
    if (interfaces_video) *interfaces_video = 0;
    int pos = 0, video = 0, streaming = 0;
    while (pos + 2 <= tam) {
        int blen = desc[pos];
        int btype = desc[pos + 1];
        if (blen < 2 || pos + blen > tam) return -1;
        if (btype == 0x04 && blen >= 9) { /* interface */
            uint8_t cls = desc[pos + 5], sub = desc[pos + 6];
            if (cls == 0x0E) { /* Video */
                video++;
                if (sub == 0x02) streaming++; /* VideoStreaming */
            }
        }
        pos += blen;
    }
    if (interfaces_video) *interfaces_video = video;
    int formatos = fyd_uvc_parser_descritores(desc, tam, resumo, tam_resumo);
    if (formatos < 0) return -1;
    return streaming ? formatos : 0; /* sem VS nao e camera UVC */
}
int fyd_uvc_registrar_descritores(const uint8_t *disp, int tam_disp,
                                  const uint8_t *cfg, int tam_cfg) {
    uint16_t vid = 0, pid = 0;
    if (fyd_uvc_parser_dispositivo(disp, tam_disp, &vid, &pid,
                                   NULL, NULL) != 0) {
        msg("Descritor de dispositivo USB invalido; camera nao confirmada");
        return -1;
    }
    char resumo[sizeof(fyd_uvc.formatos)];
    int interfaces = 0;
    int formatos = fyd_uvc_analisar_configuracao(
        cfg, tam_cfg, resumo, sizeof(resumo), &interfaces);
    if (formatos <= 0) {
        fyd_uvc.camera = 0;
        msg("Dispositivo USB ");
        cat_hex16(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem), vid);
        msg_cat(":"); cat_hex16(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem), pid);
        msg_cat(" nao e camera UVC (sem VideoStreaming/formato)");
        return -2;
    }
    fyd_uvc.disp_vid = vid;
    fyd_uvc.disp_pid = pid;
    fyd_uvc.interfaces_video = interfaces;
    cp(fyd_uvc.formatos, resumo, sizeof(fyd_uvc.formatos));
    fyd_uvc.camera = 1;
    fyd_uvc.fase = FYD_UVC_CAMERA_ENUMERADA;
    msg("Camera UVC enumerada ");
    cat_hex16(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem), vid);
    msg_cat(":"); cat_hex16(fyd_uvc_mensagem, sizeof(fyd_uvc_mensagem), pid);
    msg_cat(" - "); msg_cat(fyd_uvc.formatos);
    audit_registrar(AUDIT_CAMERA, AUDIT_INFO, "FydelisCam",
                    "camera UVC enumerada por descritores reais");
    return 0;
}

/* ---------- permissao / streaming (honesto) ---------- */
int fyd_uvc_pedir_permissao(void) {
    fyd_uvc.permissao = 1;
    audit_registrar(AUDIT_CAMERA, AUDIT_AVISO, "FydelisCam",
                    "dono permitiu ligar a camera nesta sessao");
    msg("Permissao concedida pelo dono");
    return 0;
}
int fyd_uvc_iniciar(void) {
    if (!fyd_uvc.permissao) {
        audit_registrar(AUDIT_CAMERA, AUDIT_ALERTA, "FydelisCam",
                        "tentativa de ligar camera sem permissao (negado)");
        msg("Camera nao ligou: falta sua permissao (botao Permitir)");
        return -1;
    }
    if (!fyd_uvc.camera) {
        msg("Sem camera UVC enumerada: nada para ligar (sem imagem falsa)");
        return -2;
    }
    /* Camera enumerada nao e imagem: probe/commit + isocrono ainda
       nao existem. Streaming/LED so com quadro real provado. */
    msg("Camera enumerada, mas streaming UVC ainda nao provado: sem imagem");
    return -3;
}
void fyd_uvc_parar(const char *motivo) {
    fyd_uvc_cancelar(); /* Desligar tambem cancela a busca */
    if (fyd_uvc.streaming || fyd_uvc.permissao) {
        audit_registrar(AUDIT_CAMERA, AUDIT_INFO, "FydelisCam",
                        motivo ? motivo : "camera desligada");
    }
    fyd_uvc.streaming = 0;
    fyd_uvc.permissao = 0;
    msg("Camera desligada e permissao retirada");
}
