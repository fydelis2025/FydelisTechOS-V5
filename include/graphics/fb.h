// fb.h
#ifndef FYDELIS_FB_H
#define FYDELIS_FB_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t* addr;       // Ponteiro para o início do framebuffer (mapeado na memória virtual)
    uint32_t  width;      // Largura em pixels
    uint32_t  height;     // Altura em pixels
    uint32_t  pitch;      // Bytes por linha (stride)
    uint8_t   bpp;        // Bits por pixel (ex.: 32)
    uint8_t   red_pos;    // Posição do bit inicial do canal vermelho (ex.: 16)
    uint8_t   green_pos;  // Posição do bit inicial do canal verde (ex.: 8)
    uint8_t   blue_pos;   // Posição do bit inicial do canal azul (ex.: 0)
} FydFramebuffer;

int fb_from_multiboot2(uint64_t mbi_addr,uint64_t hhdm_offset,FydFramebuffer*out);
#endif