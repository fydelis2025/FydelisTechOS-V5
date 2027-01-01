/* Internet de verdade (fyd_): ARP, bombeamento RX, DNS e teste HTTP.
   Autor: Adiel Santos Fontes. */
#include "core/fyd_internet.h"
#include "core/http.h"

static uint8_t fyd_inb(uint16_t porta){uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(porta));return v;}
static void fyd_outb(uint16_t porta,uint8_t v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(porta));}


extern uint64_t tx_pacote(const void *frame, uint64_t len);
extern uint64_t rx_processa(void *buf);
extern uint8_t mac_addr[6];
extern uint32_t meu_ip;                 /* host order (rede.asm) */
extern uint32_t dhcp_gateway, dhcp_dns, dhcp_mascara; /* bytes de fio */
extern uint32_t dhcp_ler_status(void);
extern void dhcp_cliente_processar(void);
extern void dhcp_cliente_iniciar(void);
extern void dhcp_cliente_resetar(void);
extern int rede_ler_status_link(void);
extern uint64_t e1000_mmio_base;
extern uint8_t rx_descs[];
extern uint32_t rx_cur_idx;
extern uint64_t timer_ler_ticks(void);
extern void tcp_rx_segmento_ip(const uint8_t *pkt, int len, uint32_t ip_origem_host);


static uint32_t bswap32(uint32_t v) {
    return ((v & 0xFF) << 24) | ((v & 0xFF00) << 8) |
           ((v >> 8) & 0xFF00) | (v >> 24);
}
uint32_t fyd_ip_gateway_host(void) { return bswap32(dhcp_gateway); }
uint32_t fyd_ip_dns_host(void) { return bswap32(dhcp_dns); }
uint32_t fyd_ip_local_host(void) { return meu_ip; }

static void serial(const char *s) {
    for (int i = 0; s && s[i]; i++) {
        while ((fyd_inb(0x3FD) & 0x20) == 0) { }
        fyd_outb(0x3F8, (uint8_t)s[i]);
    }
}
static void serial_ip(uint32_t ip) {
    for (int k = 3; k >= 0; k--) {
        uint32_t o = (ip >> (k * 8)) & 0xFF;
        char b[4]; int n = 0;
        if (o >= 100) b[n++] = (char)('0' + o / 100);
        if (o >= 10) b[n++] = (char)('0' + (o / 10) % 10);
        b[n++] = (char)('0' + o % 10); b[n] = 0;
        serial(b);
        if (k) serial(".");
    }
}
static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static void cat(char *d, size_t m, const char *s) {
    size_t p = ln(d); cp(d + p, s, m - p);
}
static void cat_ip(char *d, size_t m, uint32_t ip) {
    for (int k = 3; k >= 0; k--) {
        uint32_t o = (ip >> (k * 8)) & 0xFF;
        char b[5]; int n = 0;
        if (o >= 100) b[n++] = (char)('0' + o / 100);
        if (o >= 10) b[n++] = (char)('0' + (o / 10) % 10);
        b[n++] = (char)('0' + o % 10);
        if (k) b[n++] = '.';
        b[n] = 0; cat(d, m, b);
    }
}

