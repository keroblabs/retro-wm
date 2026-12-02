#include "retro_ui.h"
#include "retro_desktop.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); return false; } } while (0)

enum { TEST_WIDTH = 640, TEST_HEIGHT = 480, TEST_STRIDE = TEST_WIDTH + 3 };

static const uint16_t transparent_pixels[
    WM_DESKTOP_ICON_IMAGE_WIDTH * WM_DESKTOP_ICON_IMAGE_HEIGHT] = {0};
static const uint16_t synthetic_pixels[
    WM_DESKTOP_ICON_IMAGE_WIDTH * WM_DESKTOP_ICON_IMAGE_HEIGHT] = {
    [16 * WM_DESKTOP_ICON_IMAGE_WIDTH + 8] = UINT16_C(0xf800),
    [16 * WM_DESKTOP_ICON_IMAGE_WIDTH + 9] = UINT16_C(0x001f),
    [60 * WM_DESKTOP_ICON_IMAGE_WIDTH + 12] = UINT16_C(0x07e0)
};
static const uint8_t one_bit_pixels[
    WM_DESKTOP_ICON_IMAGE_WIDTH * WM_DESKTOP_ICON_IMAGE_HEIGHT / 8] = {0x80};

static icon_t transparent_image(void)
{
    return (icon_t){
        .width = WM_DESKTOP_ICON_IMAGE_WIDTH,
        .height = WM_DESKTOP_ICON_IMAGE_HEIGHT,
        .pixel_type = WM_ICON_PIXEL_RGB565,
        .colour_key = 0,
        .icon_pixels = transparent_pixels
    };
}

static icon_t synthetic_image(void)
{
    return (icon_t){
        .width = WM_DESKTOP_ICON_IMAGE_WIDTH,
        .height = WM_DESKTOP_ICON_IMAGE_HEIGHT,
        .pixel_type = WM_ICON_PIXEL_RGB565,
        .colour_key = 0,
        .icon_pixels = synthetic_pixels
    };
}

static uint16_t synthetic_source_pixel(int32_t x, int32_t y)
{
    if (x == 8 && y == 16) return UINT16_C(0xf800);
    if (x == 9 && y == 16) return UINT16_C(0x001f);
    if (x == 12 && y == 60) return UINT16_C(0x07e0);
    return 0;
}

static wm_pixel *allocate_pixels(size_t stride, int32_t height, wm_pixel value)
{
    if (height <= 0 || stride > SIZE_MAX / (size_t)height) return NULL;
    size_t count = stride * (size_t)height;
    if (count > SIZE_MAX / sizeof(wm_pixel)) return NULL;
    wm_pixel *pixels = malloc(count * sizeof(*pixels));
    if (pixels == NULL) return NULL;
    for (size_t i = 0; i < count; ++i) pixels[i] = value;
    return pixels;
}

static wm_pixel pixel_at(const wm_pixel *pixels, size_t stride,
                         int32_t x, int32_t y)
{
    return pixels[(size_t)y * stride + (size_t)x];
}

static wm_pixel expected_background(const wm_theme *theme, int32_t x, int32_t y)
{
    wm_color colour = ((x ^ y) & 1) == 0
                    ? theme->desktop.background
                    : theme->desktop.alternate_background;
    return wm_color_to_pixel(colour);
}

static wm_pixel native_rgb565(uint16_t value)
{
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
    return (wm_pixel)value;
#else
    uint32_t red = (value >> 11) & 0x1f;
    uint32_t green = (value >> 5) & 0x3f;
    uint32_t blue = value & 0x1f;
    red = (red << 3) | (red >> 2);
    green = (green << 2) | (green >> 4);
    blue = (blue << 3) | (blue >> 2);
    return wm_color_to_pixel(WM_RGB(red, green, blue));
#endif
}

static bool padding_is_unchanged(const wm_pixel *pixels, size_t stride,
                                 int32_t width, int32_t height,
                                 wm_pixel sentinel)
{
    for (int32_t y = 0; y < height; ++y) {
        for (size_t x = (size_t)width; x < stride; ++x) {
            if (pixels[(size_t)y * stride + x] != sentinel) return false;
        }
    }
    return true;
}

static bool point_in_rect(wm_rect rect, int32_t x, int32_t y)
{
    return x >= rect.x && y >= rect.y &&
           (int64_t)x < (int64_t)rect.x + rect.width &&
           (int64_t)y < (int64_t)rect.y + rect.height;
}

