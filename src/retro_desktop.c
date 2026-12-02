#include "retro_wm.h"

#include <assert.h>
#include <string.h>

static wm_desktop_icon *find_icon(wm_desktop *desktop, wm_icon_id id,
                                  size_t *slot)
{
    for (size_t i = 0; i < WM_DESKTOP_MAX_ICONS; ++i) {
        if (id != WM_NO_ICON && desktop->icons[i].id == id) {
            if (slot != NULL) *slot = i;
            return &desktop->icons[i];
        }
    }
    return NULL;
}

static const wm_desktop_icon *find_const_icon(const wm_desktop *desktop,
                                              wm_icon_id id)
{
    for (size_t i = 0; i < WM_DESKTOP_MAX_ICONS; ++i) {
        if (id != WM_NO_ICON && desktop->icons[i].id == id) {
            return &desktop->icons[i];
        }
    }
    return NULL;
}

static bool valid_image(const icon_t *image)
{
    if (image == NULL || image->icon_pixels == NULL ||
        image->width != WM_DESKTOP_ICON_IMAGE_WIDTH ||
        image->height != WM_DESKTOP_ICON_IMAGE_HEIGHT) {
        return false;
    }

    switch (image->pixel_type) {
    case WM_ICON_PIXEL_1BPP:
        return true;
    case WM_ICON_PIXEL_RGB565:
        return image->colour_key == WM_ICON_COLOUR_KEY_NONE ||
               image->colour_key <= UINT16_MAX;
    case WM_ICON_PIXEL_RGB888:
        return image->colour_key == WM_ICON_COLOUR_KEY_NONE ||
               image->colour_key <= UINT32_C(0x00ffffff);
    default:
        return false;
    }
}

static bool make_candidate(const wm_desktop_icon_desc *desc,
                           wm_desktop_icon *candidate)
{
    if (desc == NULL || candidate == NULL || desc->caption == NULL ||
        !valid_image(desc->image)) {
        return false;
    }

    size_t caption_length = 0;
    while (caption_length < WM_DESKTOP_ICON_CAPTION_CAPACITY &&
           desc->caption[caption_length] != '\0') {
        if (desc->caption[caption_length] == '\r' ||
            desc->caption[caption_length] == '\n') {
            return false;
        }
        ++caption_length;
    }
    if (caption_length == 0 ||
        caption_length >= WM_DESKTOP_ICON_CAPTION_CAPACITY) {
        return false;
    }

    memset(candidate, 0, sizeof(*candidate));
    candidate->image = *desc->image;
    candidate->action_id = desc->action_id;
    memcpy(candidate->caption, desc->caption, caption_length + 1);
    return true;
}

static size_t slot_capacity(const wm_desktop *desktop)
{
    const int64_t min_width = WM_DESKTOP_ICON_RIGHT_MARGIN +
                              WM_DESKTOP_ICON_CONTENT_WIDTH +
                              WM_DESKTOP_ICON_SELECTION_HALO;
    const int64_t min_height = WM_DESKTOP_ICON_BOTTOM_MARGIN +
                               WM_DESKTOP_ICON_CONTENT_HEIGHT +
                               WM_DESKTOP_ICON_SELECTION_HALO;
    if (desktop->width < min_width || desktop->height < min_height) {
        return 0;
    }

    int64_t rows = ((int64_t)desktop->height - min_height) /
                   WM_DESKTOP_ICON_ROW_PITCH + 1;
    int64_t columns = ((int64_t)desktop->width - min_width) /
                      WM_DESKTOP_ICON_COLUMN_PITCH + 1;
    int64_t total = rows * columns;
    if (total > WM_DESKTOP_MAX_ICONS) total = WM_DESKTOP_MAX_ICONS;
    return (size_t)total;
}

static bool slot_bounds(const wm_desktop *desktop, size_t slot, wm_rect *bounds)
{
    size_t capacity = slot_capacity(desktop);
    if (bounds == NULL || slot >= capacity) return false;

    int64_t rows = ((int64_t)desktop->height -
                    (WM_DESKTOP_ICON_BOTTOM_MARGIN +
                     WM_DESKTOP_ICON_CONTENT_HEIGHT +
                     WM_DESKTOP_ICON_SELECTION_HALO)) /
                   WM_DESKTOP_ICON_ROW_PITCH + 1;
    int64_t column = (int64_t)slot / rows;
    int64_t row = (int64_t)slot % rows;
    int64_t x = (int64_t)desktop->width - WM_DESKTOP_ICON_RIGHT_MARGIN -
                WM_DESKTOP_ICON_CONTENT_WIDTH -
                column * WM_DESKTOP_ICON_COLUMN_PITCH;
    int64_t y = (int64_t)desktop->height - WM_DESKTOP_ICON_BOTTOM_MARGIN -
                WM_DESKTOP_ICON_CONTENT_HEIGHT -
                row * WM_DESKTOP_ICON_ROW_PITCH;
    int64_t left = x - WM_DESKTOP_ICON_SELECTION_HALO;
    int64_t top = y - WM_DESKTOP_ICON_SELECTION_HALO;
    int64_t right = x + WM_DESKTOP_ICON_CONTENT_WIDTH +
                    WM_DESKTOP_ICON_SELECTION_HALO;
    int64_t bottom = y + WM_DESKTOP_ICON_CONTENT_HEIGHT +
                     WM_DESKTOP_ICON_SELECTION_HALO;
    if (left < 0 || top < 0 || right > desktop->width ||
        bottom > desktop->height || x < INT32_MIN || x > INT32_MAX ||
        y < INT32_MIN || y > INT32_MAX) {
        return false;
    }

    *bounds = (wm_rect){(int32_t)x, (int32_t)y,
                        WM_DESKTOP_ICON_CONTENT_WIDTH,
                        WM_DESKTOP_ICON_CONTENT_HEIGHT};
    return true;
}