/* ---------------- ARP ---------------- */
#define FYD_ARP_MAX 8
static struct { uint32_t ip; uint8_t mac[6]; int valido; } fyd_arp[FYD_ARP_MAX];
static int fyd_arp_prox = 0;
static void arp_aprender(uint32_t ip, const uint8_t *mac) {
    if (!ip) return;
    for (int i = 0; i < FYD_ARP_MAX; i++)
        if (fyd_arp[i].valido && fyd_arp[i].ip == ip) {
            for (int k = 0; k < 6; k++) fyd_arp[i].mac[k] = mac[k];
            return;
        }
    int i = fyd_arp_prox; fyd_arp_prox = (fyd_arp_prox + 1) % FYD_ARP_MAX;
    fyd_arp[i].ip = ip; fyd_arp[i].valido = 1;
    for (int k = 0; k < 6; k++) fyd_arp[i].mac[k] = mac[k];
}
static const uint8_t *arp_buscar(uint32_t ip) {
    for (int i = 0; i < FYD_ARP_MAX; i++)
        if (fyd_arp[i].valido && fyd_arp[i].ip == ip) return fyd_arp[i].mac;
    return 0;
}
static void ip_bytes(uint8_t *p, uint32_t ip) {
    p[0] = (uint8_t)(ip >> 24); p[1] = (uint8_t)(ip >> 16);
    p[2] = (uint8_t)(ip >> 8); p[3] = (uint8_t)ip;
}
static uint32_t bytes_ip(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}
static void arp_enviar(uint16_t oper, const uint8_t *mac_dest, uint32_t ip_dest) {
    uint8_t f[42];
    for (int i = 0; i < 42; i++) f[i] = 0;
    for (int i = 0; i < 6; i++) { f[i] = mac_dest[i]; f[6 + i] = mac_addr[i]; }
    f[12] = 0x08; f[13] = 0x06;
    f[14] = 0; f[15] = 1; f[16] = 0x08; f[17] = 0; f[18] = 6; f[19] = 4;
    f[20] = (uint8_t)(oper >> 8); f[21] = (uint8_t)oper;
    for (int i = 0; i < 6; i++) f[22 + i] = mac_addr[i];
    ip_bytes(f + 28, meu_ip);
    for (int i = 0; i < 6; i++) f[32 + i] = mac_dest[i];
    ip_bytes(f + 38, ip_dest);
    tx_pacote(f, sizeof(f));
}
static uint32_t proximo_salto(uint32_t destino) {
    uint32_t mascara = bswap32(dhcp_mascara);
    if (!mascara) mascara = 0xFFFFFF00u;
    if ((destino & mascara) == (meu_ip & mascara)) return destino;
    uint32_t gw = fyd_ip_gateway_host();
    return gw ? gw : destino;
}
int fyd_ip_enviar(uint32_t destino, uint8_t protocolo,
                  const uint8_t *payload, int len) {
    if (!meu_ip || !rede_ler_status_link()) return -1;
    if (len < 0 || len > 1480) return -1;
    uint32_t salto = proximo_salto(destino);
    const uint8_t *mac = arp_buscar(salto);
    if (!mac) {
        static const uint8_t bcast[6] = { 255, 255, 255, 255, 255, 255 };
        arp_enviar(1, bcast, salto);
        return -2;
    }
    static uint8_t f[1514];
    for (int i = 0; i < 6; i++) { f[i] = mac[i]; f[6 + i] = mac_addr[i]; }
    f[12] = 0x08; f[13] = 0x00;
    uint8_t *ip = f + 14;
    int total = 20 + len;
    ip[0] = 0x45; ip[1] = 0;
    ip[2] = (uint8_t)(total >> 8); ip[3] = (uint8_t)total;
    static uint16_t fyd_ip_id = 0x4659;
    fyd_ip_id++;
    ip[4] = (uint8_t)(fyd_ip_id >> 8); ip[5] = (uint8_t)fyd_ip_id;
    ip[6] = 0x40; ip[7] = 0; ip[8] = 64; ip[9] = protocolo;
    ip[10] = 0; ip[11] = 0;
    ip_bytes(ip + 12, meu_ip);
    ip_bytes(ip + 16, destino);
    uint32_t soma = 0;
    for (int i = 0; i < 20; i += 2) soma += (uint32_t)((ip[i] << 8) | ip[i + 1]);
    while (soma >> 16) soma = (soma & 0xFFFF) + (soma >> 16);
    uint16_t csum = (uint16_t)~soma;
    ip[10] = (uint8_t)(csum >> 8); ip[11] = (uint8_t)csum;
    for (int i = 0; i < len; i++) ip[20 + i] = payload[i];
    tx_pacote(f, (uint64_t)(14 + total));
    return 0;
}

