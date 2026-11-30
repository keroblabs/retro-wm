#include "retro_wm.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: check failed: %s", __FILE__, __LINE__, #condition); fputc(10, stderr); return false; } } while (0)

static wm_pixel pattern_pixel(size_t index)
{
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    return (wm_pixel)(UINT32_C(0x2000) +
                      (uint32_t)index * UINT32_C(0x0137));
#else
    return (wm_pixel)(UINT32_C(0x5a000000) +
                      (uint32_t)index * UINT32_C(0x00010101));
#endif
}

static void initialize_pattern(wm_pixel *pixels, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        pixels[i] = pattern_pixel(i);
    }
}

static wm_pixel expected_rgb565(uint16_t value)
{
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    return (wm_pixel)value;
#else
    switch (value) {
    case UINT16_C(0x1234): return (wm_pixel)UINT32_C(0xff1045a5);
    case UINT16_C(0xf81f): return (wm_pixel)UINT32_C(0xffff00ff);
    case UINT16_C(0xffff): return (wm_pixel)UINT32_C(0xffffffff);
    case UINT16_C(0x07e0): return (wm_pixel)UINT32_C(0xff00ff00);
    case UINT16_C(0xf800): return (wm_pixel)UINT32_C(0xffff0000);
    case UINT16_C(0x001f): return (wm_pixel)UINT32_C(0xff0000ff);
    default: return (wm_pixel)0;
    }
#endif
}

static wm_pixel expected_rgb888(uint32_t value)
{
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    switch (value) {
    case UINT32_C(0x00123456):
    case UINT32_C(0x00123457): return (wm_pixel)UINT16_C(0x11aa);
    case UINT32_C(0x00ffffff): return (wm_pixel)UINT16_C(0xffff);
    case UINT32_C(0x00102030): return (wm_pixel)UINT16_C(0x1106);
    case UINT32_C(0x00abcdef): return (wm_pixel)UINT16_C(0xae7d);
    default: return (wm_pixel)0;
    }
#else
    return (wm_pixel)(UINT32_C(0xff000000) | value);
#endif
}

static wm_pixel expected_foreground(void)
{
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    return (wm_pixel)UINT16_C(0xfc08);
#else
    return (wm_pixel)UINT32_C(0xffff8040);
#endif
}

static bool check_guards_and_padding(const wm_pixel *storage,
                                    const wm_pixel *before,
                                    size_t storage_count, size_t base,
                                    size_t height, size_t stride, size_t width)
{
    for (size_t i = 0; i < base; ++i) {
        CHECK(storage[i] == before[i]);
    }
    for (size_t y = 0; y < height; ++y) {
        for (size_t x = width; x < stride; ++x) {
            size_t index = base + y * stride + x;
            CHECK(storage[index] == before[index]);
        }
    }
    size_t end = base + height * stride;
    for (size_t i = end; i < storage_count; ++i) {
        CHECK(storage[i] == before[i]);
    }
    return true;
}