wm_status wm_desktop_add_icon(struct wm_context *context,
                              const wm_desktop_icon_desc *desc,
                              wm_icon_id *id)
{
    if (context == NULL || desc == NULL || id == NULL) {
        return WM_ERROR_ARGUMENT;
    }

    wm_desktop_icon candidate;
    if (!make_candidate(desc, &candidate)) return WM_ERROR_ARGUMENT;

    wm_desktop *desktop = &context->desktop;
    size_t capacity = slot_capacity(desktop);
    if (desktop->count >= WM_DESKTOP_MAX_ICONS || capacity == 0 ||
        desktop->next_id == WM_NO_ICON) {
        return WM_ERROR_CAPACITY;
    }

    size_t slot = capacity;
    for (size_t i = 0; i < capacity; ++i) {
        if (desktop->icons[i].id == WM_NO_ICON) {
            slot = i;
            break;
        }
    }
    if (slot == capacity || !slot_bounds(desktop, slot, &candidate.content)) {
        return WM_ERROR_CAPACITY;
    }

    candidate.id = desktop->next_id;
    desktop->next_id = candidate.id == UINT32_MAX
                     ? WM_NO_ICON : candidate.id + 1;
    desktop->icons[slot] = candidate;
    ++desktop->count;
    context->dirty = true;
    *id = candidate.id;
    return WM_OK;
}

wm_status wm_desktop_replace_icon(struct wm_context *context, wm_icon_id id,
                                  const wm_desktop_icon_desc *desc)
{
    if (context == NULL || id == WM_NO_ICON || desc == NULL) {
        return WM_ERROR_ARGUMENT;
    }

    wm_desktop_icon *entry = find_icon(&context->desktop, id, NULL);
    if (entry == NULL) return WM_ERROR_NOT_FOUND;

    wm_desktop_icon replacement;
    if (!make_candidate(desc, &replacement)) return WM_ERROR_ARGUMENT;
    replacement.id = entry->id;
    replacement.content = entry->content;
    *entry = replacement;
    if (context->desktop.selected == id) {
        context->desktop.selected = WM_NO_ICON;
    }
    context->dirty = true;
    return WM_OK;
}

wm_status wm_desktop_remove_icon(struct wm_context *context, wm_icon_id id)
{
    if (context == NULL || id == WM_NO_ICON) return WM_ERROR_ARGUMENT;

    wm_desktop_icon *entry = find_icon(&context->desktop, id, NULL);
    if (entry == NULL) return WM_ERROR_NOT_FOUND;
    if (context->desktop.selected == id) {
        context->desktop.selected = WM_NO_ICON;
    }
    memset(entry, 0, sizeof(*entry));
    --context->desktop.count;
    context->dirty = true;
    return WM_OK;
}

wm_status wm_desktop_get_icon_bounds(const struct wm_context *context,
                                     wm_icon_id id, wm_rect *bounds)
{
    if (context == NULL || id == WM_NO_ICON || bounds == NULL) {
        return WM_ERROR_ARGUMENT;
    }
    const wm_desktop_icon *entry = find_const_icon(&context->desktop, id);
    if (entry == NULL) return WM_ERROR_NOT_FOUND;
    *bounds = entry->content;
    return WM_OK;
}

wm_status wm_desktop_get_icon_action(const struct wm_context *context,
                                     wm_icon_id id, uint32_t *action_id)
{
    if (context == NULL || id == WM_NO_ICON || action_id == NULL) {
        return WM_ERROR_ARGUMENT;
    }
    const wm_desktop_icon *entry = find_const_icon(&context->desktop, id);
    if (entry == NULL) return WM_ERROR_NOT_FOUND;
    *action_id = entry->action_id;
    return WM_OK;
}

wm_status wm_desktop_get_selected_icon(const struct wm_context *context,
                                       wm_icon_id *id)
{
    if (context == NULL || id == NULL) return WM_ERROR_ARGUMENT;
    *id = context->desktop.selected;
    return WM_OK;
}

wm_status wm_desktop_set_selected_icon(struct wm_context *context,
                                       wm_icon_id id)
{
    if (context == NULL) return WM_ERROR_ARGUMENT;
    if (id != WM_NO_ICON && find_const_icon(&context->desktop, id) == NULL) {
        return WM_ERROR_NOT_FOUND;
    }
    if (context->desktop.selected != id) {
        context->desktop.selected = id;
        context->dirty = true;
    }
    return WM_OK;
}

