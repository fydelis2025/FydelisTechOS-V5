/* Cliente HTTP/HTTPS do FydelisTechOS (fyd_): DNS de verdade, porta
   na URL, redirecionamento http<->https, chunked, TLS 1.3 real
   (fyd_tls) e erro claro por etapa (DNS/TCP/TLS/HTTP).
   Autor: Adiel Santos Fontes. */
#include "core/net/tcp.h"
#include "core/http.h"
#include "core/fyd_internet.h"
#include "core/fyd_tls.h"
#include <stdint.h>
#include <stddef.h>

extern uint64_t timer_ler_ticks(void);

#define HTTP_BUF_SIZE 16384
enum { H_IDLE, H_DNS, H_CONNECT, H_HEADERS, H_BODY, H_ERRO, H_OK };

static struct {
    int estado;
    tcp_conn_t *conn;
    char host[96];
    char caminho[160];
    uint16_t porta;
    uint32_t ip;
    char resposta[HTTP_BUF_SIZE];
    int resp_len, corpo_offset, content_length, codigo, chunked;
    int redirecionamentos;
    uint64_t inicio_ticks;
    char erro[128];
    int https;
    int tls_iniciado;
    int pedido_enviado;
    uint8_t fila_envio[16384];
    int fila_len;
} req;
extern int64_t fs_ler_arquivo(const char *caminho, void *buf, uint64_t max);
static uint8_t fyd_raiz_dono[8192];
static int fyd_raiz_dono_len = -1; /* -1 nao lida ainda */

