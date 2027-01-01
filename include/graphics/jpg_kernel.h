// jpg_kernel.h
#ifndef FYDELIS_JPG_KERNEL_H
#define FYDELIS_JPG_KERNEL_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int      width;
    int      height;
    uint8_t* rgb24; // Buffer RGB888 contíguo
} JpgImage;

// Verifica marcadores SOI (FF D8) e APP/DQT/SOF (FF E0..FF FE / FF DB / FF C0)
int jpg_has_soi_marker(const uint8_t* data, size_t size);

// Conversão acelerada SSE2 (4 pixels por iteração): Y, Cb, Cr -> RGB packed 0x00RRGGBB
// rdi = y_ptr, rsi = cb_ptr, rdx = cr_ptr, rcx = out_rgb32_ptr, r8 = pixel_count
extern void fyd_ycbcr_to_rgb32_sse2(
    const uint8_t* y_ptr,
    const uint8_t* cb_ptr,
    const uint8_t* cr_ptr,
    uint32_t* out_rgb32,
    size_t pixel_count
);

int jpg_dimensoes(const uint8_t*data,size_t size,int*largura,int*altura);
#endif