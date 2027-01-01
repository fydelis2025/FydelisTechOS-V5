// png_kernel.h
#ifndef FYDELIS_PNG_KERNEL_H
#define FYDELIS_PNG_KERNEL_H

#include <stdint.h>
#include <stddef.h>

// Funções fornecidas pelo seu kernel (sem libc)
extern void* fyd_kalloc(size_t size);
extern void  fyd_kfree(void* ptr);

typedef struct {
    unsigned width;
    unsigned height;
    uint8_t* rgba; // Buffer RGBA8888 alocado via fyd_kalloc
} PngDecoded;

// Valida assinatura PNG (8 bytes: 89 50 4E 47 0D 0A 1A 0A)
int png_is_valid_signature(const uint8_t* data, size_t size);

// Decodifica PNG completo para RGBA8888 usando fyd_kalloc
int png_decode_rgba(const uint8_t* data, size_t size, PngDecoded* out);

// Libera o buffer RGBA alocado
void png_free(PngDecoded* img);

// Blend simples com canal Alpha (para ícones/cursores sobre framebuffer 0x00RRGGBB)
void png_blit_alpha(const PngDecoded* img, uint32_t* fb, int fb_w, int fb_h, int dst_x, int dst_y);

#endif