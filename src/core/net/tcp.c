#include "tcp.h"
#include "core/fyd_internet.h"
extern uint64_t timer_ler_ticks(void);

/* ==== LIGAR às funções e variáveis globais do driver de rede (rede.asm) ==== */
extern void     tx_pacote(const uint8_t *frame, uint64_t len);
extern uint32_t meu_ip;        /* IPv4 local configurado no rede.asm */
extern uint8_t  mac_addr[6];   /* Endereço MAC da E1000 */

#define PROTO_TCP 6
#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10

#define TCP_RETRANS_TICKS 100 /* timer 100Hz: 1 segundo */
#define TCP_MAX_RETRANS   5

static tcp_conn_t conexoes[8];
static uint16_t prox_porta_efemera = 49152;

static uint16_t htons(uint16_t v) {
    return (uint16_t)((v << 8) | (v >> 8));
}

static uint16_t ntohs(uint16_t v) {
    return htons(v);
}

static uint32_t htonl(uint32_t v) {
    return ((v & 0x000000FFU) << 24) |
           ((v & 0x0000FF00U) << 8)  |
           ((v & 0x00FF0000U) >> 8)  |
           ((v & 0xFF000000U) >> 24);
}

static uint32_t ntohl(uint32_t v) {
    return htonl(v);
}

static uint16_t tcp_prox_porto(void) {
    uint16_t p = prox_porta_efemera++;
    if (prox_porta_efemera < 49152) prox_porta_efemera = 49152;
    return p; /* armazenado em host-order na struct */
}

static uint16_t cksum(const uint16_t *d, int len) {
    uint32_t s = 0;
    while (len > 1) { s += *d++; len -= 2; }
    if (len) s += *(const uint8_t *)d;
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return (uint16_t)~s;
}

/* Pseudo-header IPv4 para checksum TCP (seg já está em network byte order) */
static uint16_t cksum_tcp(uint32_t ip_src_be, uint32_t ip_dst_be,
                          const uint8_t *seg, int seg_len) {
    uint32_t total = 0;
    const uint16_t *s1 = (const uint16_t *)&ip_src_be;
    const uint16_t *s2 = (const uint16_t *)&ip_dst_be;
    total += s1[0] + s1[1];
    total += s2[0] + s2[1];
    total += htons(PROTO_TCP);
    total += htons((uint16_t)seg_len);

    const uint16_t *p = (const uint16_t *)seg;
    int n = seg_len;
    while (n > 1) { total += *p++; n -= 2; }
    if (n) total += *(const uint8_t *)p;
    while (total >> 16) total = (total & 0xFFFF) + (total >> 16);
    return (uint16_t)~total;
}

/* Encapsula em IPv4 com ARP de verdade (MAC do destino ou gateway).
   Retorno -2 = ARP pendente; a retransmissao tenta de novo. */
static int ip_enviar(uint32_t ip_dest_be, uint8_t proto,
                      const uint8_t *payload, int len) {
    uint32_t ip_host = ((ip_dest_be & 0xFF) << 24) |
                       ((ip_dest_be & 0xFF00) << 8) |
                       ((ip_dest_be >> 8) & 0xFF00) | (ip_dest_be >> 24);
    return fyd_ip_enviar(ip_host, proto, payload, len);
}

/* Cabeçalho TCP: 20 bytes (sem opções) */
typedef struct __attribute__((packed)) {
    uint16_t porta_src, porta_dst;
    uint32_t seq, ack;
    uint8_t  offset_res;
    uint8_t  flags;
    uint16_t janela, checksum, urgente;
} tcp_hdr_t;