static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static int comeca(const char *s, const char *p) {
    /* esquema nao diferencia maiusculas: HTTPS:// abre igual a https:// */
    size_t i = 0;
    while (p[i]) {
        char a = s[i], b = p[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return 0;
        i++;
    }
    return 1;
}
static void serial_log(const char *s) {
    for (int i = 0; s && s[i]; i++) {
        uint8_t st;
        do { __asm__ volatile("inb %1,%0" : "=a"(st) : "Nd"((uint16_t)0x3FD)); }
        while ((st & 0x20) == 0);
        __asm__ volatile("outb %0,%1" :: "a"((uint8_t)s[i]), "Nd"((uint16_t)0x3F8));
    }
}
static void falhar(const char *msg) {
    req.estado = H_ERRO;
    cp(req.erro, msg, sizeof(req.erro));
    serial_log("WEB ERRO "); serial_log(req.host);
    serial_log(" "); serial_log(msg); serial_log("\n");
}
static uint32_t ip_literal(const char *host) {
    uint32_t ip = 0; int parte = 0, val = 0, digitos = 0;
    for (int i = 0; ; i++) {
        char ch = host[i];
        if (ch >= '0' && ch <= '9') { val = val * 10 + (ch - '0'); digitos++; }
        else if (ch == '.' || ch == 0) {
            if (!digitos || val > 255) return 0;
            ip = (ip << 8) | (uint32_t)val; parte++; val = 0; digitos = 0;
            if (!ch) break;
        } else return 0;
    }
    return parte == 4 ? ip : 0;
}

/* ---------- HTTPS: aleatoriedade, relogio e fila de envio ---------- */
/* RDRAND so depois do CPUID: em CPU/VM sem o recurso, executar a
   instrucao e #UD (kernel panic do teste de Adiel em 2027-01-01). */
static int fyd_cpu_suporta_rdrand(void) {
    uint32_t eax, ebx, ecx, edx;
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                     : "a"(1), "c"(0));
    return (ecx & (1u << 30)) != 0;
}
static void fyd_aleatorio(uint8_t *saida, int len) {
    int feito = 0;
    int tem_rdrand = fyd_cpu_suporta_rdrand();
    while (feito < len) {
        uint64_t r = 0; uint8_t ok = 0;
        if (tem_rdrand)
            __asm__ volatile("rdrand %0; setc %1" : "=r"(r), "=qm"(ok));
        if (!ok) {
            /* sem RDRAND: mistura TSC + ticks (documentado em HTTPS.md) */
            uint64_t tsc;
            __asm__ volatile("rdtsc" : "=A"(tsc));
            static uint64_t contador = 0x9E3779B97F4A7C15ULL;
            contador += 0x517CC1B727220A95ULL;
            r = tsc ^ contador ^ (timer_ler_ticks() << 21);
            r ^= r >> 33; r *= 0xff51afd7ed558ccdULL; r ^= r >> 33;
        }
        for (int i = 0; i < 8 && feito < len; i++)
            saida[feito++] = (uint8_t)(r >> (i * 8));
    }
}
static uint8_t fyd_cmos(uint8_t reg) {
    __asm__ volatile("outb %0,$0x70" :: "a"(reg));
    uint8_t v; __asm__ volatile("inb $0x71,%0" : "=a"(v));
    return v;
}
static uint64_t fyd_tempo_epoch(void) {
    /* RTC CMOS tratado como UTC (documentado); ano 20xx */
    while (fyd_cmos(0x0A) & 0x80) { }
    uint8_t regb = fyd_cmos(0x0B);
    int binario = (regb & 0x04) != 0;
    #define LER(reg) (binario ? fyd_cmos(reg) : \
        (uint8_t)(((fyd_cmos(reg) >> 4) * 10) + (fyd_cmos(reg) & 0x0F)))
    int seg = LER(0x00), min = LER(0x02), hora = LER(0x04);
    int dia = LER(0x07), mes = LER(0x08), ano = 2000 + LER(0x09);
    #undef LER
    if (!(regb & 0x02) && (hora & 0x80)) hora = ((hora & 0x7F) + 12) % 24;
    else hora &= 0x7F;
    if (mes < 1 || mes > 12 || dia < 1 || dia > 31) return 0;
    int y = mes <= 2 ? ano - 1 : ano;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int mp = (mes + 9) % 12;
    int doy = (153 * mp + 2) / 5 + dia - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    uint64_t dias = (uint64_t)(era * 146097 + doe - 719468);
    return dias * 86400ULL + (uint64_t)hora * 3600 +
           (uint64_t)min * 60 + (uint64_t)seg;
}
static void http_on_recv_claro(const uint8_t *dados, int len);
static int tls_enviar_cb(void *ctx, const uint8_t *dados, int len) {
    (void)ctx;
    if (req.fila_len + len > (int)sizeof(req.fila_envio)) return -1;
    for (int i = 0; i < len; i++) req.fila_envio[req.fila_len++] = dados[i];
    return 0;
}
static void tls_receber_cb(void *ctx, const uint8_t *dados, int len) {
    (void)ctx;
    http_on_recv_claro(dados, len);
}
static void bombear_fila(void) {
    while (req.fila_len > 0 && req.conn && tcp_pronto_enviar(req.conn)) {
        int take = req.fila_len > 1460 ? 1460 : req.fila_len;
        if (tcp_send(req.conn, req.fila_envio, take) != 0) break;
        int resto = req.fila_len - take;
        for (int i = 0; i < resto; i++) req.fila_envio[i] = req.fila_envio[take + i];
        req.fila_len = resto;
    }
}
static void enviar_pedido_http(void) {
    char r[640]; int n = 0;
    const char *partes[5] = { "GET /", req.caminho,
        " HTTP/1.1\r\nHost: ", req.host,
        "\r\nConnection: close\r\nUser-Agent: Fydelis-Web/1.0\r\n"
        "Accept: text/html,text/plain\r\n\r\n" };
    for (int k = 0; k < 5; k++)
        for (int i = 0; partes[k][i] && n < (int)sizeof(r) - 1; i++)
            r[n++] = partes[k][i];
    req.pedido_enviado = 1;
    req.estado = H_HEADERS;
    req.inicio_ticks = timer_ler_ticks();
    if (req.https) {
        if (fyd_tls_enviar_app((const uint8_t *)r, n) != 0) {
            char msg[128]; cp(msg, "TLS: ", sizeof(msg));
            size_t p = ln(msg); cp(msg + p, fyd_tls_erro(), sizeof(msg) - p);
            falhar(msg);
        }
    } else if (!req.conn || tcp_send(req.conn, (const uint8_t *)r, n) != 0) {
        falhar("TCP: falha ao enviar pedido HTTP");
    }
}
static void iniciar_tls(void) {
    if (fyd_raiz_dono_len < 0) {
        int64_t n = fs_ler_arquivo("/fyd/seguranca/raiz.der",
                                   fyd_raiz_dono, sizeof(fyd_raiz_dono));
        fyd_raiz_dono_len = n > 0 ? (int)n : 0;
        serial_log("TLS raiz do dono bytes=");
        { char num[8]; int v = fyd_raiz_dono_len, i = 0;
          char tmp[8]; int t = 0;
          if (!v) tmp[t++] = '0';
          while (v) { tmp[t++] = (char)('0' + v % 10); v /= 10; }
          while (t) num[i++] = tmp[--t];
          num[i] = 0; serial_log(num); }
        serial_log("\n");
    }
    FydTlsConfig cfg;
    cfg.host = req.host;
    cfg.enviar = tls_enviar_cb;
    cfg.receber = tls_receber_cb;
    cfg.ctx = 0;
    cfg.aleatorio = fyd_aleatorio;
    cfg.tempo = fyd_tempo_epoch;
    cfg.raiz_extra_der = fyd_raiz_dono_len ? fyd_raiz_dono : 0;
    cfg.raiz_extra_tam = fyd_raiz_dono_len;
    req.tls_iniciado = 1;
    if (fyd_tls_iniciar(&cfg) != 0) {
        char msg[128]; cp(msg, "TLS: ", sizeof(msg));
        size_t p = ln(msg); cp(msg + p, fyd_tls_erro(), sizeof(msg) - p);
        falhar(msg);
    }
}