static bool test_rgb565_keys_and_conversion(void)
{
    enum { BASE = 2, STRIDE = 6, STORAGE_COUNT = 10 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    wm_framebuffer fb = { storage + BASE, 4, 1, STRIDE };
    wm_canvas canvas = { &fb, { 0, 0, 4, 1 }, 0, 0 };
    const uint16_t pixels[4] = {
        UINT16_C(0x1234), UINT16_C(0xf81f),
        UINT16_C(0xffff), UINT16_C(0x07e0)
    };
    icon_t icon = {
        4, 1, WM_ICON_PIXEL_RGB565, UINT32_C(0x0000f81f), pixels
    };

    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    CHECK(fb.pixels[0] == expected_rgb565(UINT16_C(0x1234)));
    CHECK(fb.pixels[1] == before[BASE + 1]);
    CHECK(fb.pixels[2] == expected_rgb565(UINT16_C(0xffff)));
    CHECK(fb.pixels[3] == expected_rgb565(UINT16_C(0x07e0)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 4));

    memcpy(storage, before, sizeof(storage));
    icon.colour_key = WM_ICON_COLOUR_KEY_NONE;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    CHECK(fb.pixels[0] == expected_rgb565(UINT16_C(0x1234)));
    CHECK(fb.pixels[1] == expected_rgb565(UINT16_C(0xf81f)));
    CHECK(fb.pixels[2] == expected_rgb565(UINT16_C(0xffff)));
    CHECK(fb.pixels[3] == expected_rgb565(UINT16_C(0x07e0)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 4));

    memcpy(storage, before, sizeof(storage));
    icon_t keyed_white = {
        1, 1, WM_ICON_PIXEL_RGB565, UINT32_C(0x0000ffff), &pixels[2]
    };
    CHECK(wm_canvas_icon(&canvas, 2, 0, &keyed_white, 0) == WM_OK);
    CHECK(memcmp(storage, before, sizeof(storage)) == 0);
    return true;
}

static bool test_rgb888_keys_and_conversion(void)
{
    enum { BASE = 2, STRIDE = 6, STORAGE_COUNT = 10 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    wm_framebuffer fb = { storage + BASE, 4, 1, STRIDE };
    wm_canvas canvas = { &fb, { 0, 0, 4, 1 }, 0, 0 };
    const uint32_t pixels[4] = {
        UINT32_C(0xab123456), UINT32_C(0x00123457),
        UINT32_C(0x00ffffff), UINT32_C(0x00102030)
    };
    icon_t icon = {
        4, 1, WM_ICON_PIXEL_RGB888, UINT32_C(0x00123456), pixels
    };

    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    CHECK(fb.pixels[0] == before[BASE]);
    CHECK(fb.pixels[1] == expected_rgb888(UINT32_C(0x00123457)));
    CHECK(fb.pixels[2] == expected_rgb888(UINT32_C(0x00ffffff)));
    CHECK(fb.pixels[3] == expected_rgb888(UINT32_C(0x00102030)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 4));

    memcpy(storage, before, sizeof(storage));
    icon.colour_key = WM_ICON_COLOUR_KEY_NONE;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    CHECK(fb.pixels[0] == expected_rgb888(UINT32_C(0x00123456)));
    CHECK(fb.pixels[1] == expected_rgb888(UINT32_C(0x00123457)));
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    CHECK(fb.pixels[0] == fb.pixels[1]);
#endif
    CHECK(fb.pixels[2] == expected_rgb888(UINT32_C(0x00ffffff)));
    CHECK(fb.pixels[3] == expected_rgb888(UINT32_C(0x00102030)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 4));

    memcpy(storage, before, sizeof(storage));
    const uint32_t magenta = UINT32_C(0x00ff00ff);
    icon_t keyed_magenta = {
        1, 1, WM_ICON_PIXEL_RGB888, UINT32_C(0x00ff00ff), &magenta
    };
    CHECK(wm_canvas_icon(&canvas, 0, 0, &keyed_magenta, 0) == WM_OK);
    CHECK(fb.pixels[0] == before[BASE]);
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 4));

    const uint32_t white = UINT32_C(0x00ffffff);
    icon_t keyed_white = {
        1, 1, WM_ICON_PIXEL_RGB888, UINT32_C(0x00ffffff), &white
    };
    CHECK(wm_canvas_icon(&canvas, 2, 0, &keyed_white, 0) == WM_OK);
    CHECK(fb.pixels[2] == before[BASE + 2]);
    return true;
}

static bool test_packed_1bpp_rows(void)
{
    enum { BASE = 2, WIDTH = 10, HEIGHT = 2, STRIDE = 13, STORAGE_COUNT = 30 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    wm_framebuffer fb = { storage + BASE, WIDTH, HEIGHT, STRIDE };
    wm_canvas canvas = { &fb, { 0, 0, WIDTH, HEIGHT }, 0, 0 };
    const uint8_t pixels[4] = { UINT8_C(0xb1), UINT8_C(0xff),
                                UINT8_C(0x4c), UINT8_C(0xbf) };
    const uint8_t expected_bits[2][10] = {
        { 1, 0, 1, 1, 0, 0, 0, 1, 1, 1 },
        { 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 }
    };
    icon_t icon = {
        WIDTH, HEIGHT, WM_ICON_PIXEL_1BPP, UINT32_C(0xdeadbeef), pixels
    };

    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon,
                        WM_RGB(255, 128, 64)) == WM_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            size_t index = BASE + y * STRIDE + x;
            wm_pixel expected = expected_bits[y][x] != 0u
                                    ? expected_foreground()
                                    : before[index];
            CHECK(fb.pixels[y * STRIDE + x] == expected);
        }
    }
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   HEIGHT, STRIDE, WIDTH));
    return true;
}