static void tcp_enviar_segmento(tcp_conn_t *c, uint8_t flags,
                                const uint8_t *payload, int plen) {
    uint8_t seg[1460 + 24];
    tcp_hdr_t *h = (tcp_hdr_t *)seg;
    int hdr_len = 20;

    uint32_t seq_atual = c->seq_local;
    h->porta_src  = htons(c->porta_local);
    h->porta_dst  = htons(c->porta_remota);
    h->seq        = htonl(seq_atual);
    h->ack        = htonl(c->ack_remoto);
    h->flags      = flags;
    h->janela     = htons(8192);
    h->checksum   = 0;
    h->urgente    = 0;
    if (flags & TCP_FLAG_SYN) {
        /* Opcao MSS=1460: sem ela o servidor assume 536 e o flight
           de certificados TLS chega picado. */
        seg[20] = 2; seg[21] = 4; seg[22] = 0x05; seg[23] = 0xB4;
        hdr_len = 24;
    }
    h->offset_res = (uint8_t)((hdr_len / 4) << 4);

    for (int i = 0; i < plen; i++) seg[hdr_len + i] = payload[i];

    if (flags & (TCP_FLAG_SYN | TCP_FLAG_FIN)) c->seq_local++;
    else c->seq_local += (uint32_t)plen;

    uint32_t ip_src_be = htonl(meu_ip);
    uint32_t ip_dst_be = htonl(c->ip_remoto);
    h->checksum = cksum_tcp(ip_src_be, ip_dst_be, seg, hdr_len + plen);

    if ((flags & (TCP_FLAG_SYN | TCP_FLAG_FIN)) || plen > 0) {
        c->seq_enviada = seq_atual;
        c->seq_confirmar_ate = seq_atual + (uint32_t)plen +
            ((flags & (TCP_FLAG_SYN | TCP_FLAG_FIN)) ? 1 : 0);
        c->buf_envio_len = plen;
        for (int i = 0; i < plen; i++) c->buf_envio[i] = payload[i];
        c->ticks_ultimo_envio = 0;
        c->retransmitindo = 1;
    }

    if (ip_enviar(ip_dst_be, PROTO_TCP, seg, hdr_len + plen) == -2 &&
        ((flags & (TCP_FLAG_SYN | TCP_FLAG_FIN)) || plen > 0)) {
        c->ticks_ultimo_envio = (uint32_t)timer_ler_ticks() - (TCP_RETRANS_TICKS - 10);
        c->tentativas = 0; /* ARP pendente nao conta como falha */
    }
}

/* Entrega bytes em ordem e drena o buffer fora-de-ordem. */
static void tcp_entregar(tcp_conn_t *c, const uint8_t *payload, int plen) {
    if (plen > 0 && c->on_recv) c->on_recv(c->user, payload, plen);
    c->ack_remoto += (uint32_t)plen;
    /* drena OOO contiguo */
    while (c->ooo_len > 0 && c->ooo_seq == c->ack_remoto) {
        int entregar = c->ooo_len;
        static uint8_t tmp[8192];
        for (int i = 0; i < entregar; i++) tmp[i] = c->ooo[i];
        c->ooo_len = 0;
        if (c->on_recv) c->on_recv(c->user, tmp, entregar);
        c->ack_remoto += (uint32_t)entregar;
    }
    if (c->fin_pendente) {
        c->fin_pendente = 0;
        c->ack_remoto++;
        tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
        c->estado = TCP_STATE_CLOSE_WAIT;
        if (c->on_state) c->on_state(c->user, TCP_STATE_CLOSE_WAIT);
        return;
    }
    tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
}
static void tcp_guardar_ooo(tcp_conn_t *c, uint32_t seq,
                            const uint8_t *payload, int plen) {
    /* guarda o trecho que comeca depois do esperado, sem duplicar */
    if (plen <= 0) return;
    int32_t desloc = (int32_t)(seq - c->ack_remoto);
    if (desloc <= 0) return;
    if (c->ooo_len == 0) {
        int take = plen > 8192 ? 8192 : plen;
        /* so guarda se couber a partir do buraco */
        if (desloc + take > 8192 + 8192) return;
        c->ooo_seq = seq;
        for (int i = 0; i < take; i++) c->ooo[i] = payload[i];
        c->ooo_len = take;
        return;
    }
    /* preenche antes do buffer (buraco parcial) */
    if (seq < c->ooo_seq && seq + (uint32_t)plen >= c->ooo_seq) {
        int antes = (int)(c->ooo_seq - seq);
        if (antes + c->ooo_len <= 8192) {
            for (int i = c->ooo_len - 1; i >= 0; i--)
                c->ooo[antes + i] = c->ooo[i];
            int take = plen > antes ? antes : plen;
            for (int i = 0; i < take; i++) c->ooo[i] = payload[i];
            c->ooo_seq = seq;
            c->ooo_len += antes;
        }
        return;
    }
    /* estende se contiguo ao fim do buffer */
    if (seq == c->ooo_seq + (uint32_t)c->ooo_len) {
        int take = plen;
        if (c->ooo_len + take > 8192) take = 8192 - c->ooo_len;
        for (int i = 0; i < take; i++) c->ooo[c->ooo_len + i] = payload[i];
        c->ooo_len += take;
    }
    /* sobreposto/duplicado: ignora, retransmissao do par resolve */
}