/* ---------------- DNS ---------------- */
static int fyd_dns_ativo = 0, fyd_dns_pronto = 0, fyd_dns_falhou = 0;
static uint32_t fyd_dns_ip = 0;
static uint16_t fyd_dns_id = 0;
static char fyd_dns_nome[128];
static char fyd_dns_msg[80] = "";
static int fyd_dns_tentativas = 0, fyd_dns_cname = 0;
static uint64_t fyd_dns_proxima = 0;
#define FYD_DNS_PORTA_LOCAL 49153
static int dns_enviar_consulta(void) {
    uint8_t q[300]; int p = 0;
    fyd_dns_id = (uint16_t)(0x4659 + (fyd_dns_tentativas * 7) +
                            (uint16_t)ln(fyd_dns_nome));
    q[p++] = (uint8_t)(fyd_dns_id >> 8); q[p++] = (uint8_t)fyd_dns_id;
    q[p++] = 0x01; q[p++] = 0x00; /* RD */
    q[p++] = 0; q[p++] = 1; q[p++] = 0; q[p++] = 0;
    q[p++] = 0; q[p++] = 0; q[p++] = 0; q[p++] = 0;
    const char *s = fyd_dns_nome;
    while (*s) {
        const char *ponto = s;
        while (*ponto && *ponto != '.') ponto++;
        int rot = (int)(ponto - s);
        if (rot <= 0 || rot > 63 || p + rot + 8 > (int)sizeof(q)) return -1;
        q[p++] = (uint8_t)rot;
        for (int i = 0; i < rot; i++) q[p++] = (uint8_t)s[i];
        s = *ponto ? ponto + 1 : ponto;
    }
    q[p++] = 0; q[p++] = 0; q[p++] = 1; q[p++] = 0; q[p++] = 1;
    uint8_t udp[308];
    udp[0] = (uint8_t)(FYD_DNS_PORTA_LOCAL >> 8);
    udp[1] = (uint8_t)FYD_DNS_PORTA_LOCAL;
    udp[2] = 0; udp[3] = 53;
    int ulen = 8 + p;
    udp[4] = (uint8_t)(ulen >> 8); udp[5] = (uint8_t)ulen;
    udp[6] = 0; udp[7] = 0; /* checksum UDP opcional no IPv4 */
    for (int i = 0; i < p; i++) udp[8 + i] = q[i];
    return fyd_ip_enviar(fyd_ip_dns_host(), 17, udp, ulen);
}
int fyd_dns_iniciar(const char *nome) {
    if (!nome || !nome[0] || ln(nome) >= sizeof(fyd_dns_nome)) return -1;
    if (fyd_dns_ativo) {
        int igual = 1;
        for (int i = 0; nome[i] || fyd_dns_nome[i]; i++)
            if (nome[i] != fyd_dns_nome[i]) { igual = 0; break; }
        if (!igual) {
            cp(fyd_dns_msg, "DNS ocupado com outra consulta", sizeof(fyd_dns_msg));
            return -1;
        }
        return 0;
    }
    if (!fyd_ip_dns_host() || !meu_ip) {
        cp(fyd_dns_msg, "sem DNS do DHCP ainda", sizeof(fyd_dns_msg));
        return -1;
    }
    cp(fyd_dns_nome, nome, sizeof(fyd_dns_nome));
    fyd_dns_ativo = 1; fyd_dns_pronto = 0; fyd_dns_falhou = 0;
    fyd_dns_tentativas = 0; fyd_dns_proxima = 0; fyd_dns_cname = 0;
    cp(fyd_dns_msg, "consultando DNS...", sizeof(fyd_dns_msg));
    return 0;
}
int fyd_dns_estado(uint32_t *ip_host) {
    if (fyd_dns_pronto) { if (ip_host) *ip_host = fyd_dns_ip; return 0; }
    if (fyd_dns_falhou || !fyd_dns_ativo) return -1;
    return 1;
}
const char *fyd_dns_erro(void) { return fyd_dns_msg; }
static int dns_pular_nome(const uint8_t *m, int tam, int pos) {
    int saltos = 0;
    while (pos < tam) {
        uint8_t c = m[pos];
        if (c == 0) return pos + 1;
        if ((c & 0xC0) == 0xC0) {
            if (pos + 1 >= tam || ++saltos > 16) return -1;
            return pos + 2;
        }
        if (c > 63 || pos + 1 + c > tam) return -1;
        pos += 1 + c;
    }
    return -1;
}
static int dns_ler_nome(const uint8_t *m, int tam, int pos,
                        char *saida, size_t tam_saida) {
    size_t n = 0; int saltos = 0;
    while (pos < tam) {
        uint8_t c = m[pos];
        if (c == 0) { if (n) n--; saida[n] = 0; return 0; }
        if ((c & 0xC0) == 0xC0) {
            if (pos + 1 >= tam || ++saltos > 16) return -1;
            pos = ((c & 0x3F) << 8) | m[pos + 1];
            continue;
        }
        if (c > 63 || pos + 1 + c > tam) return -1;
        for (int i = 0; i < c; i++) {
            if (n + 2 >= tam_saida) return -1;
            saida[n++] = (char)m[pos + 1 + i];
        }
        saida[n++] = '.';
        pos += 1 + c;
    }
    return -1;
}
static void dns_resposta(const uint8_t *m, int tam) {
    if (!fyd_dns_ativo || tam < 12) return;
    uint16_t id = (uint16_t)((m[0] << 8) | m[1]);
    if (id != fyd_dns_id) return;
    if (!(m[2] & 0x80)) return;
    int rcode = m[3] & 0x0F;
    if (rcode != 0) {
        fyd_dns_falhou = 1; fyd_dns_ativo = 0;
        cp(fyd_dns_msg, rcode == 3 ? "nome nao existe (NXDOMAIN)" :
                        "servidor DNS recusou a consulta",
           sizeof(fyd_dns_msg));
        return;
    }
    int qd = (m[4] << 8) | m[5];
    int an = (m[6] << 8) | m[7];
    int pos = 12;
    for (int i = 0; i < qd; i++) {
        pos = dns_pular_nome(m, tam, pos);
        if (pos < 0 || pos + 4 > tam) return;
        pos += 4;
    }
    char cname[128]; cname[0] = 0;
    for (int i = 0; i < an; i++) {
        pos = dns_pular_nome(m, tam, pos);
        if (pos < 0 || pos + 10 > tam) return;
        int tipo = (m[pos] << 8) | m[pos + 1];
        int rdlen = (m[pos + 8] << 8) | m[pos + 9];
        int rdata = pos + 10;
        if (rdata + rdlen > tam) return;
        if (tipo == 1 && rdlen == 4) {
            fyd_dns_ip = bytes_ip(m + rdata);
            fyd_dns_pronto = 1; fyd_dns_ativo = 0;
            cp(fyd_dns_msg, "DNS ok", sizeof(fyd_dns_msg));
            serial("INTERNET DNS OK "); serial(fyd_dns_nome);
            serial(" -> "); serial_ip(fyd_dns_ip); serial("\n");
            return;
        }
        if (tipo == 5 && !cname[0])
            dns_ler_nome(m, tam, rdata, cname, sizeof(cname));
        pos = rdata + rdlen;
    }
    if (cname[0] && fyd_dns_cname < 3) {
        fyd_dns_cname++;
        cp(fyd_dns_nome, cname, sizeof(fyd_dns_nome));
        fyd_dns_tentativas = 0; fyd_dns_proxima = 0;
        return;
    }
    fyd_dns_falhou = 1; fyd_dns_ativo = 0;
    cp(fyd_dns_msg, "DNS respondeu sem endereco IPv4", sizeof(fyd_dns_msg));
}
static void dns_tick(void) {
    if (!fyd_dns_ativo) return;
    if (timer_ler_ticks() < fyd_dns_proxima) return;
    if (fyd_dns_tentativas >= 6) {
        fyd_dns_falhou = 1; fyd_dns_ativo = 0;
        cp(fyd_dns_msg, "DNS nao respondeu (sem internet?)",
           sizeof(fyd_dns_msg));
        serial("INTERNET DNS FALHOU\n");
        return;
    }
    int rc = dns_enviar_consulta();
    fyd_dns_tentativas++;
    fyd_dns_proxima = timer_ler_ticks() + (rc == -2 ? 20 : 200); /* ARP 0,2s, DNS 2s */
}