static bool test_unaligned_colour_sources(void)
{
    enum { BASE = 2, STRIDE = 4, STORAGE_COUNT = 8 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    union {
        uint32_t alignment;
        uint8_t bytes[1 + 2 * sizeof(uint16_t)];
    } source565;
    const uint16_t pixels565[2] = {
        UINT16_C(0x1234), UINT16_C(0xf81f)
    };
    memcpy(source565.bytes + 1, pixels565, sizeof(pixels565));

    wm_framebuffer fb = { storage + BASE, 2, 1, STRIDE };
    wm_canvas canvas = { &fb, { 0, 0, 2, 1 }, 0, 0 };
    icon_t icon565 = {
        2, 1, WM_ICON_PIXEL_RGB565, WM_ICON_COLOUR_KEY_NONE,
        source565.bytes + 1
    };
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon565, 0) == WM_OK);
    CHECK(fb.pixels[0] == expected_rgb565(UINT16_C(0x1234)));
    CHECK(fb.pixels[1] == expected_rgb565(UINT16_C(0xf81f)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 2));

    memcpy(storage, before, sizeof(storage));
    union {
        uint32_t alignment;
        uint8_t bytes[1 + 2 * sizeof(uint32_t)];
    } source888;
    const uint32_t pixels888[2] = {
        UINT32_C(0x00123456), UINT32_C(0x00abcdef)
    };
    memcpy(source888.bytes + 1, pixels888, sizeof(pixels888));
    icon_t icon888 = {
        2, 1, WM_ICON_PIXEL_RGB888, WM_ICON_COLOUR_KEY_NONE,
        source888.bytes + 1
    };
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon888, 0) == WM_OK);
    CHECK(fb.pixels[0] == expected_rgb888(UINT32_C(0x00123456)));
    CHECK(fb.pixels[1] == expected_rgb888(UINT32_C(0x00abcdef)));
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   1, STRIDE, 2));
    return true;
}

static bool test_canvas_and_framebuffer_clipping(void)
{
    enum { BASE = 2, WIDTH = 4, HEIGHT = 3, STRIDE = 6, STORAGE_COUNT = 22 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    const uint16_t pixels[12] = {
        UINT16_C(0xf800), UINT16_C(0x07e0), UINT16_C(0x001f), UINT16_C(0xffff),
        UINT16_C(0x07e0), UINT16_C(0x001f), UINT16_C(0xffff), UINT16_C(0xf800),
        UINT16_C(0x001f), UINT16_C(0xffff), UINT16_C(0xf800), UINT16_C(0x07e0)
    };
    icon_t icon = {
        WIDTH, HEIGHT, WM_ICON_PIXEL_RGB565, WM_ICON_COLOUR_KEY_NONE, pixels
    };
    wm_framebuffer fb = { storage + BASE, WIDTH, HEIGHT, STRIDE };
    wm_canvas canvas = { &fb, { 2, 1, 2, 2 }, 1, 1 };

    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            size_t index = BASE + y * STRIDE + x;
            wm_pixel expected = before[index];
            if (x >= 2u && y >= 1u) {
                size_t source_index = (y - 1u) * WIDTH + (x - 1u);
                expected = expected_rgb565(pixels[source_index]);
            }
            CHECK(fb.pixels[y * STRIDE + x] == expected);
        }
    }
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   HEIGHT, STRIDE, WIDTH));

    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));
    canvas.clip.x = -10;
    canvas.clip.y = -10;
    canvas.clip.width = 20;
    canvas.clip.height = 20;
    canvas.origin_x = -1;
    canvas.origin_y = -1;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            size_t index = BASE + y * STRIDE + x;
            wm_pixel expected = before[index];
            if (x < 3u && y < 2u) {
                size_t source_index = (y + 1u) * WIDTH + (x + 1u);
                expected = expected_rgb565(pixels[source_index]);
            }
            CHECK(fb.pixels[y * STRIDE + x] == expected);
        }
    }
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   HEIGHT, STRIDE, WIDTH));
    return true;
}