static bool caption_matches_lines(const wm_pixel *actual, int32_t width,
                                 int32_t height, size_t stride,
                                 const wm_theme *theme, wm_rect content,
                                 int32_t screen_offset_y, bool selected,
                                 const char *const lines[], size_t line_count)
{
    if (actual == NULL || theme == NULL || lines == NULL ||
        line_count == 0 || line_count > 2 || content.x < 0 ||
        (int64_t)content.x + WM_DESKTOP_ICON_CAPTION_WIDTH > width) {
        return false;
    }

    int32_t band_y = screen_offset_y + content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
    if (band_y < 0 ||
        (int64_t)band_y + WM_DESKTOP_ICON_CAPTION_HEIGHT > height) {
        return false;
    }

    wm_pixel *expected = allocate_pixels(stride, height, 0);
    if (expected == NULL) return false;
    for (int32_t row = 0; row < WM_DESKTOP_ICON_CAPTION_HEIGHT; ++row) {
        int32_t y = band_y + row;
        int32_t desktop_y = y - screen_offset_y;
        for (int32_t col = 0; col < WM_DESKTOP_ICON_CAPTION_WIDTH; ++col) {
            int32_t x = content.x + col;
            expected[(size_t)y * stride + (size_t)x] = selected
                ? wm_color_to_pixel(theme->icon.selection_background)
                : expected_background(theme, x, desktop_y);
        }
    }

    wm_framebuffer expected_framebuffer = {
        .pixels = expected, .width = width, .height = height,
        .stride_pixels = stride
    };
    wm_canvas canvas = {
        .framebuffer = &expected_framebuffer,
        .clip = {content.x, band_y, WM_DESKTOP_ICON_CAPTION_WIDTH,
                 WM_DESKTOP_ICON_CAPTION_HEIGHT},
        .origin_x = 0, .origin_y = 0
    };
    wm_color colour = selected ? theme->icon.selected_caption_text
                               : theme->icon.caption_text;
    bool valid = true;
    for (size_t i = 0; i < line_count; ++i) {
        size_t length = strlen(lines[i]);
        if (length > WM_DESKTOP_ICON_CAPTION_LINE_CHARS) {
            valid = false;
            break;
        }
        int32_t text_x = content.x +
            (WM_DESKTOP_ICON_CAPTION_WIDTH - (int32_t)length * WM_TEXT_WIDTH) / 2;
        int32_t text_y = band_y + (line_count == 1
            ? (WM_DESKTOP_ICON_CAPTION_HEIGHT - WM_TEXT_HEIGHT) / 2
            : (int32_t)i * (WM_TEXT_HEIGHT + 4));
        wm_canvas_text(&canvas, text_x, text_y, lines[i], colour);
    }

    if (valid) {
        for (int32_t y = band_y; y < band_y + WM_DESKTOP_ICON_CAPTION_HEIGHT; ++y) {
            for (int32_t x = content.x;
                 x < content.x + WM_DESKTOP_ICON_CAPTION_WIDTH; ++x) {
                if (pixel_at(actual, stride, x, y) !=
                    pixel_at(expected, stride, x, y)) {
                    valid = false;
                    break;
                }
            }
            if (!valid) break;
        }
    }
    free(expected);
    return valid;
}

static bool find_caption_ink(const wm_pixel *pixels, size_t stride,
                             int32_t width, int32_t height,
                             const wm_theme *theme, wm_rect content,
                             int32_t screen_offset_y, bool selected,
                             const char *line, size_t line_count,
                             size_t line_index, int32_t max_y_exclusive,
                             int32_t *ink_x, int32_t *ink_y)
{
    size_t length = strlen(line);
    if (pixels == NULL || theme == NULL || line_count == 0 || line_count > 2 ||
        line_index >= line_count || length == 0 ||
        length > WM_DESKTOP_ICON_CAPTION_LINE_CHARS || ink_x == NULL || ink_y == NULL) {
        return false;
    }

    int32_t band_y = screen_offset_y + content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
    int32_t text_x = content.x +
        (WM_DESKTOP_ICON_CAPTION_WIDTH - (int32_t)length * WM_TEXT_WIDTH) / 2;
    int32_t text_y = band_y + (line_count == 1
        ? (WM_DESKTOP_ICON_CAPTION_HEIGHT - WM_TEXT_HEIGHT) / 2
        : (int32_t)line_index * (WM_TEXT_HEIGHT + 4));
    int32_t bottom = text_y + WM_TEXT_HEIGHT;
    if (max_y_exclusive >= 0 && bottom > max_y_exclusive) {
        bottom = max_y_exclusive;
    }
    if (bottom > height) bottom = height;

    for (int32_t y = text_y; y < bottom; ++y) {
        for (int32_t x = text_x; x < text_x + (int32_t)length * WM_TEXT_WIDTH; ++x) {
            wm_pixel background = selected
                ? wm_color_to_pixel(theme->icon.selection_background)
                : expected_background(theme, x, y - screen_offset_y);
            if (pixel_at(pixels, stride, x, y) != background) {
                *ink_x = x;
                *ink_y = y;
                return true;
            }
        }
    }
    return false;
}

