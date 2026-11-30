#include "retro_wm.h"

#include <string.h>

static bool positive_dimension_to_size(int32_t value, size_t *result)
{
    if (value <= 0) {
        return false;
    }
#if SIZE_MAX < INT32_MAX
    if ((uintmax_t)(uint32_t)value > (uintmax_t)SIZE_MAX) {
        return false;
    }
#endif
    *result = (size_t)(uint32_t)value;
    return true;
}

static bool valid_canvas(const wm_canvas *canvas)
{
    if (canvas == NULL || canvas->framebuffer == NULL ||
        canvas->clip.width < 0 || canvas->clip.height < 0) {
        return false;
    }

    const wm_framebuffer *fb = canvas->framebuffer;
    size_t width;
    size_t height;
    if (fb->pixels == NULL ||
        !positive_dimension_to_size(fb->width, &width) ||
        !positive_dimension_to_size(fb->height, &height) ||
        fb->stride_pixels < width ||
        height > SIZE_MAX / fb->stride_pixels) {
        return false;
    }

    size_t elements = fb->stride_pixels * height;
    return elements <= SIZE_MAX / sizeof(wm_pixel);
}

static bool source_row_bytes(const icon_t *icon, size_t *row_bytes)
{
    size_t width = (size_t)icon->width;
    size_t height = (size_t)icon->height;
    size_t pitch;

    if (icon->pixel_type == WM_ICON_PIXEL_1BPP) {
        pitch = width / 8u + (width % 8u != 0u ? 1u : 0u);
    } else if (icon->pixel_type == WM_ICON_PIXEL_RGB565) {
        if ((icon->colour_key != WM_ICON_COLOUR_KEY_NONE &&
             icon->colour_key > UINT16_MAX) ||
            width > SIZE_MAX / sizeof(uint16_t)) {
            return false;
        }
        pitch = width * sizeof(uint16_t);
    } else if (icon->pixel_type == WM_ICON_PIXEL_RGB888) {
        if ((icon->colour_key != WM_ICON_COLOUR_KEY_NONE &&
             icon->colour_key > UINT32_C(0x00ffffff)) ||
            width > SIZE_MAX / sizeof(uint32_t)) {
            return false;
        }
        pitch = width * sizeof(uint32_t);
    } else {
        return false;
    }

    if (pitch == 0u || height > SIZE_MAX / pitch) {
        return false;
    }
    *row_bytes = pitch;
    return true;
}

#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB888
static wm_color rgb565_to_colour(uint16_t pixel)
{
    uint32_t red = (pixel >> 11) & 0x1f;
    uint32_t green = (pixel >> 5) & 0x3f;
    uint32_t blue = pixel & 0x1f;
    red = (red << 3) | (red >> 2);
    green = (green << 2) | (green >> 4);
    blue = (blue << 3) | (blue >> 2);
    return WM_RGB(red, green, blue);
}
#endif

wm_status wm_canvas_icon(wm_canvas *canvas, int32_t x, int32_t y,
                         const icon_t *icon, wm_color foreground)
{
    if (canvas == NULL || icon == NULL || icon->icon_pixels == NULL ||
        icon->width == 0u || icon->height == 0u || !valid_canvas(canvas)) {
        return WM_ERROR_ARGUMENT;
    }

    size_t source_pitch;
    if (!source_row_bytes(icon, &source_pitch)) {
        return WM_ERROR_ARGUMENT;
    }

    const wm_framebuffer *fb = canvas->framebuffer;
    int64_t icon_left = (int64_t)canvas->origin_x + x;
    int64_t icon_top = (int64_t)canvas->origin_y + y;
    int64_t icon_right = icon_left + icon->width;
    int64_t icon_bottom = icon_top + icon->height;
    int64_t clip_right = (int64_t)canvas->clip.x + canvas->clip.width;
    int64_t clip_bottom = (int64_t)canvas->clip.y + canvas->clip.height;

    int64_t left = icon_left;
    int64_t top = icon_top;
    int64_t right = icon_right;
    int64_t bottom = icon_bottom;
    if (left < canvas->clip.x) left = canvas->clip.x;
    if (top < canvas->clip.y) top = canvas->clip.y;
    if (right > clip_right) right = clip_right;
    if (bottom > clip_bottom) bottom = clip_bottom;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > fb->width) right = fb->width;
    if (bottom > fb->height) bottom = fb->height;
    if (left >= right || top >= bottom) {
        return WM_OK;
    }

    for (int64_t dest_y = top; dest_y < bottom; ++dest_y) {
        size_t source_y = (size_t)(dest_y - icon_top);
        size_t source_row = source_y * source_pitch;
        size_t dest_row_index = (size_t)dest_y * fb->stride_pixels;
        wm_pixel *dest_row = fb->pixels + dest_row_index;

        for (int64_t dest_x = left; dest_x < right; ++dest_x) {
            size_t source_x = (size_t)(dest_x - icon_left);
            size_t dest_x_index = (size_t)dest_x;

            if (icon->pixel_type == WM_ICON_PIXEL_1BPP) {
                const uint8_t *source = icon->icon_pixels;
                uint8_t byte = source[source_row + source_x / 8u];
                if (((byte >> (7u - (source_x % 8u))) & 1u) != 0u) {
                    dest_row[dest_x_index] = wm_color_to_pixel(foreground);
                }
            } else if (icon->pixel_type == WM_ICON_PIXEL_RGB565) {
                uint16_t value;
                size_t source_offset = source_row + source_x * sizeof(value);
                memcpy(&value,
                       (const uint8_t *)icon->icon_pixels + source_offset,
                       sizeof(value));
                if (icon->colour_key != WM_ICON_COLOUR_KEY_NONE &&
                    value == icon->colour_key) {
                    continue;
                }
#if WM_PIXEL_FORMAT == WM_PIXEL_FORMAT_RGB565
                dest_row[dest_x_index] = value;
#else
                dest_row[dest_x_index] =
                    wm_color_to_pixel(rgb565_to_colour(value));
#endif
            } else {
                uint32_t source_value;
                size_t source_offset = source_row + source_x * sizeof(source_value);
                memcpy(&source_value,
                       (const uint8_t *)icon->icon_pixels + source_offset,
                       sizeof(source_value));
                uint32_t value = source_value & UINT32_C(0x00ffffff);
                if (icon->colour_key != WM_ICON_COLOUR_KEY_NONE &&
                    value == icon->colour_key) {
                    continue;
                }
                wm_color colour = WM_RGB((value >> 16) & 0xffu,
                                         (value >> 8) & 0xffu,
                                         value & 0xffu);
                dest_row[dest_x_index] = wm_color_to_pixel(colour);
            }
        }
    }

    return WM_OK;
}