static bool test_extreme_coordinates_and_empty_clips(void)
{
    enum { BASE = 2, WIDTH = 2, HEIGHT = 2, STRIDE = 4, STORAGE_COUNT = 12 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    const uint16_t pixels[4] = {
        UINT16_C(0xf800), UINT16_C(0x07e0),
        UINT16_C(0x001f), UINT16_C(0xffff)
    };
    icon_t icon = {
        WIDTH, HEIGHT, WM_ICON_PIXEL_RGB565, WM_ICON_COLOUR_KEY_NONE, pixels
    };
    wm_framebuffer fb = { storage + BASE, WIDTH, HEIGHT, STRIDE };
    wm_canvas canvas = { &fb, { 0, 0, WIDTH, HEIGHT }, 0, 0 };

    CHECK(wm_canvas_icon(&canvas, INT32_MIN, 0, &icon, 0) == WM_OK);
    CHECK(wm_canvas_icon(&canvas, INT32_MAX, 0, &icon, 0) == WM_OK);
    CHECK(wm_canvas_icon(&canvas, 0, INT32_MIN, &icon, 0) == WM_OK);
    CHECK(wm_canvas_icon(&canvas, 0, INT32_MAX, &icon, 0) == WM_OK);
    canvas.clip.width = 0;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    canvas.clip.x = INT32_MAX;
    canvas.clip.y = INT32_MAX;
    canvas.clip.width = INT32_MAX;
    canvas.clip.height = INT32_MAX;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_OK);
    CHECK(memcmp(storage, before, sizeof(storage)) == 0);

    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));
    canvas.clip = (wm_rect){ 0, 0, WIDTH, HEIGHT };
    canvas.origin_x = INT32_MIN;
    canvas.origin_y = 0;
    CHECK(wm_canvas_icon(&canvas, INT32_MAX, 0, &icon, 0) == WM_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            size_t index = BASE + y * STRIDE + x;
            wm_pixel expected = before[index];
            if (x == 0u) {
                expected = expected_rgb565(pixels[y * WIDTH + 1u]);
            }
            CHECK(fb.pixels[y * STRIDE + x] == expected);
        }
    }
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   HEIGHT, STRIDE, WIDTH));

    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));
    canvas.origin_x = 0;
    canvas.origin_y = INT32_MIN;
    CHECK(wm_canvas_icon(&canvas, 0, INT32_MAX, &icon, 0) == WM_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            size_t index = BASE + y * STRIDE + x;
            wm_pixel expected = before[index];
            if (y == 0u) {
                expected = expected_rgb565(pixels[WIDTH + x]);
            }
            CHECK(fb.pixels[y * STRIDE + x] == expected);
        }
    }
    CHECK(check_guards_and_padding(storage, before, STORAGE_COUNT, BASE,
                                   HEIGHT, STRIDE, WIDTH));
    return true;
}