size_t wm_desktop_icon_count(const struct wm_context *context)
{
    assert(context != NULL);
    return context->desktop.count;
}

static void caption_lines(const char *caption,
                          char lines[2][WM_DESKTOP_ICON_CAPTION_LINE_CAPACITY],
                          size_t *line_count)
{
    memset(lines, 0, 2 * WM_DESKTOP_ICON_CAPTION_LINE_CAPACITY);
    *line_count = 0;
    size_t length = strlen(caption);
    if (length <= WM_DESKTOP_ICON_CAPTION_LINE_CHARS) {
        memcpy(lines[0], caption, length);
        lines[0][length] = '\0';
        *line_count = 1;
        return;
    }

    size_t position = 0;
    size_t line = 0;
    while (position < length && line < 2) {
        while (position < length && caption[position] == ' ') ++position;
        if (position == length) break;

        size_t used = 0;
        while (position < length) {
            while (position < length && caption[position] == ' ') ++position;
            if (position == length) break;

            size_t end = position;
            while (end < length && caption[end] != ' ') ++end;
            size_t word_length = end - position;
            if (word_length > WM_DESKTOP_ICON_CAPTION_LINE_CHARS) {
                if (used != 0) break;
                memcpy(lines[line], caption + position,
                       WM_DESKTOP_ICON_CAPTION_LINE_CHARS);
                used = WM_DESKTOP_ICON_CAPTION_LINE_CHARS;
                position += WM_DESKTOP_ICON_CAPTION_LINE_CHARS;
                break;
            }
            if (used != 0 &&
                used + 1 + word_length > WM_DESKTOP_ICON_CAPTION_LINE_CHARS) {
                break;
            }
            if (used != 0) lines[line][used++] = ' ';
            memcpy(lines[line] + used, caption + position, word_length);
            used += word_length;
            position = end;
        }
        lines[line][used] = '\0';
        if (used == 0) break;
        ++line;
    }
    *line_count = line;
}

wm_status wm_desktop_render(const wm_desktop *desktop,
                            wm_framebuffer *framebuffer,
                            const wm_theme *theme)
{
    if (desktop == NULL || framebuffer == NULL || theme == NULL ||
        framebuffer->pixels == NULL || desktop->width <= 0 ||
        desktop->height <= 0 || framebuffer->width != desktop->width ||
        framebuffer->height != desktop->height ||
        framebuffer->stride_pixels < (size_t)framebuffer->width ||
        (size_t)framebuffer->height >
            SIZE_MAX / framebuffer->stride_pixels ||
        framebuffer->stride_pixels * (size_t)framebuffer->height >
            SIZE_MAX / sizeof(wm_pixel)) {
        return WM_ERROR_ARGUMENT;
    }

    wm_canvas canvas = {
        framebuffer,
        {0, 0, framebuffer->width, framebuffer->height},
        0, 0
    };
    for (size_t i = 0; i < WM_DESKTOP_MAX_ICONS; ++i) {
        const wm_desktop_icon *entry = &desktop->icons[i];
        if (entry->id == WM_NO_ICON) continue;

        wm_rect content = entry->content;
        if (entry->id == desktop->selected) {
            wm_canvas_fill(&canvas, (wm_rect){
                content.x - WM_DESKTOP_ICON_SELECTION_HALO,
                content.y - WM_DESKTOP_ICON_SELECTION_HALO,
                WM_DESKTOP_ICON_SELECTION_WIDTH,
                WM_DESKTOP_ICON_SELECTION_HEIGHT
            }, theme->icon.selection_background);
        }

        wm_status status = wm_canvas_icon(&canvas, content.x, content.y,
                                         &entry->image,
                                         theme->icon.one_bit_foreground);
        if (status != WM_OK) return status;

        char lines[2][WM_DESKTOP_ICON_CAPTION_LINE_CAPACITY];
        size_t line_count;
        caption_lines(entry->caption, lines, &line_count);
        wm_canvas text_canvas = canvas;
        text_canvas.clip = (wm_rect){
            content.x, content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT,
            WM_DESKTOP_ICON_CAPTION_WIDTH, WM_DESKTOP_ICON_CAPTION_HEIGHT
        };
        for (size_t line = 0; line < line_count; ++line) {
            size_t length = strlen(lines[line]);
            int32_t text_width = (int32_t)length * WM_TEXT_WIDTH;
            int32_t text_x = content.x +
                (WM_DESKTOP_ICON_CAPTION_WIDTH - text_width) / 2;
            int32_t text_y = content.y + WM_DESKTOP_ICON_IMAGE_HEIGHT;
            if (line_count == 1) {
                text_y += (WM_DESKTOP_ICON_CAPTION_HEIGHT - WM_TEXT_HEIGHT) / 2;
            } else {
                text_y += (int32_t)line * (WM_TEXT_HEIGHT + 4);
            }
            wm_color color = entry->id == desktop->selected
                           ? theme->icon.selected_caption_text
                           : theme->icon.caption_text;
            wm_canvas_text(&text_canvas, text_x, text_y, lines[line], color);
        }
    }
    return WM_OK;
}
