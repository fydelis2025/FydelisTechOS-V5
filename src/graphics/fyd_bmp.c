/* ============================================================================
 * FydelisTech OS - Implementacao do Decodificador BMP Nativo
 * ============================================================================ */
#include "graphics/fyd_bmp.h"

extern uint64_t fb_base;
extern uint32_t fb_largura;
extern uint32_t fb_altura;
extern uint32_t fb_pitch;

int fyd_bmp_analisar(const uint8_t *dados, size_t tamanho, bmp_imagem_t *out) {
    if (!dados || !out) return FYD_BMP_ERR_PARAM;
    if (tamanho < sizeof(bmp_cabecalho_arquivo_t) + sizeof(bmp_cabecalho_info_t)) {
        return FYD_BMP_ERR_TAMANHO;
    }

    const bmp_cabecalho_arquivo_t *arq = (const bmp_cabecalho_arquivo_t *)dados;
    if (arq->tipo != FYD_BMP_ASSINATURA) {
        return FYD_BMP_ERR_ASSINATURA;
    }

    const bmp_cabecalho_info_t *info =
        (const bmp_cabecalho_info_t *)(dados + sizeof(bmp_cabecalho_arquivo_t));

    if (info->tamanho < sizeof(bmp_cabecalho_info_t)) {
        return FYD_BMP_ERR_TAMANHO;
    }
    if (info->compressao != FYD_BMP_BI_RGB) {
        return FYD_BMP_ERR_COMPRESSAO;
    }
    if (info->bpp != 24 && info->bpp != 32) {
        return FYD_BMP_ERR_BPP;
    }
    if (info->largura <= 0 || info->altura == 0 || info->altura == INT32_MIN) {
        return FYD_BMP_ERR_DIMENSAO;
    }

    int bottom_up = (info->altura > 0);
    int largura   = info->largura;
    int altura    = bottom_up ? info->altura : -info->altura;

    size_t bytes_por_pixel = (size_t)(info->bpp / 8);
    size_t stride_linha    = ((size_t)largura * bytes_por_pixel + 3u) & ~3u;
    size_t total_pixels    = stride_linha * (size_t)altura;

    if ((size_t)arq->offset_pixels > tamanho ||
        total_pixels > tamanho - (size_t)arq->offset_pixels) {
        return FYD_BMP_ERR_TAMANHO;
    }

    out->largura   = largura;
    out->altura    = altura;
    out->bpp       = info->bpp;
    out->bottom_up = bottom_up;
    out->pixels    = dados + arq->offset_pixels;

    return FYD_BMP_OK;
}

void fyd_bmp_desenhar_buf(const bmp_imagem_t *img, uint32_t *dst,
                          int dst_w, int dst_h, uint32_t dst_pitch,
                          int x, int y) {
    if (!img || !dst || !img->pixels || dst_w <= 0 || dst_h <= 0) return;

    int bytes_por_pixel = img->bpp / 8;
    size_t stride_src   = ((size_t)img->largura * (size_t)bytes_por_pixel + 3u) & ~3u;
    size_t stride_dst   = dst_pitch ? (size_t)dst_pitch : ((size_t)dst_w * sizeof(uint32_t));

    for (int row = 0; row < img->altura; row++) {
        int py = y + row;
        if (py < 0 || py >= dst_h) continue;

        int linha_origem = img->bottom_up ? (img->altura - 1 - row) : row;
        const uint8_t *src_linha = img->pixels + ((size_t)linha_origem * stride_src);
        uint32_t *dst_linha = (uint32_t *)((uint8_t *)dst + ((size_t)py * stride_dst));

        for (int col = 0; col < img->largura; col++) {
            int px = x + col;
            if (px < 0 || px >= dst_w) continue;

            const uint8_t *p = src_linha + ((size_t)col * (size_t)bytes_por_pixel);
            uint8_t b = p[0];
            uint8_t g = p[1];
            uint8_t r = p[2];
            uint8_t a = (bytes_por_pixel == 4) ? p[3] : 0xFF;

            dst_linha[px] = ((uint32_t)a << 24) |
                            ((uint32_t)r << 16) |
                            ((uint32_t)g << 8)  |
                            (uint32_t)b;
        }
    }
}

void fyd_bmp_desenhar(const bmp_imagem_t *img, int x, int y) {
    if (!fb_base || !fb_largura || !fb_altura) return;
    fyd_bmp_desenhar_buf(img, (uint32_t *)(uintptr_t)fb_base,
                         (int)fb_largura, (int)fb_altura, fb_pitch, x, y);
}