static bool outside_caption_matches_desktop(const wm_pixel *pixels,
                                            size_t stride, int32_t width,
                                            int32_t height,
                                            const wm_theme *theme,
                                            wm_rect content)
{
    int32_t caption_top = content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
    int32_t caption_bottom = caption_top + WM_DESKTOP_ICON_CAPTION_HEIGHT;
    for (int32_t y = 0; y < height; ++y) {
        for (int32_t x = 0; x < width; ++x) {
            if (x >= content.x && x < content.x + WM_DESKTOP_ICON_CAPTION_WIDTH &&
                y >= caption_top && y < caption_bottom) {
                continue;
            }
            wm_pixel expected = expected_background(theme, x, y);
            if (x >= content.x && x < content.x + WM_DESKTOP_ICON_IMAGE_WIDTH &&
                y >= content.y && y < content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT) {
                uint16_t source = synthetic_source_pixel(x - content.x,
                                                         y - content.y);
                if (source != 0) expected = native_rgb565(source);
            }
            if (pixel_at(pixels, stride, x, y) != expected) return false;
        }
    }
    return true;
}

static void make_test_menus(rm_item items[RM_MAX_ITEMS], rm_menu menus[1],
                            char label[65])
{
    memset(label, 'X', 64);
    label[64] = '\0';
    for (size_t i = 0; i < RM_MAX_ITEMS; ++i) {
        items[i] = (rm_item){
            .type = RM_ITEM_COMMAND, .label = label, .shortcut = label,
            .command = (uint32_t)i + 1, .enabled = true, .checked = false
        };
    }
    menus[0] = (rm_menu){.label = "File", .items = items, .count = RM_MAX_ITEMS};
}

static bool test_theme_defaults_and_one_bit_rendering(void)
{
    const wm_color black = WM_RGB(0, 0, 0);
    const wm_color white = WM_RGB(255, 255, 255);
    const wm_color dark = WM_RGB(25, 33, 48);
    wm_theme colour = wm_theme_colour();
    wm_theme monochrome = wm_theme_monochrome();
    CHECK(colour.icon.selection_background == white);
    CHECK(colour.icon.caption_text == dark);
    CHECK(colour.icon.selected_caption_text == black);
    CHECK(colour.icon.one_bit_foreground == dark);
    CHECK(monochrome.icon.selection_background == white);
    CHECK(monochrome.icon.caption_text == black);
    CHECK(monochrome.icon.selected_caption_text == black);
    CHECK(monochrome.icon.one_bit_foreground == black);

    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(9, 8, 7));
    wm_pixel *pixels = allocate_pixels(TEST_STRIDE, TEST_HEIGHT, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE};
    wm_context context;
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);
    colour.icon.one_bit_foreground = WM_RGB(12, 210, 45);
    CHECK(wm_set_theme(&context, &colour) == WM_OK);
    icon_t image = {
        .width = WM_DESKTOP_ICON_IMAGE_WIDTH,
        .height = WM_DESKTOP_ICON_IMAGE_HEIGHT,
        .pixel_type = WM_ICON_PIXEL_1BPP,
        .colour_key = WM_ICON_COLOUR_KEY_NONE,
        .icon_pixels = one_bit_pixels
    };
    wm_desktop_icon_desc desc = {.image = &image, .caption = "One", .action_id = 3};
    wm_icon_id id;
    CHECK(wm_desktop_add_icon(&context, &desc, &id) == WM_OK);
    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&context, id, &content) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x, content.y) ==
          wm_color_to_pixel(colour.icon.one_bit_foreground));
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 1, content.y) ==
          expected_background(&colour, content.x + 1, content.y));
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));
    free(pixels);
    return true;
}