void tcp_rx_segmento_ip(const uint8_t *pkt, int len, uint32_t ip_origem_host) {
    if (len < 20) return;
    const tcp_hdr_t *h = (const tcp_hdr_t *)pkt;
    uint16_t porta_dst = ntohs(h->porta_dst);
    uint16_t porta_src = ntohs(h->porta_src);

    tcp_conn_t *c = 0;
    for (int i = 0; i < 8; i++) {
        if (conexoes[i].ativa && conexoes[i].porta_local == porta_dst &&
            conexoes[i].porta_remota == porta_src &&
            conexoes[i].ip_remoto == ip_origem_host) {
            c = &conexoes[i];
            break;
        }
    }
    if (!c) return;

    int hdr_len = (h->offset_res >> 4) * 4;
    if (hdr_len < 20 || hdr_len > len) return;
    const uint8_t *payload = pkt + hdr_len;
    int plen = len - hdr_len;
    uint8_t flags = h->flags;
    uint32_t seq = ntohl(h->seq);

    if (flags & TCP_FLAG_RST) {
        c->ativa = 0; c->estado = TCP_STATE_CLOSED;
        if (c->on_state) c->on_state(c->user, TCP_STATE_CLOSED);
        return;
    }
    if ((flags & TCP_FLAG_ACK) && c->retransmitindo) {
        /* so confirma se o ACK cumulativo cobre o que enviamos */
        uint32_t ack = ntohl(h->ack);
        if ((int32_t)(ack - c->seq_confirmar_ate) >= 0) {
            c->retransmitindo = 0;
            c->tentativas = 0;
        }
    }

    switch (c->estado) {
    case TCP_STATE_SYN_SENT:
        if ((flags & (TCP_FLAG_SYN | TCP_FLAG_ACK)) == (TCP_FLAG_SYN | TCP_FLAG_ACK)) {
            c->ack_remoto = seq + 1;
            c->estado = TCP_STATE_ESTABLISHED;
            tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
            if (c->on_state) c->on_state(c->user, TCP_STATE_ESTABLISHED);
            if (plen > 0) tcp_entregar(c, payload, plen);
        }
        break;

    case TCP_STATE_ESTABLISHED: {
        int fin = (flags & TCP_FLAG_FIN) != 0;
        if (plen > 0) {
            int32_t desloc = (int32_t)(seq - c->ack_remoto);
            if (desloc == 0) {
                if (fin) c->fin_pendente = 1;
                tcp_entregar(c, payload, plen);
            } else if (desloc > 0) {
                tcp_guardar_ooo(c, seq, payload, plen);
                if (fin) c->fin_pendente = 1;
                tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0); /* dup-ACK */
            } else {
                /* duplicado total/parcial: entrega so a parte nova */
                int ja = -desloc;
                if (ja < plen) {
                    if (fin) c->fin_pendente = 1;
                    tcp_entregar(c, payload + ja, plen - ja);
                } else {
                    tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
                }
            }
        } else if (fin) {
            if (seq == c->ack_remoto) {
                c->ack_remoto++;
                tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
                c->estado = TCP_STATE_CLOSE_WAIT;
                if (c->on_state) c->on_state(c->user, TCP_STATE_CLOSE_WAIT);
            } else {
                c->fin_pendente = 1;
                tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
            }
        }
        break;
    }

    case TCP_STATE_FIN_WAIT:
        if (flags & TCP_FLAG_FIN) {
            c->ack_remoto++;
            tcp_enviar_segmento(c, TCP_FLAG_ACK, 0, 0);
            c->estado = TCP_STATE_CLOSED;
            c->ativa = 0;
            if (c->on_state) c->on_state(c->user, TCP_STATE_CLOSED);
        }
        break;
    }
}

