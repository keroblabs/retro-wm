#include "retro_ui.h"
#include "retro_desktop.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", \
                __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

#define TEST_WIDTH 640
#define TEST_HEIGHT 480
#define TEST_STRIDE (TEST_WIDTH + 3)

static const uint16_t transparent_pixels[
    WM_DESKTOP_ICON_IMAGE_WIDTH * WM_DESKTOP_ICON_IMAGE_HEIGHT] = {0};
static const uint8_t one_bit_pixels[
    WM_DESKTOP_ICON_IMAGE_WIDTH * WM_DESKTOP_ICON_IMAGE_HEIGHT / 8] = {0x80};

static icon_t transparent_image(void)
{
    return (icon_t){WM_DESKTOP_ICON_IMAGE_WIDTH,
                    WM_DESKTOP_ICON_IMAGE_HEIGHT,
                    WM_ICON_PIXEL_RGB565, 0, transparent_pixels};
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

static wm_pixel expected_background(const wm_theme *theme, int32_t x, int32_t y)
{
    wm_color colour = ((x ^ y) & 1) == 0
                    ? theme->desktop.background
                    : theme->desktop.alternate_background;
    return wm_color_to_pixel(colour);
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

static bool test_layout_and_lifecycle(void)
{
    wm_context context;
    icon_t image = transparent_image();
    wm_desktop_icon_desc desc = {&image, "Floppy Disk", 1};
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

    CHECK(wm_desktop_set_selected_icon(&context, ids[0]) == WM_OK);
    desc.caption = "Replacement";
    desc.action_id = 42;
    CHECK(wm_desktop_replace_icon(&context, ids[0], &desc) == WM_OK);
    CHECK(wm_desktop_get_selected_icon(&context, &unchanged) == WM_OK);
    CHECK(unchanged == WM_NO_ICON);

    CHECK(wm_desktop_set_selected_icon(&context, ids[1]) == WM_OK);
    CHECK(wm_desktop_remove_icon(&context, ids[1]) == WM_OK);
    CHECK(wm_desktop_get_selected_icon(&context, &unchanged) == WM_OK);
    CHECK(unchanged == WM_NO_ICON);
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

    wm_context small;
    CHECK(wm_init(&small, 103, 136) == WM_OK);
    desc.caption = "Small";
    unchanged = UINT32_C(1234);
    CHECK(wm_desktop_add_icon(&small, &desc, &unchanged) == WM_ERROR_CAPACITY);
    CHECK(unchanged == UINT32_C(1234));
    CHECK(wm_desktop_icon_count(&small) == 0);

    CHECK(wm_init(&small, 104, 136) == WM_OK);
    CHECK(wm_desktop_add_icon(&small, &desc, &unchanged) == WM_OK);
    CHECK(wm_desktop_get_icon_bounds(&small, unchanged, &bounds) == WM_OK);
    CHECK(bounds.x == 8 && bounds.y == 8);
    return true;
}

static bool test_rendering_and_window_reveal(void)
{
    wm_context context;
    wm_theme theme = wm_theme_colour();
    CHECK(theme.icon.selection_background == WM_RGB(255, 255, 255));
    CHECK(theme.icon.caption_text != 0 && theme.icon.selected_caption_text != 0);
    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(1, 2, 3));
    wm_pixel *pixels = allocate_pixels(TEST_STRIDE, TEST_HEIGHT, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE};
    icon_t image = transparent_image();
    wm_desktop_icon_desc desc = {&image, "Floppy Disk", 7};
    wm_icon_id id;
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);
    CHECK(wm_desktop_add_icon(&context, &desc, &id) == WM_OK);

    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&context, id, &content) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)(content.y + 10) * TEST_STRIDE +
                 (size_t)(content.x + 10)] ==
          expected_background(&theme, content.x + 10, content.y + 10));

    size_t caption_pixels = 0;
    for (int32_t y = content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
         y < content.y + WM_DESKTOP_ICON_CONTENT_HEIGHT; ++y) {
        for (int32_t x = content.x; x < content.x + WM_DESKTOP_ICON_CONTENT_WIDTH; ++x) {
            if (pixels[(size_t)y * TEST_STRIDE + (size_t)x] !=
                expected_background(&theme, x, y)) {
                ++caption_pixels;
            }
        }
    }
    CHECK(caption_pixels > 0);
    for (int32_t y = 0; y < TEST_HEIGHT; ++y) {
        for (int32_t x = 0; x < TEST_WIDTH; ++x) {
            bool in_caption = x >= content.x &&
                x < content.x + WM_DESKTOP_ICON_CAPTION_WIDTH &&
                y >= content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT &&
                y < content.y + WM_DESKTOP_ICON_CONTENT_HEIGHT;
            if (!in_caption) {
                CHECK(pixels[(size_t)y * TEST_STRIDE + (size_t)x] ==
                      expected_background(&theme, x, y));
            }
        }
    }
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));

    theme.icon.selection_background = WM_RGB(231, 20, 47);
    theme.icon.selected_caption_text = WM_RGB(5, 6, 7);
    theme.icon.one_bit_foreground = WM_RGB(12, 210, 45);
    CHECK(wm_set_theme(&context, &theme) == WM_OK);
    CHECK(wm_desktop_set_selected_icon(&context, id) == WM_OK);
    CHECK(wm_needs_repaint(&context));
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    wm_pixel selection = wm_color_to_pixel(theme.icon.selection_background);
    CHECK(pixels[(size_t)(content.y - 8) * TEST_STRIDE +
                 (size_t)(content.x - 8)] == selection);
    CHECK(pixels[(size_t)(content.y + 103) * TEST_STRIDE +
                 (size_t)(content.x + 71)] == selection);
    CHECK(pixels[(size_t)(content.y + 10) * TEST_STRIDE +
                 (size_t)(content.x + 10)] == selection);
    CHECK(pixels[(size_t)(content.y - 8) * TEST_STRIDE +
                 (size_t)(content.x - 9)] ==
          expected_background(&theme, content.x - 9, content.y - 8));
    CHECK(pixels[(size_t)(content.y + 104) * TEST_STRIDE +
                 (size_t)(content.x + 10)] ==
          expected_background(&theme, content.x + 10, content.y + 104));
    caption_pixels = 0;
    for (int32_t y = content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
         y < content.y + WM_DESKTOP_ICON_CONTENT_HEIGHT; ++y) {
        for (int32_t x = content.x; x < content.x + WM_DESKTOP_ICON_CONTENT_WIDTH; ++x) {
            if (pixels[(size_t)y * TEST_STRIDE + (size_t)x] != selection) {
                ++caption_pixels;
            }
        }
    }
    CHECK(caption_pixels > 0);

    char long_caption[WM_DESKTOP_ICON_CAPTION_CAPACITY];
    memset(long_caption, 'A', sizeof(long_caption) - 1);
    long_caption[sizeof(long_caption) - 1] = '\0';
    desc.caption = long_caption;
    CHECK(wm_desktop_replace_icon(&context, id, &desc) == WM_OK);
    CHECK(wm_desktop_get_selected_icon(&context, &id) == WM_OK);
    CHECK(id == WM_NO_ICON);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    caption_pixels = 0;
    for (int32_t y = 0; y < TEST_HEIGHT; ++y) {
        for (int32_t x = 0; x < TEST_WIDTH; ++x) {
            bool in_caption = x >= content.x &&
                x < content.x + WM_DESKTOP_ICON_CAPTION_WIDTH &&
                y >= content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT &&
                y < content.y + WM_DESKTOP_ICON_CONTENT_HEIGHT;
            if (in_caption) {
                if (pixels[(size_t)y * TEST_STRIDE + (size_t)x] !=
                    expected_background(&theme, x, y)) {
                    ++caption_pixels;
                }
            } else {
                CHECK(pixels[(size_t)y * TEST_STRIDE + (size_t)x] ==
                      expected_background(&theme, x, y));
            }
        }
    }
    CHECK(caption_pixels > 0);

    desc.caption = "Floppy Disk";
    CHECK(wm_desktop_replace_icon(&context, id, &desc) == WM_OK);
    wm_window_desc window_desc = {
        "Cover", {530, 330, 100, 140}, WM_MIN_WIDTH, WM_MIN_HEIGHT, NULL, NULL
    };
    wm_id window;
    CHECK(wm_create_window(&context, &window_desc, &window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    int32_t image_x = content.x + 8;
    int32_t image_y = content.y + 16;
    int32_t caption_x = content.x + 1;
    int32_t caption_y = content.y + 70;
    wm_pixel client = wm_color_to_pixel(theme.window.client_background);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] == client);
    CHECK(pixels[(size_t)caption_y * TEST_STRIDE + (size_t)caption_x] == client);

    wm_event event = {
        .type = WM_EVENT_POINTER_DOWN, .x = 540, .y = 340,
        .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    event = (wm_event){.type = WM_EVENT_POINTER_MOVE, .x = 0, .y = 340};
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    wm_rect window_bounds;
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.x == 530);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] == client);
    event = (wm_event){
        .type = WM_EVENT_POINTER_UP, .x = 0, .y = 340,
        .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.x == 0);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] ==
          expected_background(&theme, image_x, image_y));
    CHECK(pixels[(size_t)caption_y * TEST_STRIDE + (size_t)caption_x] ==
          expected_background(&theme, caption_x, caption_y));

    window_desc = (wm_window_desc){
        "Resize", {530, 330, 96, 140}, WM_MIN_WIDTH, WM_MIN_HEIGHT, NULL, NULL
    };
    CHECK(wm_create_window(&context, &window_desc, &window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] == client);
    event = (wm_event){
        .type = WM_EVENT_POINTER_DOWN, .x = 610, .y = 454,
        .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    event = (wm_event){.type = WM_EVENT_POINTER_MOVE, .x = 620, .y = 464};
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.width == 96 && window_bounds.height == 140);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] == client);
    event = (wm_event){
        .type = WM_EVENT_POINTER_UP, .x = 620, .y = 464,
        .button = WM_BUTTON_PRIMARY
    };
    CHECK(wm_handle_event(&context, &event, NULL) == WM_OK);
    CHECK(wm_get_window_bounds(&context, window, &window_bounds) == WM_OK);
    CHECK(window_bounds.width == 106 && window_bounds.height == 150);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)caption_y * TEST_STRIDE + (size_t)caption_x] == client);
    CHECK(wm_close_window(&context, window) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)image_y * TEST_STRIDE + (size_t)image_x] ==
          expected_background(&theme, image_x, image_y));
    CHECK(pixels[(size_t)caption_y * TEST_STRIDE + (size_t)caption_x] ==
          expected_background(&theme, caption_x, caption_y));
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));
    free(pixels);
    return true;
}