static bool test_layout_and_lifecycle(void)
{
    wm_context context;
    icon_t image = transparent_image();
    wm_desktop_icon_desc desc = {
        .image = &image, .caption = "Floppy Disk", .action_id = 1
    };
    wm_icon_id ids[WM_DESKTOP_MAX_ICONS];
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);

    for (size_t i = 0; i < WM_DESKTOP_MAX_ICONS; ++i) {
        desc.action_id = (uint32_t)i + 1;
        CHECK(wm_desktop_add_icon(&context, &desc, &ids[i]) == WM_OK);
        CHECK(ids[i] != WM_NO_ICON);
        for (size_t previous = 0; previous < i; ++previous) {
            CHECK(ids[i] != ids[previous]);
        }
    }
    CHECK(wm_desktop_icon_count(&context) == WM_DESKTOP_MAX_ICONS);

    wm_rect bounds;
    CHECK(wm_desktop_get_icon_bounds(&context, ids[0], &bounds) == WM_OK);
    CHECK(bounds.x == 544 && bounds.y == 352 &&
          bounds.width == 64 && bounds.height == 96);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[1], &bounds) == WM_OK);
    CHECK(bounds.x == 544 && bounds.y == 240);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[3], &bounds) == WM_OK);
    CHECK(bounds.x == 544 && bounds.y == 16);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[4], &bounds) == WM_OK);
    CHECK(bounds.x == 464 && bounds.y == 352);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[15], &bounds) == WM_OK);
    CHECK(bounds.x == 304 && bounds.y == 16);

    uint32_t action = 0;
    CHECK(wm_desktop_get_icon_action(&context, ids[4], &action) == WM_OK);
    CHECK(action == 5);
    wm_icon_id unchanged = UINT32_C(1234);
    CHECK(wm_desktop_add_icon(&context, &desc, &unchanged) == WM_ERROR_CAPACITY);
    CHECK(unchanged == UINT32_C(1234));

    wm_icon_id selected = WM_NO_ICON;
    CHECK(wm_desktop_set_selected_icon(&context, ids[0]) == WM_OK);
    desc.caption = "Replacement";
    desc.action_id = 42;
    CHECK(wm_desktop_replace_icon(&context, ids[0], &desc) == WM_OK);
    CHECK(wm_desktop_get_selected_icon(&context, &selected) == WM_OK);
    CHECK(selected == WM_NO_ICON);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[0], &bounds) == WM_OK);

    CHECK(wm_desktop_set_selected_icon(&context, ids[1]) == WM_OK);
    CHECK(wm_desktop_remove_icon(&context, ids[1]) == WM_OK);
    CHECK(wm_desktop_get_selected_icon(&context, &selected) == WM_OK);
    CHECK(selected == WM_NO_ICON);
    CHECK(wm_desktop_get_icon_bounds(&context, ids[1], &bounds) ==
          WM_ERROR_NOT_FOUND);
    desc.caption = "Floppy Disk";
    CHECK(wm_desktop_add_icon(&context, &desc, &unchanged) == WM_OK);
    CHECK(unchanged != ids[1]);
    CHECK(wm_desktop_get_icon_bounds(&context, unchanged, &bounds) == WM_OK);
    CHECK(bounds.x == 544 && bounds.y == 240);
    CHECK(wm_desktop_icon_count(&context) == WM_DESKTOP_MAX_ICONS);

    icon_t unsupported = image;
    unsupported.width = 63;
    desc.image = &unsupported;
    unchanged = UINT32_C(1234);
    CHECK(wm_desktop_add_icon(&context, &desc, &unchanged) == WM_ERROR_ARGUMENT);
    CHECK(unchanged == UINT32_C(1234));

    char too_long[WM_DESKTOP_ICON_CAPTION_CAPACITY + 1];
    memset(too_long, 'x', sizeof(too_long));
    too_long[WM_DESKTOP_ICON_CAPTION_CAPACITY] = '\0';
    desc.image = &image;
    desc.caption = too_long;
    CHECK(wm_desktop_replace_icon(&context, ids[0], &desc) == WM_ERROR_ARGUMENT);

    desc.caption = "Bad\nName";
    unchanged = UINT32_C(1234);
    CHECK(wm_desktop_add_icon(&context, &desc, &unchanged) == WM_ERROR_ARGUMENT);
    CHECK(unchanged == UINT32_C(1234));
    CHECK(wm_desktop_icon_count(&context) == WM_DESKTOP_MAX_ICONS);
    CHECK(wm_desktop_set_selected_icon(&context, ids[0]) == WM_OK);
    CHECK(wm_desktop_replace_icon(&context, ids[0], &desc) == WM_ERROR_ARGUMENT);
    CHECK(wm_desktop_get_selected_icon(&context, &selected) == WM_OK);
    CHECK(selected == ids[0]);

    wm_context small;
    desc.caption = "Small";
    CHECK(wm_init(&small, 103, 136) == WM_OK);
    unchanged = UINT32_C(1234);
    CHECK(wm_desktop_add_icon(&small, &desc, &unchanged) == WM_ERROR_CAPACITY);
    CHECK(unchanged == UINT32_C(1234));
    CHECK(wm_desktop_icon_count(&small) == 0);
    CHECK(wm_init(&small, 104, 135) == WM_OK);
    CHECK(wm_desktop_add_icon(&small, &desc, &unchanged) == WM_ERROR_CAPACITY);
    CHECK(wm_desktop_icon_count(&small) == 0);
    CHECK(wm_init(&small, 104, 136) == WM_OK);
    CHECK(wm_desktop_add_icon(&small, &desc, &unchanged) == WM_OK);
    CHECK(wm_desktop_get_icon_bounds(&small, unchanged, &bounds) == WM_OK);
    CHECK(bounds.x == 8 && bounds.y == 8);
    CHECK(bounds.x - WM_DESKTOP_ICON_SELECTION_HALO == 0);
    CHECK(bounds.y - WM_DESKTOP_ICON_SELECTION_HALO == 0);
    CHECK(bounds.x + WM_DESKTOP_ICON_CONTENT_WIDTH +
          WM_DESKTOP_ICON_SELECTION_HALO <= small.width);
    CHECK(bounds.y + WM_DESKTOP_ICON_CONTENT_HEIGHT +
          WM_DESKTOP_ICON_SELECTION_HALO <= small.height);
    CHECK(wm_desktop_add_icon(&small, &desc, &ids[0]) == WM_ERROR_CAPACITY);
    CHECK(wm_desktop_icon_count(&small) == 1);

    wm_context large;
    CHECK(wm_init(&large, 960, 640) == WM_OK);
    icon_t large_image = transparent_image();
    desc.image = &large_image;
    desc.caption = "Floppy Disk";
    wm_icon_id large_ids[6];
    for (size_t i = 0; i < 6; ++i) {
        CHECK(wm_desktop_add_icon(&large, &desc, &large_ids[i]) == WM_OK);
    }
    CHECK(wm_desktop_get_icon_bounds(&large, large_ids[0], &bounds) == WM_OK);
    CHECK(bounds.x == 864 && bounds.y == 512);
    CHECK(wm_desktop_get_icon_bounds(&large, large_ids[1], &bounds) == WM_OK);
    CHECK(bounds.x == 864 && bounds.y == 400);
    CHECK(wm_desktop_get_icon_bounds(&large, large_ids[4], &bounds) == WM_OK);
    CHECK(bounds.x == 864 && bounds.y == 64);
    CHECK(wm_desktop_get_icon_bounds(&large, large_ids[5], &bounds) == WM_OK);
    CHECK(bounds.x == 784 && bounds.y == 512);
    return true;
}