static void http_on_recv(void *user, const uint8_t *dados, int len);
static void http_on_state(void *user, int estado);
int http_get_interno(const char *url, int manter_redir);
static int conectar_real(void) {
    req.estado = H_CONNECT;
    req.inicio_ticks = timer_ler_ticks();
    int idx = tcp_connect(req.ip, req.porta, http_on_recv, http_on_state, 0);
    if (idx < 0) { falhar("sem conexao TCP livre"); return -1; }
    req.conn = tcp_obter_conn(idx);
    if (!req.conn) { falhar("conexao TCP nao registrada"); return -1; }
    return 0;
}
static void finalizar(void) {
    if ((req.codigo == 301 || req.codigo == 302 ||
         req.codigo == 307 || req.codigo == 308) &&
        req.redirecionamentos < 3 && req.corpo_offset > 0) {
        const char *loc = 0;
        for (int i = 0; i + 9 < req.corpo_offset; i++) {
            const char *nome = "location:";
            int j = 0;
            while (nome[j] && (req.resposta[i + j] | 32) == nome[j]) j++;
            if (!nome[j]) { loc = req.resposta + i + j; break; }
        }
        if (loc) {
            while (*loc == ' ') loc++;
            char url[256]; int n = 0;
            while (loc[n] && loc[n] != '\r' && loc[n] != '\n' && n < 255) {
                url[n] = loc[n]; n++;
            }
            url[n] = 0;
            req.redirecionamentos++;
            if (url[0] == '/') {
                /* redirecionamento relativo: mesmo esquema/host */
                char completo[320]; int m = 0;
                const char *esq = req.https ? "https://" : "http://";
                for (int i = 0; esq[i] && m < 319; i++) completo[m++] = esq[i];
                for (int i = 0; req.host[i] && m < 319; i++) completo[m++] = req.host[i];
                for (int i = 0; url[i] && m < 319; i++) completo[m++] = url[i];
                completo[m] = 0;
                http_get_interno(completo, 1);
            } else {
                http_get_interno(url, 1);
            }
            return;
        }
    }
    if (req.chunked && req.corpo_offset > 0) {
        char *src = req.resposta + req.corpo_offset;
        int disp = req.resp_len - req.corpo_offset;
        int leitura = 0, escrita = 0;
        while (leitura < disp) {
            int tam = 0, leu = 0;
            while (leitura < disp && src[leitura] != '\r' &&
                   src[leitura] != '\n' && src[leitura] != ';') {
                char c = src[leitura++];
                tam <<= 4;
                if (c >= '0' && c <= '9') tam |= c - '0';
                else if (c >= 'a' && c <= 'f') tam |= c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') tam |= c - 'A' + 10;
                leu = 1;
            }
            while (leitura < disp && src[leitura] != '\n') leitura++;
            if (leitura < disp) leitura++;
            if (!leu || tam == 0) break;
            for (int i = 0; i < tam && leitura < disp; i++)
                src[escrita++] = src[leitura++];
            while (leitura < disp && (src[leitura] == '\r' ||
                                      src[leitura] == '\n')) leitura++;
        }
        req.resp_len = req.corpo_offset + escrita;
        req.resposta[req.resp_len] = 0;
    }
    /* HTML cru preservado: quem renderiza e o Fydelis-Web;
       codigo-fonte so aparece no modo Ver fonte. */
    req.estado = H_OK;
    serial_log("WEB OK "); serial_log(req.https ? "https://" : "http://");
    serial_log(req.host); serial_log(" codigo=");
    { char num[4]; num[0] = (char)('0' + (req.codigo / 100) % 10);
      num[1] = (char)('0' + (req.codigo / 10) % 10);
      num[2] = (char)('0' + req.codigo % 10); num[3] = 0;
      serial_log(num); }
    serial_log("\n");
}
static void http_on_state(void *user, int estado) {
    (void)user;
    if (estado == TCP_STATE_ESTABLISHED) {
        if (req.https) {
            req.estado = H_HEADERS; /* handshake TLS em andamento */
            req.inicio_ticks = timer_ler_ticks();
            iniciar_tls();
            bombear_fila();
        } else {
            enviar_pedido_http();
        }
    } else if (estado == TCP_STATE_CLOSE_WAIT || estado == TCP_STATE_CLOSED) {
        if (req.estado == H_OK || req.estado == H_ERRO) return;
        if (req.resp_len > 0 && req.corpo_offset > 0) finalizar();
        else if (req.estado == H_CONNECT)
            falhar("TCP: conexao recusada ou sem resposta do servidor");
        else falhar(req.https && !req.pedido_enviado ?
                   "TLS: servidor fechou durante o handshake" :
                   "HTTP: servidor fechou sem responder");
    }
}
static int buscar_cabecalho(const char *nome, char *saida, size_t tam) {
    size_t nl = ln(nome);
    for (int i = 0; i + (int)nl < req.corpo_offset; i++) {
        size_t j = 0;
        while (j < nl && (req.resposta[i + j] | 32) == (nome[j] | 32)) j++;
        if (j == nl) {
            const char *v = req.resposta + i + nl;
            while (*v == ' ') v++;
            size_t n = 0;
            while (v[n] && v[n] != '\r' && v[n] != '\n' && n + 1 < tam) {
                saida[n] = v[n]; n++;
            }
            saida[n] = 0;
            return 0;
        }
    }
    return -1;
}
static void http_on_recv(void *user, const uint8_t *dados, int len) {
    (void)user;
    if (req.https) {
        if (fyd_tls_alimentar(dados, len) != 0) {
            char msg[128]; cp(msg, "TLS: ", sizeof(msg));
            size_t p = ln(msg); cp(msg + p, fyd_tls_erro(), sizeof(msg) - p);
            falhar(msg);
            return;
        }
        bombear_fila();
        if (fyd_tls_estado() == 2 && !req.pedido_enviado)
            enviar_pedido_http();
        bombear_fila();
        return;
    }
    http_on_recv_claro(dados, len);
}
static void http_on_recv_claro(const uint8_t *dados, int len) {
    for (int i = 0; i < len && req.resp_len < HTTP_BUF_SIZE - 1; i++)
        req.resposta[req.resp_len++] = (char)dados[i];
    req.resposta[req.resp_len] = 0;
    req.inicio_ticks = timer_ler_ticks();
    if (!req.corpo_offset) {
        for (int i = 0; i + 3 < req.resp_len; i++) {
            if (req.resposta[i] == '\r' && req.resposta[i + 1] == '\n' &&
                req.resposta[i + 2] == '\r' && req.resposta[i + 3] == '\n') {
                req.corpo_offset = i + 4;
                req.estado = H_BODY;
                break;
            }
        }
        if (req.corpo_offset) {
            for (int i = 0; i + 3 < req.corpo_offset; i++) {
                if (req.resposta[i] == ' ' &&
                    req.resposta[i + 1] >= '0' && req.resposta[i + 1] <= '9') {
                    req.codigo = (req.resposta[i + 1] - '0') * 100 +
                                 (req.resposta[i + 2] - '0') * 10 +
                                 (req.resposta[i + 3] - '0');
                    break;
                }
            }
            char valor[64];
            if (buscar_cabecalho("Content-Length:", valor, sizeof(valor)) == 0) {
                req.content_length = 0;
                for (int i = 0; valor[i] >= '0' && valor[i] <= '9'; i++)
                    req.content_length = req.content_length * 10 + valor[i] - '0';
            }
            if (buscar_cabecalho("Transfer-Encoding:", valor, sizeof(valor)) == 0) {
                for (int i = 0; valor[i]; i++)
                    if ((valor[i] | 32) == 'c') req.chunked = 1;
            }
        }
    }
    if (req.corpo_offset && !req.chunked && req.content_length >= 0 &&
        req.resp_len - req.corpo_offset >= req.content_length) {
        finalizar();
        if (req.conn && req.estado == H_OK) tcp_close(req.conn);
    }
}
void http_reset(void) {
    if (req.conn && req.conn->ativa) tcp_close(req.conn);
    req.estado = H_IDLE; req.conn = 0; req.resp_len = 0;
    req.corpo_offset = 0; req.content_length = -1; req.codigo = 0;
    req.chunked = 0; req.redirecionamentos = 0; req.erro[0] = 0;
    req.resposta[0] = 0;
    req.https = 0; req.tls_iniciado = 0; req.pedido_enviado = 0;
    req.fila_len = 0;
}
int http_estado(void) {
    if (req.estado == H_IDLE) return 0;
    if (req.estado == H_DNS || req.estado == H_CONNECT ||
        req.estado == H_HEADERS) return 1;
    if (req.estado == H_BODY) return 2;
    if (req.estado == H_OK) return 3;
    return -1;
}
const char *http_corpo(void) {
    if (req.corpo_offset > 0 && req.corpo_offset <= req.resp_len)
        return req.resposta + req.corpo_offset;
    return req.resposta;
}
int http_corpo_len(void) {
    if (req.corpo_offset > 0 && req.corpo_offset <= req.resp_len)
        return req.resp_len - req.corpo_offset;
    return req.resp_len;
}
int http_codigo(void) { return req.codigo; }
const char *http_erro_msg(void) {
    return req.erro[0] ? req.erro : "erro de rede";
}
int http_get_interno(const char *url, int manter_redir) {
    int redir = manter_redir ? req.redirecionamentos : 0;
    http_reset();
    req.redirecionamentos = redir;
    while (url && (*url == ' ' || *url == '\t')) url++;
    if (!url || !url[0]) { falhar("endereco vazio"); return -1; }
    if (comeca(url, "https://")) { req.https = 1; url += 8; }
    else if (comeca(url, "http://")) { req.https = 0; url += 7; }
    else if (comeca(url, "fydelis://")) {
        falhar("pagina interna do navegador");
        return -1;
    } else {
        /* sem esquema: nome publico -> HTTPS; IP local -> HTTP
           (painel do firewall na rede local). Digitar fydelistechos.com.br
           abre o site seguro direto. */
        char host_tmp[96]; int hi2 = 0;
        while (url[hi2] && url[hi2] != '/' && url[hi2] != ':' && hi2 < 95) {
            host_tmp[hi2] = url[hi2]; hi2++;
        }
        host_tmp[hi2] = 0;
        req.https = ip_literal(host_tmp) ? 0 : 1;
    }
    int i = 0, hi = 0;
    while (url[i] && url[i] != '/' && url[i] != ':' && hi < 95)
        req.host[hi++] = url[i++];
    req.host[hi] = 0;
    for (int k = 0; req.host[k]; k++)
        if (req.host[k] >= 'A' && req.host[k] <= 'Z')
            req.host[k] = (char)(req.host[k] + 32);
    req.porta = req.https ? 443 : 80;
    if (url[i] == ':') {
        i++; int porta = 0;
        while (url[i] >= '0' && url[i] <= '9')
            porta = porta * 10 + (url[i++] - '0');
        if (porta > 0 && porta < 65536) req.porta = (uint16_t)porta;
    }
    int ci = 0;
    if (url[i] == '/') i++;
    while (url[i] && ci < 159) req.caminho[ci++] = url[i++];
    req.caminho[ci] = 0;
    if (!req.host[0]) { falhar("endereco sem servidor"); return -1; }
    req.ip = ip_literal(req.host);
    if (req.ip) return conectar_real();
    req.estado = H_DNS;
    req.inicio_ticks = timer_ler_ticks();
    if (fyd_dns_iniciar(req.host) != 0) {
        char msg[96]; cp(msg, "DNS: ", sizeof(msg));
        size_t p = ln(msg); cp(msg + p, fyd_dns_erro(), sizeof(msg) - p);
        falhar(msg);
        return -1;
    }
    return 0;
}
static int fyd_http_geracao = 0;
int http_geracao(void) { return fyd_http_geracao; }
int http_get(const char *url) { fyd_http_geracao++; return http_get_interno(url, 0); }
void http_tick(void) {
    tcp_tick();
    bombear_fila();
    if (req.estado == H_DNS) {
        uint32_t ip = 0;
        int st = fyd_dns_estado(&ip);
        if (st == 0) { req.ip = ip; conectar_real(); }
        else if (st < 0) {
            char msg[96]; cp(msg, "DNS: ", sizeof(msg));
            size_t p = ln(msg); cp(msg + p, fyd_dns_erro(), sizeof(msg) - p);
            falhar(msg);
        }
        return;
    }
    if (req.estado == H_CONNECT || req.estado == H_HEADERS ||
        req.estado == H_BODY) {
        if (timer_ler_ticks() - req.inicio_ticks > 1500) { /* 15s */
            if (req.resp_len > 0 && req.corpo_offset > 0) finalizar();
            else falhar(req.https && !req.pedido_enviado ?
                        "TLS: tempo esgotado no handshake" :
                        "HTTP: tempo esgotado esperando o servidor");
        }
    }
}
