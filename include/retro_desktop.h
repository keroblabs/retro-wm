#ifndef RETRO_DESKTOP_H
#define RETRO_DESKTOP_H

#include <stddef.h>
#include <stdint.h>

#include "retro_icon.h"
#include "retro_theme.h"
#include "retro_types.h"

enum {
    WM_DESKTOP_MAX_ICONS = 16,
    WM_DESKTOP_ICON_IMAGE_WIDTH = 64,
    WM_DESKTOP_ICON_IMAGE_HEIGHT = 64,
    WM_DESKTOP_ICON_CAPTION_WIDTH = 64,
    WM_DESKTOP_ICON_CAPTION_HEIGHT = 32,
    WM_DESKTOP_ICON_CONTENT_WIDTH = 64,
    WM_DESKTOP_ICON_CONTENT_HEIGHT = 96,
    WM_DESKTOP_ICON_RIGHT_MARGIN = 32,
    WM_DESKTOP_ICON_BOTTOM_MARGIN = 32,
    WM_DESKTOP_ICON_GAP = 16,
    WM_DESKTOP_ICON_SELECTION_HALO = 8,
    WM_DESKTOP_ICON_SELECTION_WIDTH =
        WM_DESKTOP_ICON_CONTENT_WIDTH + 2 * WM_DESKTOP_ICON_SELECTION_HALO,
    WM_DESKTOP_ICON_SELECTION_HEIGHT =
        WM_DESKTOP_ICON_CONTENT_HEIGHT + 2 * WM_DESKTOP_ICON_SELECTION_HALO,
    WM_DESKTOP_ICON_COLUMN_PITCH = WM_DESKTOP_ICON_CONTENT_WIDTH + WM_DESKTOP_ICON_GAP,
    WM_DESKTOP_ICON_ROW_PITCH = WM_DESKTOP_ICON_CONTENT_HEIGHT + WM_DESKTOP_ICON_GAP,
    WM_DESKTOP_ICON_CAPTION_CAPACITY = 32,
    WM_DESKTOP_ICON_CAPTION_LINE_CHARS = 8,
    WM_DESKTOP_ICON_CAPTION_LINE_CAPACITY = WM_DESKTOP_ICON_CAPTION_LINE_CHARS + 1
};

typedef uint32_t wm_icon_id;
#define WM_NO_ICON UINT32_C(0)

typedef struct {
    /* The descriptor is copied; its icon_pixels storage remains borrowed. */
    const icon_t *image;
    /* Caption bytes are copied; captions must be 1-31 bytes and contain no CR or LF. */
    const char *caption;
    uint32_t action_id;
} wm_desktop_icon_desc;

typedef struct {
    wm_icon_id id;
    wm_rect content;
    uint32_t action_id;
    icon_t image;
    char caption[WM_DESKTOP_ICON_CAPTION_CAPACITY];
} wm_desktop_icon;

typedef struct {
    int32_t width, height;
    wm_desktop_icon icons[WM_DESKTOP_MAX_ICONS];
    size_t count;
    wm_icon_id next_id;
    wm_icon_id selected;
} wm_desktop;

struct wm_context;

wm_status wm_desktop_add_icon(struct wm_context *context,
                              const wm_desktop_icon_desc *desc,
                              wm_icon_id *id);
wm_status wm_desktop_replace_icon(struct wm_context *context, wm_icon_id id,
                                  const wm_desktop_icon_desc *desc);
wm_status wm_desktop_remove_icon(struct wm_context *context, wm_icon_id id);
wm_status wm_desktop_get_icon_bounds(const struct wm_context *context,
                                     wm_icon_id id, wm_rect *bounds);
wm_status wm_desktop_get_icon_action(const struct wm_context *context,
                                     wm_icon_id id, uint32_t *action_id);
wm_status wm_desktop_get_selected_icon(const struct wm_context *context,
                                       wm_icon_id *id);
wm_status wm_desktop_set_selected_icon(struct wm_context *context,
                                       wm_icon_id id);
size_t wm_desktop_icon_count(const struct wm_context *context);

/* Called by wm_render; applications should render through the window manager. */
wm_status wm_desktop_render(const wm_desktop *desktop,
                            wm_framebuffer *framebuffer,
                            const wm_theme *theme);

#endif