static bool test_caption_rendering_and_clipping(void)
{
    wm_context context;
    wm_theme theme = wm_theme_colour();
    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(1, 2, 3));
    wm_pixel *pixels = allocate_pixels(TEST_STRIDE, TEST_HEIGHT, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE};
    icon_t image = synthetic_image();
    wm_desktop_icon_desc desc = {
        .image = &image, .caption = "Floppy Disk", .action_id = 7
    };
    wm_icon_id id;
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);
    CHECK(wm_desktop_add_icon(&context, &desc, &id) == WM_OK);
    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&context, id, &content) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);

    const char *floppy_lines[] = {"Floppy", "Disk"};
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, false, floppy_lines, 2));
    int32_t ink_x, ink_y;
    CHECK(find_caption_ink(pixels, TEST_STRIDE, TEST_WIDTH, TEST_HEIGHT,
                           &theme, content, 0, false, "Floppy", 2, 0,
                           -1, &ink_x, &ink_y));
    CHECK(ink_x >= content.x + 8 && ink_x < content.x + 56);
    CHECK(ink_y >= content.y + 64 && ink_y < content.y + 78);
    CHECK(find_caption_ink(pixels, TEST_STRIDE, TEST_WIDTH, TEST_HEIGHT,
                           &theme, content, 0, false, "Disk", 2, 1,
                           -1, &ink_x, &ink_y));
    CHECK(ink_x >= content.x + 16 && ink_x < content.x + 48);
    CHECK(ink_y >= content.y + 82 && ink_y < content.y + 96);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 8, content.y + 16) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 10, content.y + 16) ==
          expected_background(&theme, content.x + 10, content.y + 16));

    CHECK(wm_desktop_set_selected_icon(&context, id) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    wm_pixel selection = wm_color_to_pixel(theme.icon.selection_background);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x - 8, content.y - 8) == selection);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 71, content.y + 103) == selection);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 10, content.y + 16) == selection);
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x - 9, content.y - 8) ==
          expected_background(&theme, content.x - 9, content.y - 8));
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 72, content.y - 8) ==
          expected_background(&theme, content.x + 72, content.y - 8));
    CHECK(pixel_at(pixels, TEST_STRIDE, content.x + 10, content.y + 104) ==
          expected_background(&theme, content.x + 10, content.y + 104));
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, true, floppy_lines, 2));
    CHECK(find_caption_ink(pixels, TEST_STRIDE, TEST_WIDTH, TEST_HEIGHT,
                           &theme, content, 0, true, "Floppy", 2, 0,
                           -1, &ink_x, &ink_y));
    CHECK(pixel_at(pixels, TEST_STRIDE, ink_x, ink_y) != selection);

    desc.caption = "One";
    CHECK(wm_desktop_replace_icon(&context, id, &desc) == WM_OK);
    wm_icon_id selected = id;
    CHECK(wm_desktop_get_selected_icon(&context, &selected) == WM_OK);
    CHECK(selected == WM_NO_ICON);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    const char *short_lines[] = {"One"};
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, false, short_lines, 1));

    char long_caption[WM_DESKTOP_ICON_CAPTION_CAPACITY];
    memset(long_caption, 'A', sizeof(long_caption) - 1);
    long_caption[sizeof(long_caption) - 1] = '\0';
    desc.caption = long_caption;
    CHECK(wm_desktop_replace_icon(&context, id, &desc) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    const char *truncated_lines[] = {"AAAAAAAA", "AAAAAAAA"};
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, false, truncated_lines, 2));
    CHECK(outside_caption_matches_desktop(pixels, TEST_STRIDE, TEST_WIDTH,
                                          TEST_HEIGHT, &theme, content));
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));
    free(pixels);
    return true;
}