int tcp_connect(uint32_t ip, uint16_t porta, tcp_recv_cb cb_recv,
                tcp_state_cb cb_state, void *user) {
    tcp_conn_t *c = 0;
    int idx = -1;
    for (int i = 0; i < 8; i++) {
        if (!conexoes[i].ativa) {
            c = &conexoes[i];
            idx = i;
            break;
        }
    }
    if (!c) return -1;

    c->ip_remoto      = ip;
    c->porta_remota   = porta;
    c->porta_local    = tcp_prox_porto();
    c->seq_local      = 1000 + (uint32_t)(timer_ler_ticks() * 2654435761ULL >> 16);
    c->ack_remoto     = 0;
    c->estado         = TCP_STATE_SYN_SENT;
    c->ativa          = 1;
    c->retransmitindo = 0;
    c->tentativas     = 0;
    c->ooo_len        = 0;
    c->fin_pendente   = 0;
    c->on_recv        = cb_recv;
    c->on_state       = cb_state;
    c->user           = user;

    tcp_enviar_segmento(c, TCP_FLAG_SYN, 0, 0);
    return idx;
}

tcp_conn_t *tcp_obter_conn(int idx) {
    if (idx < 0 || idx >= 8 || !conexoes[idx].ativa) return 0;
    return &conexoes[idx];
}

int tcp_pronto_enviar(tcp_conn_t *c) {
    return c && c->ativa && c->estado == TCP_STATE_ESTABLISHED &&
           !c->retransmitindo;
}
int tcp_send(tcp_conn_t *c, const uint8_t *dados, int len) {
    if (!c || c->estado != TCP_STATE_ESTABLISHED) return -1;
    if (len < 0 || len > 1460) return -1;
    if (c->retransmitindo) return -1;
    tcp_enviar_segmento(c, TCP_FLAG_ACK | TCP_FLAG_PSH, dados, len);
    return 0;
}

void tcp_close(tcp_conn_t *c) {
    if (!c) return;
    if (c->estado == TCP_STATE_ESTABLISHED) {
        tcp_enviar_segmento(c, TCP_FLAG_FIN | TCP_FLAG_ACK, 0, 0);
    }
    c->estado = TCP_STATE_FIN_WAIT;
}

void tcp_tick(void) {
    for (int i = 0; i < 8; i++) {
        tcp_conn_t *c = &conexoes[i];
        if (!c->ativa || !c->retransmitindo) continue;
        /* ticks_ultimo_envio guarda o instante (timer 100Hz) */
        uint64_t agora = timer_ler_ticks();
        if (c->ticks_ultimo_envio == 0) { c->ticks_ultimo_envio = (uint32_t)agora; continue; }
        if (agora - c->ticks_ultimo_envio > TCP_RETRANS_TICKS) {
            c->ticks_ultimo_envio = (uint32_t)agora;
            if (++c->tentativas > 10) {
                c->ativa = 0; c->estado = TCP_STATE_CLOSED;
                if (c->on_state) c->on_state(c->user, TCP_STATE_CLOSED);
                continue;
            }
            uint8_t flags = TCP_FLAG_ACK;
            if (c->estado == TCP_STATE_SYN_SENT) flags = TCP_FLAG_SYN;
            else if (c->estado == TCP_STATE_FIN_WAIT) flags |= TCP_FLAG_FIN;
            else if (c->buf_envio_len > 0) flags |= TCP_FLAG_PSH;

            c->seq_local = c->seq_enviada;
            tcp_enviar_segmento(c, flags, c->buf_envio, c->buf_envio_len);
        }
    }
}