static bool test_one_bit_theme_and_menu_overlay(void)
{
    wm_theme theme = wm_theme_monochrome();
    CHECK(theme.icon.selection_background == WM_RGB(255, 255, 255));
    CHECK(theme.icon.one_bit_foreground == WM_RGB(0, 0, 0));

    wm_pixel sentinel = wm_color_to_pixel(WM_RGB(9, 8, 7));
    wm_pixel *pixels = allocate_pixels(TEST_STRIDE, TEST_HEIGHT, sentinel);
    CHECK(pixels != NULL);
    wm_framebuffer framebuffer = {pixels, TEST_WIDTH, TEST_HEIGHT, TEST_STRIDE};
    wm_context context;
    CHECK(wm_init(&context, TEST_WIDTH, TEST_HEIGHT) == WM_OK);
    theme = wm_theme_colour();
    theme.icon.one_bit_foreground = WM_RGB(12, 210, 45);
    CHECK(wm_set_theme(&context, &theme) == WM_OK);
    icon_t image = {WM_DESKTOP_ICON_IMAGE_WIDTH,
                    WM_DESKTOP_ICON_IMAGE_HEIGHT,
                    WM_ICON_PIXEL_1BPP, WM_ICON_COLOUR_KEY_NONE, one_bit_pixels};
    wm_desktop_icon_desc desc = {&image, "One", 3};
    wm_icon_id id;
    CHECK(wm_desktop_add_icon(&context, &desc, &id) == WM_OK);
    wm_rect content;
    CHECK(wm_desktop_get_icon_bounds(&context, id, &content) == WM_OK);
    CHECK(wm_render(&context, &framebuffer) == WM_OK);
    CHECK(pixels[(size_t)content.y * TEST_STRIDE + (size_t)content.x] ==
          wm_color_to_pixel(theme.icon.one_bit_foreground));
    CHECK(pixels[(size_t)content.y * TEST_STRIDE + (size_t)(content.x + 1)] ==
          expected_background(&theme, content.x + 1, content.y));

    char long_label[65];
    memset(long_label, 'X', sizeof(long_label) - 1);
    long_label[sizeof(long_label) - 1] = '\0';
    rm_item items[RM_MAX_ITEMS];
    for (size_t i = 0; i < RM_MAX_ITEMS; ++i) {
        items[i] = (rm_item){
            .type = RM_ITEM_COMMAND, .label = long_label,
            .shortcut = NULL, .command = (uint32_t)i + 1,
            .enabled = true, .checked = false
        };
    }
    rm_menu menus[1] = {{.label = "File", .items = items, .count = RM_MAX_ITEMS}};
    ui_context ui;
    CHECK(ui_init(&ui, &framebuffer, menus, 1) == WM_OK);
    CHECK(wm_set_theme(&ui.windows, &theme) == WM_OK);
    CHECK(wm_desktop_add_icon(&ui.windows, &desc, &id) == WM_OK);
    CHECK(wm_desktop_get_icon_bounds(&ui.windows, id, &content) == WM_OK);
    CHECK(content.x == 544 && content.y == 324);

    rm_menu_bounds menu_bounds;
    CHECK(rm_get_menu_bounds(&ui.menus, 0, &menu_bounds) == WM_OK);
    int32_t sample_x = content.x + 2;
    int32_t sample_y = RM_BAR_HEIGHT + content.y + 10;
    CHECK(sample_x >= menu_bounds.popup.x &&
          (int64_t)sample_x < (int64_t)menu_bounds.popup.x + menu_bounds.popup.width);
    CHECK(sample_y >= menu_bounds.popup.y &&
          (int64_t)sample_y < (int64_t)menu_bounds.popup.y + menu_bounds.popup.height);
    wm_event open_menu = {
        .type = WM_EVENT_POINTER_DOWN, .x = 10, .y = 4,
        .button = WM_BUTTON_PRIMARY
    };
    ui_result result;
    CHECK(ui_handle_event(&ui, &open_menu, &result) == WM_OK);
    CHECK(result.menu_consumed);
    CHECK(ui_render(&ui) == WM_OK);
    CHECK(pixels[(size_t)sample_y * TEST_STRIDE + (size_t)sample_x] ==
          wm_color_to_pixel(theme.menu.dropdown_background));
    CHECK(padding_is_unchanged(pixels, TEST_STRIDE, TEST_WIDTH,
                               TEST_HEIGHT, sentinel));
    free(pixels);
    return true;
}

int main(void)
{
    if (!test_layout_and_lifecycle() ||
        !test_rendering_and_window_reveal() ||
        !test_one_bit_theme_and_menu_overlay()) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
