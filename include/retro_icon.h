#ifndef RETRO_ICON_H
#define RETRO_ICON_H

#include <stdint.h>

/*
 * Icon source formats are independent of WM_PIXEL_FORMAT, which configures
 * the destination framebuffer at compile time. Rows are tightly packed.
 *
 * RGB565: native uint16_t words, row-major, 5:6:5. Each row requires
 *         width * sizeof(uint16_t) bytes; the complete image requires
 *         width * height * sizeof(uint16_t) bytes.
 * RGB888: native uint32_t words, row-major, 0x00RRGGBB. Each row requires
 *         width * sizeof(uint32_t) bytes; the complete image requires
 *         width * height * sizeof(uint32_t) bytes.
 * 1BPP:   MSB-first packed rows, each row rounded up to a byte. A row
 *         requires width / 8 + (width % 8 != 0) bytes; zero is transparent
 *         and one uses the caller's foreground colour.
 *
 * Colour keys are compared in the source format before conversion. The
 * WM_ICON_COLOUR_KEY_NONE sentinel disables colour-keying. For RGB565 keys
 * must fit in 16 bits; for RGB888 keys must fit in 24 bits. The key is ignored
 * for 1BPP resources.
 *
 * The descriptor has no backing-buffer length or row-stride field. Callers
 * must provide valid immutable storage of the required size for every row.
 * The renderer checks that pitch and total-size arithmetic fit in size_t,
 * but cannot verify the actual allocation length. Colour-word reads use
 * memcpy, so source arrays need not be naturally aligned.
 */
typedef enum {
    WM_ICON_PIXEL_1BPP = 1,
    WM_ICON_PIXEL_RGB565 = 2,
    WM_ICON_PIXEL_RGB888 = 3
} wm_icon_pixel_type;

#define WM_ICON_COLOUR_KEY_NONE UINT32_MAX

typedef struct icon_t_ {
    uint16_t width;
    uint16_t height;
    uint8_t pixel_type;       /* wm_icon_pixel_type */
    uint32_t colour_key;      /* RGB565/RGB888; ignored for 1BPP */
    const void *icon_pixels;  /* const uint16_t*, uint32_t*, or packed bytes */
} icon_t;

#endif /* RETRO_ICON_H */
