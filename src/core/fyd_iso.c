/* ATAPI + ISO9660 minimos (fyd_): localizar /BOOT/BOOT.IMG na ISO
   de boot e ler a imagem do sistema em setores de 512 para o
   instalador. Somente leitura, prazos em tudo, erro claro.
   Autor: Adiel Santos Fontes. */
#include "core/fyd_iso.h"
#include <stddef.h>

extern uint64_t timer_ler_ticks(void);

static uint8_t inb(uint16_t p) {
    uint8_t v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static void outb(uint16_t p, uint8_t v) {
    __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p));
}
static uint16_t inw(uint16_t p) {
    uint16_t v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static void serial(const char *s) {
    for (int i = 0; s && s[i]; i++) {
        uint64_t lim = timer_ler_ticks() + 50;
        while ((inb(0x3FD) & 0x20) == 0 && timer_ler_ticks() < lim) { }
        outb(0x3F8, (uint8_t)s[i]);
    }
}

typedef struct { uint16_t base; uint16_t ctrl; int escravo; } FydIde;
static const FydIde fyd_canais[4] = {
    { 0x1F0, 0x3F6, 0 }, { 0x1F0, 0x3F6, 1 },
    { 0x170, 0x376, 0 }, { 0x170, 0x376, 1 },
};
static int fyd_iso_canal = -1;          /* indice em fyd_canais */
static uint32_t fyd_iso_extent = 0;     /* LBA 2048 de BOOT.IMG */
static uint32_t fyd_iso_tamanho = 0;
static int fyd_iso_buscou = 0;
static uint8_t fyd_iso_cache[2048];
static uint32_t fyd_iso_cache_lba = 0xFFFFFFFFu;

static int esperar(uint16_t base, uint8_t mascara, uint8_t valor,
                   uint64_t ticks) {
    uint64_t fim = timer_ler_ticks() + ticks;
    while (timer_ler_ticks() < fim) {
        uint8_t st = inb((uint16_t)(base + 7));
        if (st == 0xFF) return 0;
        if ((st & mascara) == valor) return 1;
        __asm__ volatile("pause");
    }
    return 0;
}
static void atraso400ns(const FydIde *c) {
    for (int i = 0; i < 4; i++) (void)inb(c->ctrl);
}
static int atapi_presente(const FydIde *c) {
    outb((uint16_t)(c->base + 6), c->escravo ? 0xB0 : 0xA0);
    atraso400ns(c);
    if (!esperar(c->base, 0x80, 0, 100)) return 0;      /* BSY limpo */
    if (inb((uint16_t)(c->base + 7)) == 0xFF) return 0; /* sem device */
    /* IDENTIFY DEVICE: disco ATA responde; ATAPI aborta e assina
       0x14/0xEB nos registradores LBA mid/hi. */
    outb((uint16_t)(c->base + 2), 0);
    outb((uint16_t)(c->base + 3), 0);
    outb((uint16_t)(c->base + 4), 0);
    outb((uint16_t)(c->base + 5), 0);
    outb((uint16_t)(c->base + 7), 0xEC);
    if (!esperar(c->base, 0x80, 0, 200)) return 0;
    if (inb((uint16_t)(c->base + 4)) != 0x14 ||
        inb((uint16_t)(c->base + 5)) != 0xEB) return 0;
    return 1;
}
/* READ(10): le 1 setor de 2048. */
static int atapi_ler(const FydIde *c, uint32_t lba, uint8_t *buf) {
    outb((uint16_t)(c->base + 6), c->escravo ? 0xB0 : 0xA0);
    atraso400ns(c);
    if (!esperar(c->base, 0x80, 0, 200)) return 0;
    outb((uint16_t)(c->base + 1), 0);                   /* features */
    outb((uint16_t)(c->base + 2), 0);                   /* tag */
    outb((uint16_t)(c->base + 4), 0x00);                /* byte count lo */
    outb((uint16_t)(c->base + 5), 0x08);                /* byte count hi */
    outb((uint16_t)(c->base + 7), 0xA0);                /* PACKET */
    if (!esperar(c->base, 0x88, 0x08, 300)) return 0;   /* DRQ, sem BSY */
    uint8_t pkt[12] = { 0x28, 0,
        (uint8_t)(lba >> 24), (uint8_t)(lba >> 16),
        (uint8_t)(lba >> 8), (uint8_t)lba,
        0, 0, 1, 0, 0, 0 };
    for (int i = 0; i < 6; i++)
        __asm__ volatile("outw %0,%1" ::
            "a"((uint16_t)(pkt[i * 2] | (pkt[i * 2 + 1] << 8))),
            "Nd"(c->base));
    int lidos = 0;
    uint64_t fim = timer_ler_ticks() + 500;
    while (lidos < 2048 && timer_ler_ticks() < fim) {
        uint8_t st = inb((uint16_t)(c->base + 7));
        if (st & 0x01) return 0;                        /* ERR */
        if (!(st & 0x08)) {                            /* sem DRQ */
            if (!(st & 0x80) && lidos > 0) break;
            __asm__ volatile("pause");
            continue;
        }
        int bc = inb((uint16_t)(c->base + 4)) |
                 (inb((uint16_t)(c->base + 5)) << 8);
        if (bc <= 0) bc = 2048 - lidos;
        if (bc > 2048 - lidos) bc = 2048 - lidos;
        for (int i = 0; i + 1 < bc; i += 2) {
            uint16_t w = inw(c->base);
            buf[lidos++] = (uint8_t)w;
            buf[lidos++] = (uint8_t)(w >> 8);
        }
        if (bc & 1) {
            uint16_t w = inw(c->base);
            buf[lidos++] = (uint8_t)w;
        }
    }
    return lidos == 2048;
}

static uint32_t ler32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int nome_igual(const uint8_t *nome, int tam, const char *alvo) {
    int i = 0;
    while (alvo[i]) {
        if (i >= tam) return 0;
        char a = (char)nome[i], b = alvo[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (b >= 'a' && b <= 'z') b = (char)(b - 32);
        if (a != b) return 0;
        i++;
    }
    return i == tam || (i + 2 == tam && nome[i] == ';');
}
/* Procura nome num diretorio ISO9660; devolve extent/tamanho. */
static int iso_achar(const FydIde *c, uint32_t dir_extent,
                     uint32_t dir_tam, const char *nome,
                     uint32_t *extent, uint32_t *tam, int *eh_dir) {
    static uint8_t setor[2048];
    uint32_t setores = (dir_tam + 2047) / 2048;
    if (!setores) setores = 1;
    for (uint32_t s = 0; s < setores; s++) {
        if (!atapi_ler(c, dir_extent + s, setor)) return 0;
        int pos = 0;
        while (pos < 2048) {
            int rec = setor[pos];
            if (rec == 0) break;
            if (rec < 34 || pos + rec > 2048) break;
            int nome_tam = setor[pos + 32];
            if (nome_tam > 0 && pos + 33 + nome_tam <= 2048 &&
                nome_igual(setor + pos + 33, nome_tam, nome)) {
                *extent = ler32le(setor + pos + 2);
                *tam = ler32le(setor + pos + 10);
                *eh_dir = (setor[pos + 25] & 2) != 0;
                return 1;
            }
            pos += rec;
        }
    }
    return 0;
}
static int iso_localizar(const FydIde *c) {
    static uint8_t pvd[2048];
    if (!atapi_ler(c, 16, pvd)) return 0;
    if (pvd[0] != 1 || pvd[1] != 'C' || pvd[2] != 'D' ||
        pvd[3] != '0' || pvd[4] != '0' || pvd[5] != '1') return 0;
    uint32_t raiz_extent = ler32le(pvd + 156 + 2);
    uint32_t raiz_tam = ler32le(pvd + 156 + 10);
    uint32_t extent, tam;
    int eh_dir;
    if (!iso_achar(c, raiz_extent, raiz_tam, "BOOT", &extent, &tam,
                   &eh_dir) || !eh_dir) return 0;
    if (!iso_achar(c, extent, tam, "BOOT.IMG", &fyd_iso_extent,
                   &fyd_iso_tamanho, &eh_dir) || eh_dir) return 0;
    return fyd_iso_tamanho >= 64u * 1024u * 1024u;
}
int fyd_iso_origem_presente(void) {
    if (fyd_iso_buscou) return fyd_iso_canal >= 0;
    fyd_iso_buscou = 1;
    for (int i = 0; i < 4; i++) {
        if (!atapi_presente(&fyd_canais[i])) continue;
        serial("ISO ATAPI encontrado, procurando BOOT.IMG\n");
        if (iso_localizar(&fyd_canais[i])) {
            fyd_iso_canal = i;
            serial("ISO origem pronta: /BOOT/BOOT.IMG\n");
            return 1;
        }
    }
    serial("ISO origem nao encontrada\n");
    return 0;
}
uint64_t fyd_iso_origem_setores(void) {
    return fyd_iso_origem_presente() ? fyd_iso_tamanho / 512 : 0;
}
int fyd_iso_ler_setor512(uint64_t lba, void *buf) {
    if (!buf || !fyd_iso_origem_presente()) return 0;
    if (lba >= fyd_iso_tamanho / 512) return 0;
    uint32_t setor2048 = fyd_iso_extent + (uint32_t)(lba / 4);
    if (setor2048 != fyd_iso_cache_lba) {
        if (!atapi_ler(&fyd_canais[fyd_iso_canal], setor2048,
                       fyd_iso_cache)) {
            fyd_iso_cache_lba = 0xFFFFFFFFu;
            return 0;
        }
        fyd_iso_cache_lba = setor2048;
    }
    const uint8_t *src = fyd_iso_cache + (lba % 4) * 512;
    uint8_t *dst = (uint8_t *)buf;
    for (int i = 0; i < 512; i++) dst[i] = src[i];
    return 1;
}