static bool test_window_occlusion_preview_and_reveal(void)
{
    wm_context context;
    wm_theme theme = wm_theme_colour();
    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(1, 2, 3));
    wm_pixel *pixels = allocate_pixels(TEST_STRIDE, TEST_HEIGHT, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE};
    icon_t image = synthetic_image();
    wm_desktop_icon_desc desc = {
        .image = &image, .caption = "Floppy Disk", .action_id = 9
    };
    wm_icon_id icon_id;
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);
    CHECK(wm_desktop_add_icon(&context, &desc, &icon_id) == WM_OK);
    CHECK(wm_desktop_set_selected_icon(&context, icon_id) == WM_OK);
    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&context, icon_id, &content) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);

    int32_t red_x = content.x + 8;
    int32_t red_y = content.y + 16;
    int32_t green_x = content.x + 12;
    int32_t green_y = content.y + 60;
    int32_t halo_x = content.x - 4;
    int32_t halo_y = content.y + 70;
    int32_t caption_x, caption_y;
    CHECK(find_caption_ink(pixels, TEST_STRIDE, TEST_WIDTH, TEST_HEIGHT,
                           &theme, content, 0, true, "Floppy", 2, 0,
                           -1, &caption_x, &caption_y));
    const char *floppy_lines[] = {"Floppy", "Disk"};
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, true, floppy_lines, 2));
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));

    wm_rect original = {content.x - 12, content.y - 12, 100, 130};
    wm_window_desc window_desc = {
        .title = "Cover", .bounds = original,
        .min_width = WM_MIN_WIDTH, .min_height = WM_MIN_HEIGHT,
        .paint = NULL, .userdata = NULL
    };
    wm_id window;
    CHECK(wm_create_window(&context, &window_desc, &window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    wm_pixel client = wm_color_to_pixel(theme.window.client_background);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) == client);

    wm_event event = {
        .type = WM_EVENT_POINTER_DOWN, .x = original.x + 18,
        .y = original.y + 10, .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    event = (wm_event){
        .type = WM_EVENT_POINTER_MOVE, .x = original.x + 18 - 200,
        .y = original.y + 10
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    wm_rect window_bounds;
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.x == original.x && window_bounds.y == original.y);
    CHECK(pixel_at(pixels, TEST_STRIDE, original.x - 200, original.y) ==
          wm_color_to_pixel(theme.outline.foreground));
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) == client);

    event = (wm_event){
        .type = WM_EVENT_POINTER_UP, .x = original.x + 18 - 200,
        .y = original.y + 10, .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.x == original.x - 200);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) !=
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(wm_close_window(&context, window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));

    window_desc.bounds = original;
    window_desc.title = "Resize";
    CHECK(wm_create_window(&context, &window_desc, &window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) == client);

    event = (wm_event){
        .type = WM_EVENT_POINTER_DOWN, .x = original.x + 88,
        .y = original.y + 118, .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    event = (wm_event){
        .type = WM_EVENT_POINTER_MOVE, .x = original.x + 84,
        .y = original.y + 38
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.width == original.width &&
          window_bounds.height == original.height);
    CHECK(pixel_at(pixels, TEST_STRIDE, original.x, original.y + 62) ==
          wm_color_to_pixel(theme.outline.foreground));
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) == client);

    event = (wm_event){
        .type = WM_EVENT_POINTER_UP, .x = original.x + 84,
        .y = original.y + 38, .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.width == WM_MIN_WIDTH &&
          window_bounds.height == WM_MIN_HEIGHT);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) == client);
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) !=
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(caption_matches_lines(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE,
                                &theme, content, 0, true, floppy_lines, 2));

    CHECK(wm_close_window(&context, window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixel_at(pixels, TEST_STRIDE, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, TEST_STRIDE, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, TEST_STRIDE, caption_x, caption_y) !=
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(pixel_at(pixels, TEST_STRIDE, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));
    free(pixels);
    return true;
}

static bool test_ui_geometry(int32_t width, int32_t height,
                             int32_t expected_x, int32_t expected_screen_y,
                             size_t horizontal_slot)
{
    size_t stride = (size_t)width + 3;
    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(9, 8, 7));
    wm_pixel *pixels = allocate_pixels(stride, height, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, width, height, stride};
    rm_item items[RM_MAX_ITEMS];
    rm_menu menus[1];
    char long_label[65];
    make_test_menus(items, menus, long_label);
    ui_context ui;
    CHECK(ui_init(&ui, &framebuffer, menus, 1) == WM_OK);

    icon_t image = synthetic_image();
    wm_desktop_icon_desc desc = {
        .image = &image, .caption = "Floppy Disk", .action_id = 11
    };
    wm_icon_id ids[6];
    for (size_t i = 0; i < 6; ++i) {
        CHECK(wm_desktop_add_icon(&ui.windows, &desc, &ids[i]) == WM_OK);
    }
    wm_rect first, second, horizontal;
    CHECK(wm_desktop_get_icon_bounds(&ui.windows, ids[0], &first) == WM_OK);
    CHECK(wm_desktop_get_icon_bounds(&ui.windows, ids[1], &second) == WM_OK);
    CHECK(wm_desktop_get_icon_bounds(&ui.windows, ids[horizontal_slot],
                                     &horizontal) == WM_OK);
    CHECK(first.x == expected_x);
    CHECK(first.y == expected_screen_y - RM_BAR_HEIGHT);
    CHECK(second.x == first.x && second.y == first.y - WM_DESKTOP_ICON_ROW_PITCH);
    CHECK(horizontal.x == first.x - WM_DESKTOP_ICON_COLUMN_PITCH);
    CHECK(horizontal.y == first.y);
    CHECK(first.x - WM_DESKTOP_ICON_SELECTION_HALO >= 0);
    CHECK(first.y - WM_DESKTOP_ICON_SELECTION_HALO >= 0);
    CHECK(first.x + WM_DESKTOP_ICON_CONTENT_WIDTH +
          WM_DESKTOP_ICON_SELECTION_HALO <= width);
    CHECK(first.y + WM_DESKTOP_ICON_CONTENT_HEIGHT +
          WM_DESKTOP_ICON_SELECTION_HALO <= ui.windows.height);

    CHECK(wm_desktop_set_selected_icon(&ui.windows, ids[0]) == WM_OK);
    CHECK(ui_render(&ui) == WM_OK);
    CHECK(pixel_at(pixels, stride, first.x + 8,
                   expected_screen_y + 16) == native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, stride, first.x - 4,
                   expected_screen_y + 70) ==
          wm_color_to_pixel(ui.windows.theme.icon.selection_background));
    CHECK(padding_is_unchanged(pixels, stride, width, height, sentinel));
    free(pixels);
    return true;
}

