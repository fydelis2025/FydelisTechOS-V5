/* ============================================================================
 * FydelisTech OS - Decodificador Nativo de Imagens BMP (Freestanding)
 * Suporte a BMP 24-bit e 32-bit sem compressao (BI_RGB), bottom-up e top-down
 * ============================================================================ */
#ifndef FYD_BMP_H
#define FYD_BMP_H

#include <stdint.h>
#include <stddef.h>

/* Codigos de retorno */
#define FYD_BMP_OK               0
#define FYD_BMP_ERR_PARAM       -1
#define FYD_BMP_ERR_ASSINATURA  -2
#define FYD_BMP_ERR_COMPRESSAO  -3
#define FYD_BMP_ERR_BPP         -4
#define FYD_BMP_ERR_TAMANHO     -5
#define FYD_BMP_ERR_DIMENSAO    -6

#define FYD_BMP_ASSINATURA      0x4D42  /* "BM" */
#define FYD_BMP_BI_RGB          0

typedef struct __attribute__((packed)) {
    uint16_t tipo;          /* 'BM' = 0x4D42 */
    uint32_t tamanho;
    uint16_t reservado1;
    uint16_t reservado2;
    uint32_t offset_pixels; /* Offset ate o inicio dos pixels */
} bmp_cabecalho_arquivo_t;

typedef struct __attribute__((packed)) {
    uint32_t tamanho;
    int32_t  largura;
    int32_t  altura;        /* Positivo = bottom-up, Negativo = top-down */
    uint16_t planos;
    uint16_t bpp;           /* 24 ou 32 bits */
    uint32_t compressao;    /* 0 = BI_RGB (sem compressao) */
    uint32_t tamanho_imagem;
    int32_t  ppm_x;
    int32_t  ppm_y;
    uint32_t cores_usadas;
    uint32_t cores_importantes;
} bmp_cabecalho_info_t;

typedef struct {
    int            largura;
    int            altura;
    int            bpp;
    int            bottom_up;
    const uint8_t *pixels;  /* Aponta diretamente para os dados no buffer BMP */
} bmp_imagem_t;

/* Valida o cabecalho e preenche bmp_imagem_t sem alocacao dinamica */
int  fyd_bmp_analisar(const uint8_t *dados, size_t tamanho, bmp_imagem_t *out);

/* Renderiza em um buffer linear 0xAARRGGBB arbitrario (pitch em bytes) */
void fyd_bmp_desenhar_buf(const bmp_imagem_t *img, uint32_t *dst,
                          int dst_w, int dst_h, uint32_t dst_pitch,
                          int x, int y);

/* Renderiza diretamente no framebuffer global do FydelisTech OS */
void fyd_bmp_desenhar(const bmp_imagem_t *img, int x, int y);

#endif