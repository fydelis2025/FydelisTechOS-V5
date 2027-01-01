/* ============================================================================
 * FydelisTech OS - Interface de Conversao YCbCr para RGB32 (SSE2)
 * ============================================================================ */
#ifndef FYD_YCBCR_H
#define FYD_YCBCR_H

#include <stdint.h>
#include <stddef.h>

void fyd_ycbcr_para_rgb32_sse2(const uint8_t *y_ptr,
                               const uint8_t *cb_ptr,
                               const uint8_t *cr_ptr,
                               uint32_t *out_rgb32,
                               size_t pixel_count);

/* Alias para compatibilidade com chamadas anteriores */
void fyd_ycbcr_to_rgb32_sse2(const uint8_t *y_ptr,
                             const uint8_t *cb_ptr,
                             const uint8_t *cr_ptr,
                             uint32_t *out_rgb32,
                             size_t pixel_count);

#endif