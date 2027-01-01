// mb2_fb.c
#include "graphics/fb.h"
int fb_from_multiboot2(uint64_t,uint64_t,FydFramebuffer*);

#define MB2_TAG_END         0
#define MB2_TAG_FRAMEBUFFER 8

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type; // 1 = RGB indexed/direct
    uint8_t  reserved;
    uint8_t  red_field_position;
    uint8_t  red_mask_size;
    uint8_t  green_field_position;
    uint8_t  green_mask_size;
    uint8_t  blue_field_position;
    uint8_t  blue_mask_size;
} Mb2TagFramebuffer;

int fb_from_multiboot2(uint64_t mbi_addr, uint64_t hhdm_offset, FydFramebuffer* out) {
    if (!mbi_addr || !out) return -1;

    uint32_t total_size = *(const uint32_t*)(uintptr_t)(mbi_addr + hhdm_offset);
    if (total_size < 8u || total_size > 16u*1024u*1024u) return -3;
    const uint8_t* ptr  = (const uint8_t*)(uintptr_t)(mbi_addr + hhdm_offset + 8u);
    const uint8_t* end  = (const uint8_t*)(uintptr_t)(mbi_addr + hhdm_offset + total_size);

    while (ptr < end) {
        uint32_t type = *(const uint32_t*)ptr;
        uint32_t size = *(const uint32_t*)(ptr + 4u);
        if (size < 8u) break;

        if (type == MB2_TAG_FRAMEBUFFER && size >= sizeof(Mb2TagFramebuffer) && ptr + size <= end) {
            const Mb2TagFramebuffer* fb = (const Mb2TagFramebuffer*)ptr;
            out->addr      = (uint32_t*)(uintptr_t)(fb->framebuffer_addr + hhdm_offset);
            out->width     = fb->framebuffer_width;
            out->height    = fb->framebuffer_height;
            out->pitch     = fb->framebuffer_pitch;
            out->bpp       = fb->framebuffer_bpp;
            out->red_pos   = fb->red_field_position;
            out->green_pos = fb->green_field_position;
            out->blue_pos  = fb->blue_field_position;
            if (!out->addr || !out->width || !out->height || out->width>16384 || out->height>16384 || out->bpp!=32 || out->pitch < out->width*4u) return -4;
            return 0;
        }

        if (type == MB2_TAG_END) break;
        ptr += (size + 7u) & ~7u; // Tags Multiboot2 são alinhadas a 8 bytes
    }
    return -2;
}