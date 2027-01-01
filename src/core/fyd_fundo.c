/* Imagem de fundo do desktop (fyd_). Autor: Adiel Santos Fontes. */
#include "core/fyd_fundo.h"
#include "core/fyd_json.h"
#include "graphics/fyd_bmp.h"
#include "graphics/png_kernel.h"
#include "core/multimidia/include/fyd_mjpeg.h"
#include "security/fyd_audit.h"
#include <stdint.h>
#include <stddef.h>

extern uint64_t fb_base; extern uint32_t fb_largura, fb_altura, fb_pitch;
extern int64_t fs_ler_arquivo(const char *, void *, uint64_t);
extern uint64_t salvar_arquivo(const char *, const void *, uint64_t);
extern const unsigned char *fyd_amostra_imagem(int tipo, int *tam);
extern void gui_retangulo(int, int, int, int, uint32_t);

#define FYD_FUNDO_W 640
#define FYD_FUNDO_H 512
static uint32_t fyd_fundo_ativo[FYD_FUNDO_W * FYD_FUNDO_H];
static uint32_t fyd_fundo_candidato[FYD_FUNDO_W * FYD_FUNDO_H];
static int fyd_fundo_tem_ativo = 0;
static int fyd_fundo_tem_previa = 0;
static int fyd_fundo_carregado = 0;
static char fyd_fundo_msg[96] = "Fundo padrao do FydelisTechOS";
static char fyd_fundo_escolha[160] = "padrao";

static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static int eq(const char *a, const char *b) {
    size_t i = 0; while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}
static void msg_erro(const char *txt) { cp(fyd_fundo_msg, txt, sizeof(fyd_fundo_msg)); }