/* ---------------- RX / teste ---------------- */
static char fyd_net_estado[128] = "Internet: aguardando rede cabeada";
static int fyd_net_ok = 0;
static int fyd_teste_fase = 0; /* 0 parado 1 dns 2 http 3 fim */
static int fyd_teste_auto = 0;
static int fyd_teste_geracao = -1;
const char *fyd_internet_estado(void) { return fyd_net_estado; }
int fyd_internet_ok(void) { return fyd_net_ok; }
void fyd_internet_testar(void) {
    if (fyd_teste_fase == 1 || fyd_teste_fase == 2) return;
    /* Nunca sequestrar a navegacao do dono: se o Fydelis-Web esta
       usando DNS/HTTP, o teste espera a vez dele. */
    if (fyd_dns_ativo) return;
    { int st = http_estado(); if (st == 1 || st == 2) return; }
    if (!meu_ip || !fyd_ip_dns_host()) {
        cp(fyd_net_estado, "Internet: sem IP/DNS do DHCP ainda",
           sizeof(fyd_net_estado));
        return;
    }
    fyd_net_ok = 0;
    fyd_teste_geracao = http_geracao();
    fyd_teste_fase = 1;
    cp(fyd_net_estado, "Internet: testando DNS (example.com)...",
       sizeof(fyd_net_estado));
    if (fyd_dns_iniciar("example.com") != 0) {
        fyd_teste_fase = 3;
        cp(fyd_net_estado, "Internet: ", sizeof(fyd_net_estado));
        cat(fyd_net_estado, sizeof(fyd_net_estado), fyd_dns_erro());
    }
}
static void teste_tick(void) {
    if ((fyd_teste_fase == 1 || fyd_teste_fase == 2) &&
        fyd_teste_geracao >= 0 && http_geracao() != fyd_teste_geracao &&
        fyd_teste_fase == 1) {
        fyd_teste_fase = 3; return; /* dono navegou durante o DNS do teste */
    }
    if (fyd_teste_fase == 1) {
        uint32_t ip = 0;
        int st = fyd_dns_estado(&ip);
        if (st == 0) {
            fyd_teste_fase = 2;
            cp(fyd_net_estado, "Internet: DNS ok (", sizeof(fyd_net_estado));
            cat_ip(fyd_net_estado, sizeof(fyd_net_estado), ip);
            cat(fyd_net_estado, sizeof(fyd_net_estado), "), testando HTTP...");
            if (http_estado() == 1 || http_estado() == 2) {
                fyd_teste_fase = 3; return; /* dono navegando: nao mexe */
            }
            http_get("http://example.com/");
            fyd_teste_geracao = http_geracao();
        } else if (st < 0) {
            fyd_teste_fase = 3;
            cp(fyd_net_estado, "Internet: ", sizeof(fyd_net_estado));
            cat(fyd_net_estado, sizeof(fyd_net_estado), fyd_dns_erro());
        }
    } else if (fyd_teste_fase == 2) {
        if (http_geracao() != fyd_teste_geracao) {
            fyd_teste_fase = 3; return; /* requisicao do dono assumiu */
        }
        int st = http_estado();
        if (st == 3) {
            fyd_teste_fase = 3; fyd_net_ok = 1;
            cp(fyd_net_estado, "Internet: OK (DNS + HTTP example.com ",
               sizeof(fyd_net_estado));
            char num[8]; int codigo = http_codigo();
            num[0] = (char)('0' + (codigo / 100) % 10);
            num[1] = (char)('0' + (codigo / 10) % 10);
            num[2] = (char)('0' + codigo % 10); num[3] = 0;
            cat(fyd_net_estado, sizeof(fyd_net_estado), num);
            cat(fyd_net_estado, sizeof(fyd_net_estado), ")");
            serial("INTERNET HTTP OK codigo="); serial(num); serial("\n");
        } else if (st == -1) {
            fyd_teste_fase = 3;
            cp(fyd_net_estado, "Internet: DNS ok, HTTP falhou (",
               sizeof(fyd_net_estado));
            cat(fyd_net_estado, sizeof(fyd_net_estado), http_erro_msg());
            cat(fyd_net_estado, sizeof(fyd_net_estado), ")");
            serial("INTERNET HTTP FALHOU\n");
        }
    }
}
static void rx_quadro(const uint8_t *f, int len) {
    if (len < 14) return;
    uint16_t tipo = (uint16_t)((f[12] << 8) | f[13]);
    if (tipo == 0x0806 && len >= 42) {
        const uint8_t *a = f + 14;
        uint16_t oper = (uint16_t)((a[6] << 8) | a[7]);
        arp_aprender(bytes_ip(a + 14), a + 8);
        if (oper == 1 && meu_ip && bytes_ip(a + 24) == meu_ip)
            arp_enviar(2, a + 8, bytes_ip(a + 14));
        return;
    }
    if (tipo != 0x0800 || len < 34) return;
    const uint8_t *ip = f + 14;
    int ihl = (ip[0] & 0x0F) * 4;
    if (ihl < 20 || 14 + ihl > len) return;
    int total = (ip[2] << 8) | ip[3];
    if (total < ihl || 14 + total > len) total = len - 14;
    if (meu_ip && bytes_ip(ip + 16) != meu_ip) return;
    arp_aprender(bytes_ip(ip + 12), f + 6);
    const uint8_t *payload = ip + ihl;
    int plen = total - ihl;
    if (ip[9] == 6) {
        tcp_rx_segmento_ip(payload, plen, bytes_ip(ip + 12));
    } else if (ip[9] == 17 && plen >= 8) {
        int sport = (payload[0] << 8) | payload[1];
        int dport = (payload[2] << 8) | payload[3];
        int ulen = (payload[4] << 8) | payload[5];
        if (sport == 53 && dport == FYD_DNS_PORTA_LOCAL &&
            ulen >= 8 && ulen <= plen)
            dns_resposta(payload + 8, ulen - 8);
    } else if (ip[9] == 1 && plen >= 8 && payload[0] == 8) {
        uint8_t eco[64];
        int n = plen > (int)sizeof(eco) ? (int)sizeof(eco) : plen;
        for (int i = 0; i < n; i++) eco[i] = payload[i];
        eco[0] = 0; eco[2] = 0; eco[3] = 0;
        uint32_t soma = 0;
        for (int i = 0; i + 1 < n; i += 2)
            soma += (uint32_t)((eco[i] << 8) | eco[i + 1]);
        if (n & 1) soma += (uint32_t)(eco[n - 1] << 8);
        while (soma >> 16) soma = (soma & 0xFFFF) + (soma >> 16);
        uint16_t cs = (uint16_t)~soma;
        eco[2] = (uint8_t)(cs >> 8); eco[3] = (uint8_t)cs;
        fyd_ip_enviar(bytes_ip(ip + 12), 1, eco, n);
    }
}
void fyd_rede_diagnostico(char *saida, size_t tam) {
    if (!saida || !tam) return;
    cp(saida, "Rede cabeada por etapa:\n", tam);
    cat(saida, tam, rede_ler_status_link() ? "[OK] link (cabo) ativo\n"
                                           : "[--] link sem sinal: confira o cabo\n");
    uint32_t st = dhcp_ler_status();
    if (st == 3 && meu_ip) {
        cat(saida, tam, "[OK] DHCP ip="); cat_ip(saida, tam, meu_ip);
        cat(saida, tam, " gateway="); cat_ip(saida, tam, fyd_ip_gateway_host());
        cat(saida, tam, " dns="); cat_ip(saida, tam, fyd_ip_dns_host());
        cat(saida, tam, "\n");
    } else cat(saida, tam, "[--] DHCP ainda sem IP (aguardando oferta do roteador)\n");
    uint32_t gw = fyd_ip_gateway_host();
    cat(saida, tam, gw && arp_buscar(gw) ? "[OK] ARP do gateway respondido\n"
                                         : "[--] ARP do gateway ainda nao respondido\n");
    cat(saida, tam, fyd_net_estado);
    cat(saida, tam, "\nLocal: digite o IP do firewall no Fydelis-Web (HTTP). Publico: digite o nome do site (HTTPS).");
}
void fyd_internet_tick(void) {
    static uint8_t quadro[1600];
    static uint32_t dhcp_st_ant = 99;
    static uint64_t dhcp_desde = 0;
    uint32_t dhcp_st = dhcp_ler_status();
    if (dhcp_st != dhcp_st_ant) {
        dhcp_st_ant = dhcp_st;
        dhcp_desde = timer_ler_ticks();
        serial("INTERNET DHCP estado=");
        { char b[2]; b[0] = (char)('0' + (dhcp_st % 10)); b[1] = 0; serial(b); }
        if (dhcp_st == 3) {
            serial(" ip="); serial_ip(meu_ip);
            serial(" gw="); serial_ip(fyd_ip_gateway_host());
            serial(" dns="); serial_ip(fyd_ip_dns_host());
        }
        serial("\n");
    }
    if (dhcp_st == 1 || dhcp_st == 2) {
        /* DHCP le o quadro direto da NIC: nao drenar RX nesta fase.
           Sem oferta/ACK em 15 s, recomeca o DISCOVER (rede real
           pode perder o primeiro pacote). */
        if (timer_ler_ticks() - dhcp_desde > 1500) {
            serial("INTERNET DHCP sem resposta: novo DISCOVER\n");
            { volatile uint32_t *mm = (volatile uint32_t *)(uintptr_t)e1000_mmio_base;
              char b[16];
              const char *nomes[6] = {"CTRL=","STATUS=","RCTL=","RDH=","RDT=","RDBAL="};
              uint32_t offs[6] = {0,8,0x100,0x2810,0x2818,0x2800};
              for (int i = 0; i < 6; i++) {
                  serial(nomes[i]);
                  uint32_t v = mm ? mm[offs[i]/4] : 0;
                  for (int k = 7; k >= 0; k--) {
                      int d = (v >> (k*4)) & 15;
                      b[7-k] = (char)(d < 10 ? '0'+d : 'a'+d-10);
                  }
                  b[8] = ' '; b[9] = 0; serial(b);
              }
              serial("desc0_status=");
              b[0] = (char)('0' + (rx_descs[12] % 10)); b[1] = 0; serial(b);
              serial(" rx_cur=");
              b[0] = (char)('0' + (rx_cur_idx % 10)); b[1] = 0; serial(b);
              serial("\n"); }
            dhcp_cliente_resetar();
            dhcp_cliente_iniciar();
            dhcp_st_ant = 99;
            return;
        }
        for (int i = 0; i < 8; i++) dhcp_cliente_processar();
        return;
    }
    for (int i = 0; i < 24; i++) {
        uint64_t n = rx_processa(quadro);
        if (!n) break;
        rx_quadro(quadro, (int)n);
    }
    dns_tick();
    http_tick();
    teste_tick();
    if (!fyd_teste_auto && dhcp_ler_status() == 3 && meu_ip &&
        fyd_ip_dns_host() && rede_ler_status_link()) {
        fyd_teste_auto = 1;
        fyd_internet_testar();
    }
}
