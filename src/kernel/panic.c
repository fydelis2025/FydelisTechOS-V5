#include <stdint.h>
#include "core/fydlog.h"

#define COM1_DATA_PORT   0x3F8U
#define COM1_STATUS_PORT 0x3FDU
#define COM1_THRE_MASK   0x20U

extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;

extern void print_string(const char *s);
extern void print_newline(void);
extern const char*fyd_ultimo_comando(void);

static volatile uint32_t g_panic_em_andamento = 0;

/* Fonte bitmap 8x8 ASCII (0x20..0x7F) embutida para renderizacao independente no Panic */
static const uint8_t panic_font8x8[96][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 0x20 ' ' */
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, /* 0x21 '!' */
    {0x36,0x36,0x00,0x00,0x00,0x00,0x00,0x00}, /* 0x22 '"' */
    {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00}, /* 0x23 '#' */
    {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00}, /* 0x24 '$' */
    {0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00}, /* 0x25 '%' */
    {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00}, /* 0x26 '&' */
    {0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00}, /* 0x27 ''' */
    {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00}, /* 0x28 '(' */
    {0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00}, /* 0x29 ')' */
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* 0x2A '*' */
    {0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00}, /* 0x2B '+' */
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06}, /* 0x2C ',' */
    {0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00}, /* 0x2D '-' */
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00}, /* 0x2E '.' */
    {0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00}, /* 0x2F '/' */
    {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, /* 0x30 '0' */
    {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00}, /* 0x31 '1' */
    {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, /* 0x32 '2' */
    {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00}, /* 0x33 '3' */
    {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, /* 0x34 '4' */
    {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00}, /* 0x35 '5' */
    {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, /* 0x36 '6' */
    {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00}, /* 0x37 '7' */
    {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, /* 0x38 '8' */
    {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00}, /* 0x39 '9' */
    {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00}, /* 0x3A ':' */
    {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06}, /* 0x3B ';' */
    {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00}, /* 0x3C '<' */
    {0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00}, /* 0x3D '=' */
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, /* 0x3E '>' */
    {0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00}, /* 0x3F '?' */
    {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00}, /* 0x40 '@' */
    {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00}, /* 0x41 'A' */
    {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, /* 0x42 'B' */
    {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00}, /* 0x43 'C' */
    {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, /* 0x44 'D' */
    {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00}, /* 0x45 'E' */
    {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, /* 0x46 'F' */
    {0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00}, /* 0x47 'G' */
    {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00}, /* 0x48 'H' */
    {0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 0x49 'I' */
    {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00}, /* 0x4A 'J' */
    {0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00}, /* 0x4B 'K' */
    {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00}, /* 0x4C 'L' */
    {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00}, /* 0x4D 'M' */
    {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00}, /* 0x4E 'N' */
    {0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00}, /* 0x4F 'O' */
    {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00}, /* 0x50 'P' */
    {0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00}, /* 0x51 'Q' */
    {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00}, /* 0x52 'R' */
    {0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00}, /* 0x53 'S' */
    {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 0x54 'T' */
    {0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00}, /* 0x55 'U' */
    {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* 0x56 'V' */
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* 0x57 'W' */
    {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00}, /* 0x58 'X' */
    {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00}, /* 0x59 'Y' */
    {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00}, /* 0x5A 'Z' */
    {0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00}, /* 0x5B '[' */
    {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, /* 0x5C '\' */
    {0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00}, /* 0x5D ']' */
    {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00}, /* 0x5E '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF}, /* 0x5F '_' */
    {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00}, /* 0x60 '`' */
    {0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00}, /* 0x61 'a' */
    {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00}, /* 0x62 'b' */
    {0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00}, /* 0x63 'c' */
    {0x38,0x30,0x30,0x3e,0x33,0x33,0x6E,0x00}, /* 0x64 'd' */
    {0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00}, /* 0x65 'e' */
    {0x1C,0x36,0x06,0x0f,0x06,0x06,0x0F,0x00}, /* 0x66 'f' */
    {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F}, /* 0x67 'g' */
    {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00}, /* 0x68 'h' */
    {0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00}, /* 0x69 'i' */
    {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E}, /* 0x6A 'j' */
    {0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00}, /* 0x6B 'k' */
    {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 0x6C 'l' */
    {0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00}, /* 0x6D 'm' */
    {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00}, /* 0x6E 'n' */
    {0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00}, /* 0x6F 'o' */
    {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F}, /* 0x70 'p' */
    {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78}, /* 0x71 'q' */
    {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00}, /* 0x72 'r' */
    {0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00}, /* 0x73 's' */
    {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00}, /* 0x74 't' */
    {0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00}, /* 0x75 'u' */
    {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* 0x76 'v' */
    {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00}, /* 0x77 'w' */
    {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00}, /* 0x78 'x' */
    {0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F}, /* 0x79 'y' */
    {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00}, /* 0x7A 'z' */
    {0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00}, /* 0x7B '{' */
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, /* 0x7C '|' */
    {0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00}, /* 0x7D '}' */
    {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}, /* 0x7E '~' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}  /* 0x7F DEL */
};

static inline void panic_outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t panic_inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void panic_halt_forever(void) {
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

static void panic_serial_putc(char c) {
    for (int i = 0; i < 10000; i++) {
        if (panic_inb(COM1_STATUS_PORT) & COM1_THRE_MASK) {
            break;
        }
    }
    panic_outb(COM1_DATA_PORT, (uint8_t)c);
}

static void panic_serial_print(const char *s) {
    if (!s) return;
    while (*s) {
        if (*s == '\n') {
            panic_serial_putc('\r');
        }
        panic_serial_putc(*s++);
    }
}

static void panic_console_print(const char *s) {
    if (!s) return;
    print_string(s);
    panic_serial_print(s);
}

static void panic_console_newline(void) {
    print_newline();
    panic_serial_print("\n");
}

static void u64_para_hex(uint64_t val, char *out) {
    static const char hex[] = "0123456789ABCDEF";
    out[0] = '0';
    out[1] = 'x';
    for (int i = 0; i < 16; i++) {
        out[2 + i] = hex[(val >> ((15 - i) * 4)) & 0xFU];
    }
    out[18] = '\0';
}

static void u64_para_dec(uint64_t val, char *out, int tam) {
    if (tam <= 1) {
        if (tam == 1) out[0] = '\0';
        return;
    }

    char tmp[24];
    int pos = 0;
    if (val == 0) {
        tmp[pos++] = '0';
    } else {
        while (val > 0 && pos < (int)sizeof(tmp) - 1) {
            tmp[pos++] = (char)('0' + (val % 10ULL));
            val /= 10ULL;
        }
    }

    int out_pos = 0;
    while (pos > 0 && out_pos + 1 < tam) {
        out[out_pos++] = tmp[--pos];
    }
    out[out_pos] = '\0';
}

static void copiar_str(char *dst, int tam, const char *src) {
    if (tam <= 0) return;
    int i = 0;
    while (src && src[i] != '\0' && i + 1 < tam) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void anexar_str(char *dst, int tam, const char *src) {
    if (tam <= 0 || !src) return;
    int pos = 0;
    while (pos < tam - 1 && dst[pos] != '\0') {
        pos++;
    }
    int i = 0;
    while (src[i] != '\0' && pos + 1 < tam) {
        dst[pos++] = src[i++];
    }
    dst[pos] = '\0';
}

static int fb_valido(void) {
    if (!fb_base || fb_largura == 0 || fb_altura == 0) {
        return 0;
    }
    /* Evita escrever em enderecos nao canonicos ou acima do identity map de 4 GB */
    if ((uintptr_t)fb_base > 0xFFFFFFFFULL) {
        return 0;
    }
    return 1;
}

static void panic_retangulo(int x, int y, int w, int h, uint32_t cor) {
    if (!fb_valido() || w <= 0 || h <= 0) {
        return;
    }

    uint64_t stride = (fb_pitch > 0) ? ((uint64_t)fb_pitch / 4ULL) : (uint64_t)fb_largura;
    int max_w = (int)fb_largura;
    int max_h = (int)fb_altura;

    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < 0 || py >= max_h) {
            continue;
        }
        uint32_t *linha = fb_base + ((uint64_t)py * stride);
        for (int dx = 0; dx < w; dx++) {
            int px = x + dx;
            if (px >= 0 && px < max_w) {
                linha[px] = cor;
            }
        }
    }
}

static void panic_desenhar_char(char c, int x, int y, uint32_t cor) {
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7F) {
        uc = '?';
    }

    const uint8_t *glyph = panic_font8x8[uc - 0x20];
    uint64_t stride = (fb_pitch > 0) ? ((uint64_t)fb_pitch / 4ULL) : (uint64_t)fb_largura;
    int max_w = (int)fb_largura;
    int max_h = (int)fb_altura;

    for (int row = 0; row < 8; row++) {
        int py = y + row;
        if (py < 0 || py >= max_h) continue;

        uint8_t bits = glyph[row];
        uint32_t *linha = fb_base + ((uint64_t)py * stride);

        for (int col = 0; col < 8; col++) {
            if (bits & (1U << col)) {
                int px = x + col;
                if (px >= 0 && px < max_w) {
                    linha[px] = cor;
                }
            }
        }
    }
}

static void panic_texto_seguro(const char *texto, int x, int y, uint32_t cor) {
    if (!fb_valido() || !texto) {
        return;
    }

    int cx = x;
    int cy = y;
    for (int i = 0; texto[i] != '\0'; i++) {
        if (texto[i] == '\n') {
            cx = x;
            cy += 12;
            continue;
        }
        panic_desenhar_char(texto[i], cx, cy, cor);
        cx += 8;
    }
}

static void decodificar_pf_flags(uint64_t err, char *buf, int tam) {
    const char *p  = (err & (1ULL << 0)) ? "PROT" : "NOT_PRES";
    const char *rw = (err & (1ULL << 1)) ? "WRITE" : "READ";
    const char *us = (err & (1ULL << 2)) ? "USER" : "KERNEL";
    const char *id = (err & (1ULL << 4)) ? " | IFETCH" : "";

    copiar_str(buf, tam, "[");
    anexar_str(buf, tam, p);
    anexar_str(buf, tam, " | ");
    anexar_str(buf, tam, rw);
    anexar_str(buf, tam, " | ");
    anexar_str(buf, tam, us);
    anexar_str(buf, tam, id);
    anexar_str(buf, tam, " ]");
}

static void formatar_excecao(
    uint64_t vetor_id,
    char *nome_out, int nome_tam,
    char *log_out,  int log_tam
) {
    const char *mnem = "EXC";
    const char *desc = "EXCECAO DE CPU";
    const char *logd = "Excecao critica de CPU";
    int conhecida = 1;

    switch (vetor_id) {
        case 0:  mnem = "#DE"; desc = "DIVISAO POR ZERO";               logd = "Divisao por zero no kernel"; break;
        case 1:  mnem = "#DB"; desc = "DEBUG / TRAP";                  logd = "Excecao de debug/trap"; break;
        case 2:  mnem = "NMI"; desc = "INTERRUPCAO NAO MASCARAVEL";    logd = "NMI disparada"; break;
        case 3:  mnem = "#BP"; desc = "BREAKPOINT";                    logd = "Breakpoint int3"; break;
        case 4:  mnem = "#OF"; desc = "OVERFLOW";                      logd = "Overflow INTO"; break;
        case 5:  mnem = "#BR"; desc = "BOUND RANGE EXCEEDED";          logd = "Limite de faixa excedido"; break;
        case 6:  mnem = "#UD"; desc = "INSTRUCAO INVALIDA / UNDEFINED";logd = "Opcode invalido ou nao suportado"; break;
        case 7:  mnem = "#NM"; desc = "DISPOSITIVO NAO DISPONIVEL";    logd = "FPU/SSE/MMX indisponivel ou CR0.TS"; break;
        case 8:  mnem = "#DF"; desc = "FALHA DUPLA / DOUBLE FAULT";    logd = "Falha dupla de pilha/IDT"; break;
        case 9:  mnem = "CSO"; desc = "COPROCESSOR SEGMENT OVERRUN";   logd = "Coprocessor segment overrun"; break;
        case 10: mnem = "#TS"; desc = "TSS INVALIDO";                  logd = "Task State Segment invalido"; break;
        case 11: mnem = "#NP"; desc = "SEGMENTO NAO PRESENTE";         logd = "Segmento/descritor nao presente"; break;
        case 12: mnem = "#SS"; desc = "FALHA DE PILHA / STACK FAULT";  logd = "Falha de segmento de pilha"; break;
        case 13: mnem = "#GP"; desc = "FALHA DE PROTECAO GERAL";       logd = "Violacao de protecao geral"; break;
        case 14: mnem = "#PF"; desc = "FALHA DE PAGINA / PAGE FAULT";  logd = "Acesso a pagina nao mapeada"; break;
        case 15: mnem = "RSV"; desc = "VETOR RESERVADO (15)";          logd = "Vetor reservado 15"; break;
        case 16: mnem = "#MF"; desc = "FALHA X87 FPU";                 logd = "Erro matematico x87 FPU"; break;
        case 17: mnem = "#AC"; desc = "FALHA DE ALINHAMENTO";          logd = "Acesso desalinhado na memoria"; break;
        case 18: mnem = "#MC"; desc = "MACHINE CHECK";                 logd = "Erro critico de hardware (#MC)"; break;
        case 19: mnem = "#XM"; desc = "EXCECAO SIMD / SSE";            logd = "Excecao de ponto flutuante SIMD"; break;
        case 20: mnem = "#VE"; desc = "VIRTUALIZATION EXCEPTION";      logd = "Excecao de virtualizacao (#VE)"; break;
        case 21: mnem = "#CP"; desc = "CONTROL PROTECTION";            logd = "Violacao de protecao de controle"; break;
        case 28: mnem = "#HV"; desc = "HYPERVISOR INJECTION";          logd = "Injecao de hipervisor (#HV)"; break;
        case 29: mnem = "#VC"; desc = "VMM COMMUNICATION";             logd = "Comunicacao VMM (#VC)"; break;
        case 30: mnem = "#SX"; desc = "SECURITY EXCEPTION";            logd = "Excecao de seguranca (#SX)"; break;
        default:
            conhecida = 0;
            mnem = "VEC";
            desc = "EXCECAO / VETOR DE CPU";
            logd = "Vetor de excecao/interrupcao nao tratado";
            break;
    }

    char dec_buf[24];
    char hex_buf[20];
    u64_para_dec(vetor_id, dec_buf, sizeof(dec_buf));
    u64_para_hex(vetor_id, hex_buf);

    copiar_str(nome_out, nome_tam, mnem);
    anexar_str(nome_out, nome_tam, " - ");
    anexar_str(nome_out, nome_tam, desc);
    if (!conhecida) {
        anexar_str(nome_out, nome_tam, " [NAO MAPEADA]");
    }
    anexar_str(nome_out, nome_tam, " (Vetor ");
    anexar_str(nome_out, nome_tam, dec_buf);
    anexar_str(nome_out, nome_tam, " / ");
    anexar_str(nome_out, nome_tam, hex_buf);
    anexar_str(nome_out, nome_tam, ")");

    copiar_str(log_out, log_tam, "PANIC ");
    anexar_str(log_out, log_tam, mnem);
    anexar_str(log_out, log_tam, " [vet=");
    anexar_str(log_out, log_tam, dec_buf);
    anexar_str(log_out, log_tam, "]: ");
    anexar_str(log_out, log_tam, logd);
}

void kernel_panic_handler(
    uint64_t vetor_id,
    uint64_t error_code,
    uint64_t rip,
    uint64_t cr2,
    uint64_t rsp_orig,
    const uint64_t *regs
) {
    /* Evita reentrada e cascata caso ocorra falha dentro do handler */
    if (g_panic_em_andamento) {
        panic_serial_print("\n[PANIC REENTRANTE - PARADA IMEDIATA]\n");
        panic_halt_forever();
    }
    g_panic_em_andamento = 1;

    char nome_exc[128];
    char log_msg[128];
    formatar_excecao(vetor_id, nome_exc, sizeof(nome_exc), log_msg, sizeof(log_msg));

    char hex_rip[20], hex_cr2[20], hex_err[20], hex_rsp[20], hex_vec[20], dec_vec[24];
    u64_para_hex(rip, hex_rip);
    u64_para_hex(cr2, hex_cr2);
    u64_para_hex(error_code, hex_err);
    u64_para_hex(rsp_orig, hex_rsp);
    u64_para_hex(vetor_id, hex_vec);
    u64_para_dec(vetor_id, dec_vec, sizeof(dec_vec));

    char detalhe_info[64];
    detalhe_info[0] = '\0';
    if (vetor_id == 14) {
        decodificar_pf_flags(error_code, detalhe_info, sizeof(detalhe_info));
    } else {
        copiar_str(detalhe_info, sizeof(detalhe_info), "Vetor: ");
        anexar_str(detalhe_info, sizeof(detalhe_info), dec_vec);
        anexar_str(detalhe_info, sizeof(detalhe_info), " (");
        anexar_str(detalhe_info, sizeof(detalhe_info), hex_vec);
        anexar_str(detalhe_info, sizeof(detalhe_info), ")");
    }

    /* 1. Saida no console texto e serial COM1 (funciona mesmo sem framebuffer) */
    panic_console_newline();
    panic_console_print("================ [ FYDELISTECH OS - KERNEL PANIC ] ================");
    panic_console_newline();
    panic_console_print(nome_exc);
    if (detalhe_info[0] != '\0') {
        panic_console_print(" ");
        panic_console_print(detalhe_info);
    }
    panic_console_newline();

    panic_console_print("RIP: "); panic_console_print(hex_rip);
    panic_console_print("  CR2: "); panic_console_print(hex_cr2);
    panic_console_newline();
    panic_console_print("ERR: "); panic_console_print(hex_err);
    panic_console_print("  RSP: "); panic_console_print(hex_rsp);
    panic_console_newline();

    if (regs) {
        char hex_r0[20], hex_r1[20], hex_r2[20];
        u64_para_hex(regs[0], hex_r0);
        u64_para_hex(regs[1], hex_r1);
        u64_para_hex(regs[2], hex_r2);
        panic_console_print("REGS[0..2]: ");
        panic_console_print(hex_r0); panic_console_print(" ");
        panic_console_print(hex_r1); panic_console_print(" ");
        panic_console_print(hex_r2);
        panic_console_newline();
    }

    /* 2. Tela de Panic Grafica no Framebuffer (fonte 8x8 autossuficiente) */
    if (fb_valido()) {
        int L = (int)fb_largura;
        int A = (int)fb_altura;

        panic_retangulo(0, 0, L, A, 0xFF1A050DU);
        panic_retangulo(0, 0, L, 48, 0xFF991B1BU);
        panic_retangulo(0, 48, L, 3, 0xFFFF4D6DU);

        panic_texto_seguro("FYDELISTECH OS - KERNEL PANIC (PARADA DE SEGURANCA)", 24, 20, 0xFFFFFFFFU);

        int bx = 40;
        int by = 80;
        int bw = L - 80;
        int bh = A - 130;
        if (bw > 0 && bh > 0) {
            panic_retangulo(bx, by, bw, bh, 0xFF290A14U);

            panic_texto_seguro("O nucleo interceptou uma excecao critica e interrompeu a execucao:", bx + 20, by + 20, 0xFFFCA5A5U);
            panic_texto_seguro(nome_exc, bx + 20, by + 48, 0xFF00F5D4U);
            if (detalhe_info[0] != '\0') {
                panic_texto_seguro(detalhe_info, bx + 20, by + 70, 0xFFFDE047U);
            }

            panic_texto_seguro("Ponteiro de Instrucao (RIP) :", bx + 20, by + 102, 0xFFCBD5E1U);
            panic_texto_seguro(hex_rip,                        bx + 265, by + 102, 0xFFFFFFFFU);

            panic_texto_seguro("Endereco Faltante (CR2)     :", bx + 20, by + 128, 0xFFCBD5E1U);
            panic_texto_seguro(hex_cr2,                        bx + 265, by + 128, 0xFFFF4D6DU);

            panic_texto_seguro("Codigo de Erro (ERR)        :", bx + 20, by + 154, 0xFFCBD5E1U);
            panic_texto_seguro(hex_err,                        bx + 265, by + 154, 0xFFFFFFFFU);

            panic_texto_seguro("Pilha Original (RSP)        :", bx + 20, by + 180, 0xFFCBD5E1U);
            panic_texto_seguro(hex_rsp,                        bx + 265, by + 180, 0xFFFFFFFFU);

            if (regs) {
                char hex_reg0[20], hex_reg1[20], hex_reg2[20];
                u64_para_hex(regs[0], hex_reg0);
                u64_para_hex(regs[1], hex_reg1);
                u64_para_hex(regs[2], hex_reg2);

                panic_texto_seguro("RAX / RBX / RCX             :", bx + 20, by + 210, 0xFFCBD5E1U);
                panic_texto_seguro(hex_reg0,                       bx + 265, by + 210, 0xFFFFFFFFU);
                panic_texto_seguro(hex_reg1,                       bx + 430, by + 210, 0xFFFFFFFFU);
                panic_texto_seguro(hex_reg2,                       bx + 595, by + 210, 0xFFFFFFFFU);
            }

            panic_texto_seguro("Ultimo comando/modulo:", bx + 20, by + 238, 0xFFCBD5E1U);
            panic_texto_seguro(fyd_ultimo_comando(), bx + 210, by + 238, 0xFFFFFFFFU);
            panic_texto_seguro(rip==0 ? "Causa provavel: salto/chamada para endereco nulo ou retorno corrompido." :
                               (vetor_id==6 ? "Causa provavel: instrucao nao suportada ou SSE nao habilitado." : "Causa provavel: excecao critica do nucleo."),
                               bx + 20, by + 262, 0xFFFDE047U);
            panic_texto_seguro("Evento registrado em /fyd/dados/logs/sistema.flog [LOG_CRITICO].", bx + 20, by + 286, 0xFF00FF9CU);
            panic_texto_seguro("Recuperacao: reinicie; dados e fydb nao sao apagados pelo panic.", bx + 20, by + 310, 0xFFCBD5E1U);
        }
    }

    /* 3. Registra no FydLog apos garantir saida em texto, serial e tela */
    fydlog_escrever(LOG_CRITICO, log_msg);

    /* 4. Paralisa a CPU com seguranca */
    panic_halt_forever();
}