static bool test_invalid_arguments_and_geometry(void)
{
    enum { BASE = 2, STORAGE_COUNT = 16 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    const uint16_t source[] = { UINT16_C(0xffff) };
    icon_t icon = {
        1, 1, WM_ICON_PIXEL_RGB565, WM_ICON_COLOUR_KEY_NONE, source
    };
    wm_framebuffer fb = { storage + BASE, 4, 2, 6 };
    wm_canvas canvas = { &fb, { 0, 0, 4, 2 }, 0, 0 };

    CHECK(wm_canvas_icon(NULL, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    CHECK(wm_canvas_icon(&canvas, 0, 0, NULL, 0) == WM_ERROR_ARGUMENT);
    wm_canvas no_framebuffer = canvas;
    no_framebuffer.framebuffer = NULL;
    CHECK(wm_canvas_icon(&no_framebuffer, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);

    icon.icon_pixels = NULL;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    icon.icon_pixels = source;
    icon.width = 0;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    icon.width = 1;
    icon.height = 0;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    icon.height = 1;
    icon.pixel_type = 99;
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    icon.pixel_type = WM_ICON_PIXEL_RGB565;
    icon.colour_key = UINT32_C(0x00010000);
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    icon.pixel_type = WM_ICON_PIXEL_RGB888;
    icon.colour_key = UINT32_C(0x01000000);
    CHECK(wm_canvas_icon(&canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);

    icon.pixel_type = WM_ICON_PIXEL_RGB565;
    icon.colour_key = WM_ICON_COLOUR_KEY_NONE;
    wm_canvas bad_clip = canvas;
    bad_clip.clip.width = -1;
    CHECK(wm_canvas_icon(&bad_clip, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_clip = canvas;
    bad_clip.clip.height = -1;
    CHECK(wm_canvas_icon(&bad_clip, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);

    wm_framebuffer bad_fb = fb;
    wm_canvas bad_canvas = canvas;
    bad_canvas.framebuffer = &bad_fb;
    bad_fb.pixels = NULL;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb = fb;
    bad_fb.width = 0;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb = fb;
    bad_fb.height = 0;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb = fb;
    bad_fb.width = -1;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb = fb;
    bad_fb.height = -1;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb = fb;
    bad_fb.stride_pixels = 3;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb.width = 1;
    bad_fb.height = 2;
    bad_fb.stride_pixels = SIZE_MAX;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
    bad_fb.width = 1;
    bad_fb.height = 1;
    bad_fb.stride_pixels = SIZE_MAX / sizeof(wm_pixel) + 1u;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
#if SIZE_MAX < INT32_MAX
    bad_fb.width = INT32_MAX;
    bad_fb.height = 1;
    bad_fb.stride_pixels = SIZE_MAX;
    CHECK(wm_canvas_icon(&bad_canvas, 0, 0, &icon, 0) == WM_ERROR_ARGUMENT);
#endif

    CHECK(memcmp(storage, before, sizeof(storage)) == 0);
    return true;
}

static bool test_source_extent_overflow(void)
{
#if SIZE_MAX <= UINT32_MAX
    enum { BASE = 2, STORAGE_COUNT = 6 };
    wm_pixel storage[STORAGE_COUNT];
    wm_pixel before[STORAGE_COUNT];
    initialize_pattern(storage, STORAGE_COUNT);
    memcpy(before, storage, sizeof(storage));

    uint8_t one_byte = 0;
    wm_framebuffer fb = { storage + BASE, 1, 1, 1 };
    wm_canvas canvas = { &fb, { 0, 0, 0, 0 }, 0, 0 };
    icon_t large565 = {
        UINT16_MAX, UINT16_MAX, WM_ICON_PIXEL_RGB565,
        WM_ICON_COLOUR_KEY_NONE, &one_byte
    };
    icon_t large888 = {
        UINT16_MAX, UINT16_MAX, WM_ICON_PIXEL_RGB888,
        WM_ICON_COLOUR_KEY_NONE, &one_byte
    };
    CHECK(wm_canvas_icon(&canvas, 0, 0, &large565, 0) == WM_ERROR_ARGUMENT);
    CHECK(wm_canvas_icon(&canvas, 0, 0, &large888, 0) == WM_ERROR_ARGUMENT);
#if SIZE_MAX <= UINT16_MAX
    icon_t large1bpp = {
        UINT16_MAX, UINT16_MAX, WM_ICON_PIXEL_1BPP,
        WM_ICON_COLOUR_KEY_NONE, &one_byte
    };
    CHECK(wm_canvas_icon(&canvas, 0, 0, &large1bpp, 0) == WM_ERROR_ARGUMENT);
#endif
    CHECK(memcmp(storage, before, sizeof(storage)) == 0);
#endif
    return true;
}

int main(void)
{
    struct test_case {
        const char *name;
        bool (*run)(void);
    } tests[] = {
        { "RGB565 keys and conversion", test_rgb565_keys_and_conversion },
        { "RGB888 keys and conversion", test_rgb888_keys_and_conversion },
        { "packed 1bpp rows", test_packed_1bpp_rows },
        { "unaligned colour sources", test_unaligned_colour_sources },
        { "canvas and framebuffer clipping", test_canvas_and_framebuffer_clipping },
        { "extreme coordinates and empty clips", test_extreme_coordinates_and_empty_clips },
        { "invalid arguments and geometry", test_invalid_arguments_and_geometry },
        { "source extent overflow", test_source_extent_overflow }
    };

    size_t count = sizeof(tests) / sizeof(tests[0]);
    for (size_t i = 0; i < count; ++i) {
        if (!tests[i].run()) {
            fprintf(stderr, "FAILED: %s", tests[i].name);
            fputc(10, stderr);
            return 1;
        }
        if (tests[i].run == test_source_extent_overflow) {
#if SIZE_MAX <= UINT32_MAX
            printf("PASS: RGB source extent overflow");
#else
            printf("SKIP: RGB source extent overflow (not expressible with this size_t)");
#endif
            fputc(10, stdout);
#if SIZE_MAX <= UINT16_MAX
            printf("PASS: 1bpp source extent overflow");
#else
            printf("SKIP: 1bpp source extent overflow (not expressible with this size_t)");
#endif
            fputc(10, stdout);
        } else {
            printf("PASS: %s", tests[i].name);
            fputc(10, stdout);
        }
    }
    return 0;
}