static bool test_ui_menu_occlusion_and_dismissal(void)
{
    const int32_t width = 640;
    const int32_t height = 452;
    const size_t stride = (size_t)width + 3;
    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(9, 8, 7));
    wm_pixel *pixels = allocate_pixels(stride, height, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, width, height, stride};
    rm_item items[RM_MAX_ITEMS];
    rm_menu menus[1];
    char long_label[65];
    make_test_menus(items, menus, long_label);
    ui_context ui;
    CHECK(ui_init(&ui, &framebuffer, menus, 1) == WM_OK);

    wm_theme theme = wm_theme_colour();
    theme.menu.dropdown_text = theme.menu.dropdown_background;
    CHECK(wm_set_theme(&ui.windows, &theme) == WM_OK);
    icon_t image = synthetic_image();
    wm_desktop_icon_desc desc = {
        .image = &image, .caption = "Floppy Disk", .action_id = 12
    };
    wm_icon_id id;
    CHECK(wm_desktop_add_icon(&ui.windows, &desc, &id) == WM_OK);
    CHECK(wm_desktop_set_selected_icon(&ui.windows, id) == WM_OK);
    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&ui.windows, id, &content) == WM_OK);
    CHECK(content.x == 544 && content.y == height - RM_BAR_HEIGHT - 128);
    CHECK(ui_render(&ui) == WM_OK);

    int32_t screen_y = content.y + RM_BAR_HEIGHT;
    int32_t red_x = content.x + 8;
    int32_t red_y = screen_y + 16;
    int32_t green_x = content.x + 12;
    int32_t green_y = screen_y + 60;
    int32_t halo_x = content.x - 4;
    int32_t halo_y = screen_y + 70;
    int32_t caption_x, caption_y;
    CHECK(find_caption_ink(pixels, stride, width, height, &theme, content,
                           RM_BAR_HEIGHT, true, "Floppy", 2, 0,
                           -1, &caption_x, &caption_y));
    CHECK(caption_matches_lines(pixels, width, height, stride, &theme,
                                content, RM_BAR_HEIGHT, true,
                                (const char *const[]){"Floppy", "Disk"}, 2));
    CHECK(pixel_at(pixels, stride, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, stride, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, stride, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));

    rm_menu_bounds menu_bounds;
    CHECK(rm_get_menu_bounds(&ui.menus, 0, &menu_bounds) == WM_OK);
    CHECK(point_in_rect(menu_bounds.popup, red_x, red_y));
    CHECK(point_in_rect(menu_bounds.popup, green_x, green_y));
    CHECK(point_in_rect(menu_bounds.popup, caption_x, caption_y));
    CHECK(point_in_rect(menu_bounds.popup, halo_x, halo_y));

    wm_event event = {
        .type = WM_EVENT_POINTER_DOWN, .x = 10, .y = 4,
        .button = WM_BUTTON_PRIMARY
    };
    ui_result result;
    CHECK(ui_handle_event(&ui, &event, &result) == WM_OK);
    CHECK(result.menu_consumed);
    CHECK(rm_is_open(&ui.menus));
    CHECK(ui_render(&ui) == WM_OK);
    wm_pixel menu_fill = wm_color_to_pixel(theme.menu.dropdown_background);
    CHECK(pixel_at(pixels, stride, red_x, red_y) == menu_fill);
    CHECK(pixel_at(pixels, stride, green_x, green_y) == menu_fill);
    CHECK(pixel_at(pixels, stride, caption_x, caption_y) == menu_fill);
    CHECK(pixel_at(pixels, stride, halo_x, halo_y) == menu_fill);

    event = (wm_event){
        .type = WM_EVENT_POINTER_DOWN, .x = content.x + 8,
        .y = screen_y + WM_DESKTOP_ICON_CONTENT_HEIGHT + 10,
        .button = WM_BUTTON_PRIMARY
    };
    CHECK(ui_handle_event(&ui, &event, &result) == WM_OK);
    CHECK(result.menu_consumed);
    CHECK(!rm_is_open(&ui.menus));
    CHECK(ui_render(&ui) == WM_OK);
    CHECK(pixel_at(pixels, stride, red_x, red_y) ==
          native_rgb565(UINT16_C(0xf800)));
    CHECK(pixel_at(pixels, stride, green_x, green_y) ==
          native_rgb565(UINT16_C(0x07e0)));
    CHECK(pixel_at(pixels, stride, caption_x, caption_y) !=
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(pixel_at(pixels, stride, halo_x, halo_y) ==
          wm_color_to_pixel(theme.icon.selection_background));
    CHECK(padding_is_unchanged(pixels, stride, width, height, sentinel));
    free(pixels);
    return true;
}

int main(void)
{
    if (!test_theme_defaults_and_one_bit_rendering() ||
        !test_layout_and_lifecycle() ||
        !test_caption_rendering_and_clipping() ||
        !test_window_occlusion_preview_and_reveal() ||
        !test_ui_geometry(640, 480, 544, 352, 3) ||
        !test_ui_geometry(960, 640, 864, 512, 5) ||
        !test_ui_menu_occlusion_and_dismissal()) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
