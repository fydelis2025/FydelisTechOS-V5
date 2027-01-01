/* Energia ACPI do FydelisTechOS (fyd_).
   Causa do travamento de 2027-01-01: o caminho antigo escrevia em
   portas fixas de QEMU/VirtualBox e depois cli+hlt para sempre. Se a
   VM nao reconhecia a porta, a tela congelava sem desligar.
   Agora: RSDP -> RSDT/XSDT -> FADT -> DSDT (_S5_) de verdade, portas
   conhecidas como reserva, prazo em cada tentativa e RETORNO com erro
   claro se a maquina continuar viva. Nunca hlt eterno.
   Autor: Adiel Santos Fontes. */
#include "drivers/fyd_energia.h"
#include <stdint.h>
#include <stddef.h>

extern uint64_t timer_ler_ticks(void);

static char fyd_energia_erro[96] = "";

static uint8_t inb(uint16_t p) {
    uint8_t v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static void outb(uint16_t p, uint8_t v) {
    __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p));
}
static uint16_t inw(uint16_t p) {
    uint16_t v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static void outw(uint16_t p, uint16_t v) {
    __asm__ volatile("outw %0,%1" :: "a"(v), "Nd"(p));
}
static void serial(const char *s) {
    for (int i = 0; s && s[i]; i++) {
        uint64_t limite = timer_ler_ticks() + 50;
        while ((inb(0x3FD) & 0x20) == 0 && timer_ler_ticks() < limite) { }
        outb(0x3F8, (uint8_t)s[i]);
    }
}
static void esperar_ticks(uint64_t ticks) {
    uint64_t fim = timer_ler_ticks() + ticks;
    while (timer_ler_ticks() < fim)
        __asm__ volatile("pause");
}
static void definir_erro(const char *msg) {
    size_t i = 0;
    while (msg && msg[i] && i + 1 < sizeof(fyd_energia_erro)) {
        fyd_energia_erro[i] = msg[i]; i++;
    }
    fyd_energia_erro[i] = 0;
}
const char *energia_ultimo_erro(void) {
    return fyd_energia_erro[0] ? fyd_energia_erro : "energia: sem detalhe";
}

/* ---------- leitura segura da memoria identidade (0..4 GiB) ---------- */
static int endereco_ok(uint64_t e, uint64_t tam) {
    return e >= 0x400 && e < 0x100000000ULL && tam <= 0x100000ULL &&
           e + tam <= 0x100000000ULL;
}
static uint8_t ler8(uint64_t e) { return *(volatile uint8_t *)(uintptr_t)e; }
static uint16_t ler16(uint64_t e) {
    return (uint16_t)(ler8(e) | ((uint16_t)ler8(e + 1) << 8));
}
static uint32_t ler32(uint64_t e) {
    return (uint32_t)ler16(e) | ((uint32_t)ler16(e + 2) << 16);
}
static uint64_t ler64(uint64_t e) {
    return (uint64_t)ler32(e) | ((uint64_t)ler32(e + 4) << 32);
}
static int assinatura(uint64_t e, const char *sig, int n) {
    if (!endereco_ok(e, (uint64_t)n)) return 0;
    for (int i = 0; i < n; i++)
        if (ler8(e + (uint64_t)i) != (uint8_t)sig[i]) return 0;
    return 1;
}
static int soma_zero(uint64_t e, uint32_t tam) {
    if (!endereco_ok(e, tam)) return 0;
    uint32_t soma = 0;
    for (uint32_t i = 0; i < tam; i++) soma += ler8(e + i);
    return (soma & 0xFF) == 0;
}

static uint64_t achar_rsdp(void) {
    /* EBDA: segmento em 0x40E, procura no primeiro KiB. */
    uint64_t ebda = (uint64_t)ler16(0x40E) << 4;
    if (ebda >= 0x80000 && ebda < 0xA0000) {
        for (uint64_t e = ebda; e + 20 <= ebda + 1024; e += 16)
            if (assinatura(e, "RSD PTR ", 8) && soma_zero(e, 20)) return e;
    }
    for (uint64_t e = 0xE0000; e + 20 <= 0x100000; e += 16)
        if (assinatura(e, "RSD PTR ", 8) && soma_zero(e, 20)) return e;
    return 0;
}

static uint64_t achar_fadt(void) {
    uint64_t rsdp = achar_rsdp();
    if (!rsdp) return 0;
    uint8_t revisao = ler8(rsdp + 15);
    uint64_t tabela = 0;
    int entradas64 = 0;
    if (revisao >= 2 && endereco_ok(rsdp, 36) && soma_zero(rsdp, ler32(rsdp + 20))) {
        tabela = ler64(rsdp + 24);
        entradas64 = 1;
    }
    if (!tabela) tabela = ler32(rsdp + 16);
    if (!endereco_ok(tabela, 36)) return 0;
    int xsdt = assinatura(tabela, "XSDT", 4);
    int rsdt = assinatura(tabela, "RSDT", 4);
    if (!xsdt && !rsdt) return 0;
    if (xsdt) entradas64 = 1;
    uint32_t tam = ler32(tabela + 4);
    if (tam < 36 || tam > 0x10000 || !soma_zero(tabela, tam)) return 0;
    uint32_t passo = entradas64 ? 8 : 4;
    for (uint32_t off = 36; off + passo <= tam; off += passo) {
        uint64_t ent = entradas64 ? ler64(tabela + off) : ler32(tabela + off);
        if (assinatura(ent, "FACP", 4) && endereco_ok(ent, 64)) {
            uint32_t ftam = ler32(ent + 4);
            if (ftam >= 64 && ftam <= 0x1000 && soma_zero(ent, ftam))
                return ent;
        }
    }
    return 0;
}

/* GAS (Generic Address Structure): espaco 0=memoria, 1=E/S. */
static int gas_porta_io(uint64_t gas, uint16_t *porta) {
    if (!endereco_ok(gas, 12)) return 0;
    if (ler8(gas) != 1) return 0;                 /* so E/S aqui */
    uint64_t end = ler64(gas + 4);
    if (!end || end > 0xFFFF) return 0;
    *porta = (uint16_t)end;
    return 1;
}

/* _S5_ na DSDT: Package com SLP_TYPa e SLP_TYPb. */
static int ler_s5(uint64_t dsdt, uint16_t *typa, uint16_t *typb) {
    if (!assinatura(dsdt, "DSDT", 4)) return 0;
    uint32_t tam = ler32(dsdt + 4);
    if (tam < 36 || tam > 0x80000 || !endereco_ok(dsdt, tam)) return 0;
    for (uint32_t i = 36; i + 8 < tam; i++) {
        if (!assinatura(dsdt + i, "_S5_", 4)) continue;
        uint64_t p = dsdt + i + 4;
        uint64_t fim = dsdt + tam;
        if (p >= fim || ler8(p) != 0x12) continue;      /* PackageOp */
        p++;
        if (p >= fim) continue;
        uint8_t pk = ler8(p++);
        int extras = (pk >> 6) & 3;                     /* PkgLength */
        p += (uint64_t)extras;
        if (p >= fim) continue;
        int elementos = ler8(p++);
        if (elementos < 1) continue;
        uint16_t valores[2] = { 5, 5 };
        int lidos = 0;
        for (int k = 0; k < elementos && k < 2 && p < fim; k++) {
            uint8_t op = ler8(p++);
            if (op == 0x00) valores[k] = 0;
            else if (op == 0x01) valores[k] = 1;
            else if (op == 0x0A && p < fim) valores[k] = ler8(p++);
            else if (op == 0x0B && p + 1 < fim) {
                valores[k] = ler16(p); p += 2;
            } else if (op == 0x0C && p + 3 < fim) {
                valores[k] = (uint16_t)ler32(p); p += 4;
            } else break;
            lidos++;
        }
        if (lidos >= 1) {
            *typa = valores[0] & 7;
            *typb = (lidos >= 2 ? valores[1] : valores[0]) & 7;
            return 1;
        }
    }
    return 0;
}

static void acpi_habilitar(uint64_t fadt, uint16_t pm1a) {
    if (!pm1a) return;
    if (inw(pm1a) & 1) return;                    /* SCI_EN ja ligado */
    uint32_t smi = ler32(fadt + 48);
    uint8_t habilitar = ler8(fadt + 52);
    if (smi && smi <= 0xFFFF && habilitar) {
        outb((uint16_t)smi, habilitar);
        uint64_t fim = timer_ler_ticks() + 300;   /* ate ~3 s */
        while (timer_ler_ticks() < fim && !(inw(pm1a) & 1))
            __asm__ volatile("pause");
    }
}

int energia_desligar_agora(void) {
    definir_erro("");
    serial("ENERGIA desligar: ACPI\n");
    uint64_t fadt = achar_fadt();
    if (fadt) {
        uint16_t pm1a = 0, pm1b = 0;
        uint32_t fadt_tam = ler32(fadt + 4);
        if (fadt_tam >= 184 + 12) {
            gas_porta_io(fadt + 172, &pm1a);      /* X_PM1a_CNT_BLK */
            gas_porta_io(fadt + 184, &pm1b);      /* X_PM1b_CNT_BLK */
        }
        if (!pm1a) {
            uint32_t v = ler32(fadt + 64);        /* PM1a_CNT_BLK */
            if (v && v <= 0xFFFF) pm1a = (uint16_t)v;
        }
        if (!pm1b) {
            uint32_t v = ler32(fadt + 68);        /* PM1b_CNT_BLK */
            if (v && v <= 0xFFFF) pm1b = (uint16_t)v;
        }
        uint64_t dsdt = 0;
        if (fadt_tam >= 140 + 8) dsdt = ler64(fadt + 140);  /* X_DSDT */
        if (!dsdt) dsdt = ler32(fadt + 40);                  /* DSDT */
        uint16_t typa = 5, typb = 5;
        int tem_s5 = ler_s5(dsdt, &typa, &typb);
        if (pm1a && tem_s5) {
            acpi_habilitar(fadt, pm1a);
            __asm__ volatile("cli");
            if (pm1b) outw(pm1b, (uint16_t)((typb << 10) | (1u << 13)));
            outw(pm1a, (uint16_t)((typa << 10) | (1u << 13)));
            esperar_ticks(300);
            __asm__ volatile("sti");
            serial("ENERGIA desligar: ACPI _S5_ recusado\n");
        } else {
            serial("ENERGIA desligar: FADT sem PM1/_S5_\n");
        }
    } else {
        serial("ENERGIA desligar: ACPI nao encontrado\n");
    }
    /* Reservas conhecidas de VM (valor certo: SLP_TYP=5 | SLP_EN). */
    static const struct { uint16_t porta; uint16_t valor; } fyd_reservas[] = {
        { 0x0604, 0x2000 },   /* QEMU moderno / Bochs ACPI */
        { 0xB004, 0x2000 },   /* QEMU antigo / Bochs legado */
        { 0x4004, 0x3400 },   /* VirtualBox ACPI */
        { 0x0600, 0x2000 },   /* algumas placas/VMs */
    };
    for (size_t i = 0; i < sizeof(fyd_reservas) / sizeof(fyd_reservas[0]); i++) {
        __asm__ volatile("cli");
        outw(fyd_reservas[i].porta, fyd_reservas[i].valor);
        esperar_ticks(120);
        __asm__ volatile("sti");
    }
    definir_erro("a VM/maquina recusou o desligamento ACPI; "
                 "pode fechar a janela da VM sem perder dados");
    serial("ENERGIA desligar: recusado, voltando a interface\n");
    return 0;
}

int energia_reiniciar_agora(void) {
    definir_erro("");
    serial("ENERGIA reiniciar: ACPI\n");
    uint64_t fadt = achar_fadt();
    if (fadt && ler32(fadt + 4) >= 129) {
        uint64_t gas = fadt + 116;                /* RESET_REG */
        uint8_t valor = ler8(fadt + 128);         /* RESET_VALUE */
        if (endereco_ok(gas, 12) && valor) {
            uint8_t espaco = ler8(gas);
            uint64_t end = ler64(gas + 4);
            __asm__ volatile("cli");
            if (espaco == 1 && end && end <= 0xFFFF) outb((uint16_t)end, valor);
            else if (espaco == 0 && endereco_ok(end, 1))
                *(volatile uint8_t *)(uintptr_t)end = valor;
            esperar_ticks(200);
            __asm__ volatile("sti");
        }
    }
    /* Reset PCI 0xCF9 */
    __asm__ volatile("cli");
    outb(0x0CF9, 0x02);
    esperar_ticks(20);
    outb(0x0CF9, 0x06);
    esperar_ticks(200);
    __asm__ volatile("sti");
    /* Controlador de teclado 8042: pulso de reset, com prazo. */
    uint64_t fim = timer_ler_ticks() + 100;
    while ((inb(0x64) & 0x02) && timer_ler_ticks() < fim) { }
    outb(0x64, 0xFE);
    esperar_ticks(200);
    /* Ultimo recurso: triple fault reinicia em vez de congelar. */
    serial("ENERGIA reiniciar: ultimo recurso (triple fault)\n");
    __asm__ volatile("cli");
    struct { uint16_t limite; uint64_t base; } __attribute__((packed)) idt0 =
        { 0, 0 };
    __asm__ volatile("lidt %0; int3" :: "m"(idt0));
    definir_erro("a VM/maquina recusou o reinicio");
    return 0;
}