/* Decodifica BMP/PNG/JPG e estica para o buffer candidato 640x512. */
static int decodificar(const unsigned char *dados, int tam) {
    bmp_imagem_t bmp;
    if (fyd_bmp_analisar(dados, (size_t)tam, &bmp) == 0) {
        int bytes = bmp.bpp / 8;
        if (bytes < 3 || bmp.largura <= 0 || bmp.altura <= 0) return -1;
        for (int y = 0; y < FYD_FUNDO_H; y++) {
            int sy0 = y * bmp.altura / FYD_FUNDO_H;
            int sy = bmp.bottom_up ? (bmp.altura - 1 - sy0) : sy0;
            if (sy < 0) sy = 0; if (sy >= bmp.altura) sy = bmp.altura - 1;
            for (int x = 0; x < FYD_FUNDO_W; x++) {
                int sx = x * bmp.largura / FYD_FUNDO_W;
                const uint8_t *p = bmp.pixels +
                    ((size_t)sy * (size_t)bmp.largura + (size_t)sx) * (size_t)bytes;
                fyd_fundo_candidato[y * FYD_FUNDO_W + x] =
                    0xFF000000u | ((uint32_t)p[2] << 16) |
                    ((uint32_t)p[1] << 8) | p[0];
            }
        }
        return 0;
    }
    if (png_is_valid_signature(dados, (size_t)tam)) {
        PngDecoded img; img.width = 0; img.height = 0; img.rgba = 0;
        if (png_decode_rgba(dados, (size_t)tam, &img) != 0 || !img.rgba)
            return -1;
        for (int y = 0; y < FYD_FUNDO_H; y++) {
            int sy = (int)((uint32_t)y * img.height / FYD_FUNDO_H);
            for (int x = 0; x < FYD_FUNDO_W; x++) {
                int sx = (int)((uint32_t)x * img.width / FYD_FUNDO_W);
                uint8_t *p = img.rgba + ((size_t)sy * img.width + (size_t)sx) * 4;
                fyd_fundo_candidato[y * FYD_FUNDO_W + x] =
                    0xFF000000u | ((uint32_t)p[0] << 16) |
                    ((uint32_t)p[1] << 8) | p[2];
            }
        }
        png_free(&img);
        return 0;
    }
    if (tam >= 3 && dados[0] == 0xFF && dados[1] == 0xD8) {
        static uint32_t tmp[320 * 200];
        fyd_imagem_buf_t buf;
        buf.pixels = tmp; buf.largura = 320; buf.altura = 200;
        buf.pitch_pixels = 320;
        if (!fyd_mjpeg_decodificar(dados, (size_t)tam, &buf)) return -1;
        int w = buf.largura, h = buf.altura;
        if (w <= 0 || h <= 0 || w > 320 || h > 200) return -1;
        for (int y = 0; y < FYD_FUNDO_H; y++) {
            int sy = y * h / FYD_FUNDO_H;
            for (int x = 0; x < FYD_FUNDO_W; x++) {
                int sx = x * w / FYD_FUNDO_W;
                fyd_fundo_candidato[y * FYD_FUNDO_W + x] = tmp[sy * 320 + sx];
            }
        }
        return 0;
    }
    return -1;
}
static unsigned char fyd_fundo_arquivo[256 * 1024];
static int previa_de_caminho(const char *caminho) {
    int64_t n = fs_ler_arquivo(caminho, fyd_fundo_arquivo,
                               sizeof(fyd_fundo_arquivo));
    if (n <= 0) return -1;
    if (decodificar(fyd_fundo_arquivo, (int)n) != 0) return -2;
    cp(fyd_fundo_escolha, caminho, sizeof(fyd_fundo_escolha));
    return 0;
}
int fyd_fundo_previa(int fonte) {
    fyd_fundo_tem_previa = 0;
    if (fonte >= 1 && fonte <= 3) {
        int tam = 0;
        const unsigned char *dados = fyd_amostra_imagem(fonte - 1, &tam);
        if (!dados || tam <= 0 || decodificar(dados, tam) != 0) {
            msg_erro("Amostra nao decodificou");
            return -1;
        }
        cp(fyd_fundo_escolha,
           fonte == 1 ? "amostra-bmp" : fonte == 2 ? "amostra-png" : "amostra-jpg",
           sizeof(fyd_fundo_escolha));
    } else {
        static const char *caminhos[] = {
            "/fyd/fundo.bmp", "/fyd/fundo.png", "/fyd/fundo.jpg",
            "/fyd/imagem.bmp", "/fyd/imagem.png", "/fyd/imagem.jpg", 0
        };
        int achou = 0;
        for (int i = 0; caminhos[i]; i++) {
            if (previa_de_caminho(caminhos[i]) == 0) { achou = 1; break; }
        }
        if (!achou) {
            msg_erro("Sem /fyd/fundo.bmp|png|jpg - use uma amostra");
            return -1;
        }
    }
    fyd_fundo_tem_previa = 1;
    cp(fyd_fundo_msg, "Previa pronta: clique Aplicar fundo",
       sizeof(fyd_fundo_msg));
    return 0;
}
static int persistir(void) {
    char esc[512], json[640];
    if (fyd_json_escapar(fyd_fundo_escolha, esc, sizeof(esc)) < 0) return -1;
    size_t p = 0;
    const char *a = "{\"fundo\":\"", *b = "\"}\n";
    for (size_t i = 0; a[i]; i++) json[p++] = a[i];
    for (size_t i = 0; esc[i]; i++) json[p++] = esc[i];
    for (size_t i = 0; b[i]; i++) json[p++] = b[i];
    json[p] = 0;
    return salvar_arquivo("/fyd/config/desktop.json", json, p) ? 0 : -1;
}
int fyd_fundo_aplicar(void) {
    if (!fyd_fundo_tem_previa) {
        msg_erro("Escolha uma previa antes de aplicar");
        return -1;
    }
    for (int i = 0; i < FYD_FUNDO_W * FYD_FUNDO_H; i++)
        fyd_fundo_ativo[i] = fyd_fundo_candidato[i];
    fyd_fundo_tem_ativo = 1;
    fyd_fundo_carregado = 1;
    if (persistir() != 0) {
        msg_erro("Fundo aplicado, mas nao persistiu no disco");
        return -2;
    }
    audit_registrar(AUDIT_CONFIG_ALTERADA, AUDIT_INFO, fyd_fundo_escolha,
                    "imagem de fundo do desktop trocada");
    cp(fyd_fundo_msg, "Fundo aplicado e guardado (desktop.json)",
       sizeof(fyd_fundo_msg));
    return 0;
}
int fyd_fundo_padrao(void) {
    fyd_fundo_tem_ativo = 0;
    fyd_fundo_tem_previa = 0;
    fyd_fundo_carregado = 1;
    cp(fyd_fundo_escolha, "padrao", sizeof(fyd_fundo_escolha));
    persistir();
    audit_registrar(AUDIT_CONFIG_ALTERADA, AUDIT_INFO, "desktop.json",
                    "fundo voltou ao padrao");
    cp(fyd_fundo_msg, "Fundo padrao restaurado", sizeof(fyd_fundo_msg));
    return 0;
}
static void carregar_persistido(void) {
    fyd_fundo_carregado = 1;
    static char json[1024];
    int64_t n = fs_ler_arquivo("/fyd/config/desktop.json", json,
                               sizeof(json) - 1);
    if (n <= 0) return;
    json[n] = 0;
    char escolha[160];
    FydJsonErro erro;
    if (fyd_json_obter_texto(json, (size_t)n, "fundo", escolha,
                             sizeof(escolha), &erro) != 0) {
        msg_erro("desktop.json invalido: fundo padrao (sem travar)");
        return;
    }
    if (eq(escolha, "padrao") || !escolha[0]) return;
    int fonte = eq(escolha, "amostra-bmp") ? 1 :
                eq(escolha, "amostra-png") ? 2 :
                eq(escolha, "amostra-jpg") ? 3 : 0;
    int rc;
    if (fonte) rc = fyd_fundo_previa(fonte);
    else rc = previa_de_caminho(escolha);
    if (rc != 0) {
        msg_erro("Arquivo do fundo sumiu: fundo padrao (sem travar)");
        return;
    }
    for (int i = 0; i < FYD_FUNDO_W * FYD_FUNDO_H; i++)
        fyd_fundo_ativo[i] = fyd_fundo_candidato[i];
    fyd_fundo_tem_ativo = 1;
    fyd_fundo_tem_previa = 1;
    cp(fyd_fundo_escolha, escolha, sizeof(fyd_fundo_escolha));
    cp(fyd_fundo_msg, "Fundo do usuario carregado (desktop.json)",
       sizeof(fyd_fundo_msg));
}
int fyd_fundo_desenhar(int largura, int altura) {
    if (!fyd_fundo_carregado) carregar_persistido();
    if (!fyd_fundo_tem_ativo || !fb_base || largura <= 0 || altura <= 0)
        return 0;
    uint32_t pitch = fb_pitch ? fb_pitch : (uint32_t)largura * 4;
    for (int y = 0; y < altura; y++) {
        int sy = y * FYD_FUNDO_H / altura;
        uint32_t *dst = (uint32_t *)((uint8_t *)(uintptr_t)fb_base +
                                     (uint64_t)y * pitch);
        const uint32_t *src = fyd_fundo_ativo + sy * FYD_FUNDO_W;
        for (int x = 0; x < largura; x++)
            dst[x] = src[x * FYD_FUNDO_W / largura];
    }
    return 1;
}
void fyd_fundo_desenhar_previa(int x, int y, int w, int h) {
    if (!fyd_fundo_carregado) carregar_persistido();
    gui_retangulo(x, y, w, h, 0xFF090611);
    const uint32_t *src = fyd_fundo_tem_previa ? fyd_fundo_candidato :
                          fyd_fundo_tem_ativo ? fyd_fundo_ativo : 0;
    if (!src) return;
    for (int py = 0; py < h; py++) {
        int sy = py * FYD_FUNDO_H / h;
        for (int px = 0; px < w; px++) {
            int sx = px * FYD_FUNDO_W / w;
            gui_retangulo(x + px, y + py, 1, 1, src[sy * FYD_FUNDO_W + sx]);
        }
    }
}
const char *fyd_fundo_estado(void) {
    if (!fyd_fundo_carregado) carregar_persistido();
    return fyd_fundo_msg;
}
