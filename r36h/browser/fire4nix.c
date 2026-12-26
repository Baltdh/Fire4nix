/* Fire4Nix for the R36H: a WebKitGTK browser driven by the console's buttons.
 *
 * Pages are painted by the CPU and handed to the compositor as plain shared
 * memory (wl_shm). Nothing here needs EGL, GLES or the Mali driver.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <gtk/gtk.h>
#include <linux/input.h>
#include <math.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <glib-unix.h>
#include <webkit2/webkit2.h>

#define HOME_URI "file:///usr/share/fire4nix/inicio.html"
#define TICK_MS 16
#define KB_ROWS 5
#define KB_COLS 10
#define KB_ROW_H 44
#define KB_BAR_H 46

typedef enum { TARGET_PAGE, TARGET_ADDRESS } KeyboardTarget;

typedef struct {
    double min, max;
    double value; /* -1..1, zero inside the dead zone */
} Axis;

typedef struct {
    int fd;
    Axis x, y, rx, ry;
    int hat_x, hat_y;
    int right_x_code, right_y_code;
} Pad;

static struct {
    GtkWidget *window, *overlay, *canvas;
    WebKitWebView *view;
    GPtrArray *pads;
    /* pointer */
    double px, py;
    gboolean pointer_visible;
    guint tick;
    double scroll_carry;
    /* buttons */
    gboolean select_down, select_used;
    guint repeat_timer;
    guint repeat_key;
    /* keyboard */
    gboolean kb_open;
    KeyboardTarget kb_target;
    int kb_layer, kb_row, kb_col;
    gboolean kb_shift;
    GString *address;
    /* <select> list */
    WebKitOptionMenu *menu;
    guint menu_index;
    /* message at the bottom */
    char *toast;
    guint toast_timer;
    double progress;
    gboolean page_loaded;
    int exit_code;
} app;

/* ---------- drawing ---------- */

static const char *const layers[3][4] = {
    {"qwertyuiop", "asdfghjklç", "zxcvbnm./-", "1234567890"},
    {"áàâãéêíóôõ", "ú,ñ@#$%&*+", "()[]{}<>=_", "!?;:'\"ü\\|~"},
};
/* The last row holds actions instead of characters. */
enum { ACT_SHIFT, ACT_LAYER, ACT_COM, ACT_SPACE, ACT_ERASE, ACT_ENTER, ACT_COUNT };
static const struct { int col, span; const char *label; } actions[ACT_COUNT] = {
    {0, 1, "⇧"}, {1, 1, "@á"}, {2, 1, ".com"}, {3, 3, "espaço"}, {6, 2, "apagar"}, {8, 2, "ir"},
};

static void refresh(void) { gtk_widget_queue_draw(app.canvas); }

static void key_text(int row, int col, char out[8]) {
    const char *p = g_utf8_offset_to_pointer(layers[app.kb_layer][row], col);
    gunichar c = g_utf8_get_char(p);
    if (app.kb_shift) c = g_unichar_toupper(c);
    out[g_unichar_to_utf8(c, out)] = 0;
}

static int action_at(int col) {
    for (int i = ACT_COUNT - 1; i >= 0; i--)
        if (col >= actions[i].col) return i;
    return 0;
}

static int kb_top(int height) {
    return height - KB_ROWS * KB_ROW_H - (app.kb_target == TARGET_ADDRESS ? KB_BAR_H : 0);
}

static void round_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI_2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI_2);
    cairo_close_path(cr);
}

static void text(cairo_t *cr, const char *s, double x, double y, double w, double size,
                 gboolean centered, PangoEllipsizeMode ellipsize) {
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string("DejaVu Sans");
    int height;
    pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_single_paragraph_mode(layout, TRUE);
    pango_layout_set_width(layout, w * PANGO_SCALE);
    pango_layout_set_ellipsize(layout, ellipsize);
    pango_layout_set_alignment(layout, centered ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT);
    pango_layout_set_text(layout, s, -1);
    pango_layout_get_pixel_size(layout, NULL, &height);
    cairo_move_to(cr, x, y - height / 2.0);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(font);
    g_object_unref(layout);
}

static void draw_key(cairo_t *cr, double x, double y, double w, const char *label,
                     gboolean special, gboolean selected) {
    round_rect(cr, x + 2, y + 2, w - 4, KB_ROW_H - 4, 7);
    if (selected) cairo_set_source_rgb(cr, 1, .54, .12);
    else if (special) cairo_set_source_rgb(cr, .17, .23, .33);
    else cairo_set_source_rgb(cr, .106, .145, .22);
    cairo_fill(cr);
    if (selected) cairo_set_source_rgb(cr, .11, .06, 0);
    else cairo_set_source_rgb(cr, .95, .96, .98);
    text(cr, label, x + 2, y + KB_ROW_H / 2.0, w - 4, special ? 15 : 19, TRUE, PANGO_ELLIPSIZE_NONE);
}

static void draw_keyboard(cairo_t *cr, int width, int height) {
    double cell = width / (double)KB_COLS;
    double y = kb_top(height);
    cairo_set_source_rgb(cr, .06, .09, .145);
    cairo_rectangle(cr, 0, y, width, height - y);
    cairo_fill(cr);
    if (app.kb_target == TARGET_ADDRESS) {
        round_rect(cr, 6, y + 5, width - 12, KB_BAR_H - 8, 8);
        cairo_set_source_rgb(cr, .95, .96, .98);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, .06, .09, .145);
        char *line = app.address->len ? g_strconcat(app.address->str, "|", NULL)
                                      : g_strdup("Digite um site ou uma pesquisa");
        text(cr, line, 18, y + 5 + (KB_BAR_H - 8) / 2.0, width - 36, 18, FALSE, PANGO_ELLIPSIZE_START);
        g_free(line);
        y += KB_BAR_H;
    }
    for (int row = 0; row < KB_ROWS - 1; row++, y += KB_ROW_H)
        for (int col = 0; col < KB_COLS; col++) {
            char label[8];
            key_text(row, col, label);
            draw_key(cr, col * cell, y, cell, label, FALSE, row == app.kb_row && col == app.kb_col);
        }
    for (int i = 0; i < ACT_COUNT; i++) {
        const char *label = i == ACT_LAYER && app.kb_layer ? "abc"
            : i == ACT_ENTER && app.kb_target == TARGET_PAGE ? "enter" : actions[i].label;
        draw_key(cr, actions[i].col * cell, y, actions[i].span * cell, label, TRUE,
                 app.kb_row == KB_ROWS - 1 && action_at(app.kb_col) == i);
    }
}

static void draw_menu(cairo_t *cr, int width, int height) {
    guint total = webkit_option_menu_get_n_items(app.menu);
    guint shown = MIN(total, 9), first = 0;
    if (app.menu_index >= shown) first = app.menu_index - shown + 1;
    double h = shown * 44 + 12, y = (height - h) / 2;
    cairo_set_source_rgba(cr, 0, 0, 0, .55);
    cairo_paint(cr);
    round_rect(cr, 40, y, width - 80, h, 12);
    cairo_set_source_rgb(cr, .106, .145, .22);
    cairo_fill(cr);
    y += 6;
    for (guint i = first; i < first + shown; i++, y += 44) {
        WebKitOptionMenuItem *item = webkit_option_menu_get_item(app.menu, i);
        gboolean on = i == app.menu_index;
        if (on) {
            round_rect(cr, 46, y + 2, width - 92, 40, 8);
            cairo_set_source_rgb(cr, 1, .54, .12);
            cairo_fill(cr);
        }
        if (on) cairo_set_source_rgb(cr, .11, .06, 0);
        else if (webkit_option_menu_item_is_enabled(item)) cairo_set_source_rgb(cr, .95, .96, .98);
        else cairo_set_source_rgb(cr, .5, .56, .66);
        text(cr, webkit_option_menu_item_get_label(item), 60, y + 22, width - 120, 17, FALSE,
             PANGO_ELLIPSIZE_END);
    }
}

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)data;
    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);
    if (app.progress > 0 && app.progress < 1) {
        cairo_set_source_rgb(cr, 1, .54, .12);
        cairo_rectangle(cr, 0, 0, width * app.progress, 4);
        cairo_fill(cr);
    }
    if (app.toast && !app.kb_open) {
        round_rect(cr, 20, height - 58, width - 40, 42, 10);
        cairo_set_source_rgba(cr, .06, .09, .145, .95);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, .95, .96, .98);
        text(cr, app.toast, 34, height - 37, width - 68, 16, TRUE, PANGO_ELLIPSIZE_END);
    }
    if (app.menu) draw_menu(cr, width, height);
    if (app.kb_open) draw_keyboard(cr, width, height);
    if (app.pointer_visible) {
        static const double shape[][2] = {{0, 0}, {0, 19}, {4.5, 15}, {7.8, 22}, {11, 20.6}, {7.8, 13.8}, {13.8, 13.4}};
        for (guint i = 0; i < G_N_ELEMENTS(shape); i++)
            cairo_line_to(cr, app.px + shape[i][0], app.py + shape[i][1]);
        cairo_close_path(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0, 0, 0);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
    }
    return TRUE;
}

static gboolean hide_toast(gpointer data) {
    (void)data;
    app.toast_timer = 0;
    g_clear_pointer(&app.toast, g_free);
    refresh();
    return G_SOURCE_REMOVE;
}

static void toast(const char *message) {
    if (app.toast_timer) g_source_remove(app.toast_timer);
    g_free(app.toast);
    app.toast = g_strdup(message);
    app.toast_timer = g_timeout_add(2500, hide_toast, NULL);
    refresh();
}

/* ---------- synthetic input for the page ---------- */

static void send_key(guint keyval, GdkModifierType state) {
    GdkDisplay *display = gdk_display_get_default();
    GdkWindow *window = gtk_widget_get_window(app.window);
    GdkKeymapKey *keys = NULL;
    int count = 0;
    guint16 code = 0;
    if (gdk_keymap_get_entries_for_keyval(gdk_keymap_get_for_display(display), keyval, &keys, &count) && count)
        code = keys[0].keycode;
    g_free(keys);
    for (int press = 1; press >= 0; press--) {
        GdkEvent *event = gdk_event_new(press ? GDK_KEY_PRESS : GDK_KEY_RELEASE);
        event->key.window = g_object_ref(window);
        event->key.time = g_get_monotonic_time() / 1000;
        event->key.keyval = keyval;
        event->key.state = state;
        event->key.hardware_keycode = code;
        gdk_event_set_device(event, gdk_seat_get_keyboard(gdk_display_get_default_seat(display)));
        gtk_main_do_event(event);
        gdk_event_free(event);
    }
}

static void send_pointer(GdkEventType type, double dx, double dy) {
    GdkWindow *window = gtk_widget_get_window(GTK_WIDGET(app.view));
    if (!window) return;
    GdkEvent *event = gdk_event_new(type);
    event->any.window = g_object_ref(window);
    guint32 now = g_get_monotonic_time() / 1000;
    if (type == GDK_MOTION_NOTIFY) {
        event->motion.time = now;
        event->motion.x = event->motion.x_root = app.px;
        event->motion.y = event->motion.y_root = app.py;
    } else if (type == GDK_SCROLL) {
        event->scroll.time = now;
        event->scroll.x = event->scroll.x_root = app.px;
        event->scroll.y = event->scroll.y_root = app.py;
        event->scroll.direction = GDK_SCROLL_SMOOTH;
        event->scroll.delta_x = dx;
        event->scroll.delta_y = dy;
    } else {
        event->button.time = now;
        event->button.x = event->button.x_root = app.px;
        event->button.y = event->button.y_root = app.py;
        event->button.button = GDK_BUTTON_PRIMARY;
        event->button.state = type == GDK_BUTTON_RELEASE ? GDK_BUTTON1_MASK : 0;
    }
    GdkSeat *seat = gdk_display_get_default_seat(gdk_display_get_default());
    gdk_event_set_device(event, gdk_seat_get_pointer(seat));
    gtk_main_do_event(event);
    gdk_event_free(event);
}

/* ---------- navigation ---------- */

static char *address_to_uri(const char *typed) {
    char *value = g_strstrip(g_strdup(typed)), *uri;
    if (g_regex_match_simple("^(https?|file)://", value, G_REGEX_CASELESS, 0) || !strcmp(value, "about:blank"))
        return value;
    if (g_regex_match_simple("^(localhost|\\d{1,3}(\\.\\d{1,3}){3})(:\\d+)?([/?#]\\S*)?$", value, G_REGEX_CASELESS, 0))
        uri = g_strconcat("http://", value, NULL);
    else if (g_regex_match_simple("^([^\\s./?#:@]+\\.)+[^\\s./?#:@\\d]{2,}(:\\d+)?([/?#]\\S*)?$", value, 0, 0))
        uri = g_strconcat("https://", value, NULL);
    else {
        char *query = g_uri_escape_string(value, NULL, FALSE);
        uri = g_strconcat("https://lite.duckduckgo.com/lite/?q=", query, NULL);
        g_free(query);
    }
    g_free(value);
    return uri;
}

static void open_keyboard(KeyboardTarget target) {
    app.kb_open = TRUE;
    app.kb_target = target;
    app.kb_layer = 0;
    app.kb_shift = FALSE;
    app.kb_row = app.kb_col = 0;
    if (target == TARGET_ADDRESS) g_string_truncate(app.address, 0);
    /* Shrink the page so the field being filled is not under the keys. */
    int reserved = KB_ROWS * KB_ROW_H + (target == TARGET_ADDRESS ? KB_BAR_H : 0);
    gtk_widget_set_margin_bottom(GTK_WIDGET(app.view), reserved);
    if (target == TARGET_PAGE)
        webkit_web_view_evaluate_javascript(app.view,
            "setTimeout(()=>{const e=document.activeElement;if(e)e.scrollIntoView({block:'center'})},250)",
            -1, NULL, NULL, NULL, NULL, NULL);
    refresh();
}

static void close_keyboard(void) {
    app.kb_open = FALSE;
    gtk_widget_set_margin_bottom(GTK_WIDGET(app.view), 0);
    refresh();
}

static void close_menu(void) {
    if (!app.menu) return;
    webkit_option_menu_close(app.menu);
    g_clear_object(&app.menu);
    refresh();
}

/* What does A do on the focused element? Text fields must open the keyboard:
 * sending Enter there would submit a half-filled form. */
static const char FOCUS_KIND[] =
    "(()=>{let e=document.activeElement;"
    "while(e&&e.shadowRoot&&e.shadowRoot.activeElement)e=e.shadowRoot.activeElement;"
    "if(!e||e===document.body)return 'none';"
    "if(e.isContentEditable||e.tagName==='TEXTAREA')return 'text';"
    "if(e.tagName==='SELECT')return 'space';"
    "if(e.tagName==='INPUT'){const t=e.type;"
    "if(/^(checkbox|radio)$/.test(t))return 'space';"
    "if(!/^(button|submit|reset|image|file|range|color)$/.test(t))return e.readOnly||e.disabled?'enter':'text';}"
    "return 'enter'})()";

static void on_focus_kind(GObject *object, GAsyncResult *result, gpointer clicked) {
    JSCValue *value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, NULL);
    char *kind = value ? jsc_value_to_string(value) : g_strdup("enter");
    if (!strcmp(kind, "text")) open_keyboard(TARGET_PAGE);
    else if (!clicked) send_key(!strcmp(kind, "space") ? GDK_KEY_space : GDK_KEY_Return, 0);
    g_free(kind);
    g_clear_object(&value);
}

static gboolean check_after_click(gpointer data) {
    (void)data;
    webkit_web_view_evaluate_javascript(app.view, FOCUS_KIND, -1, NULL, NULL, NULL, on_focus_kind,
                                        GINT_TO_POINTER(1));
    return G_SOURCE_REMOVE;
}

/* ---------- keyboard ---------- */

static void type_char(gunichar c) {
    if (app.kb_target == TARGET_ADDRESS) g_string_append_unichar(app.address, c);
    else send_key(gdk_unicode_to_keyval(c), 0);
}

static void press_key(void) {
    if (app.kb_row < KB_ROWS - 1) {
        char label[8];
        key_text(app.kb_row, app.kb_col, label);
        type_char(g_utf8_get_char(label));
        app.kb_shift = FALSE;
    } else switch (action_at(app.kb_col)) {
        case ACT_SHIFT: app.kb_shift = !app.kb_shift; break;
        case ACT_LAYER: app.kb_layer = !app.kb_layer; break;
        case ACT_COM: for (const char *p = ".com"; *p; p++) type_char(*p); break;
        case ACT_SPACE: type_char(' '); break;
        case ACT_ERASE:
            if (app.kb_target == TARGET_PAGE) send_key(GDK_KEY_BackSpace, 0);
            else if (app.address->len)
                g_string_truncate(app.address,
                    g_utf8_find_prev_char(app.address->str, app.address->str + app.address->len) - app.address->str);
            break;
        case ACT_ENTER:
            close_keyboard();
            if (app.kb_target == TARGET_PAGE) send_key(GDK_KEY_Return, 0);
            else if (*g_strstrip(app.address->str)) {
                char *uri = address_to_uri(app.address->str);
                webkit_web_view_load_uri(app.view, uri);
                g_free(uri);
            }
            return;
    }
    refresh();
}

static void move_key(guint key) {
    int last = KB_ROWS - 1;
    if (app.kb_row == last && (key == GDK_KEY_Left || key == GDK_KEY_Right)) {
        int next = (action_at(app.kb_col) + (key == GDK_KEY_Right ? 1 : ACT_COUNT - 1)) % ACT_COUNT;
        app.kb_col = actions[next].col;
    } else if (key == GDK_KEY_Left) app.kb_col = (app.kb_col + KB_COLS - 1) % KB_COLS;
    else if (key == GDK_KEY_Right) app.kb_col = (app.kb_col + 1) % KB_COLS;
    else if (key == GDK_KEY_Up) app.kb_row = (app.kb_row + last) % KB_ROWS;
    else app.kb_row = (app.kb_row + 1) % KB_ROWS;
    refresh();
}

/* Pointer on top of the keyboard: select the key under it. */
static gboolean pick_key(void) {
    int width = gtk_widget_get_allocated_width(app.canvas);
    int height = gtk_widget_get_allocated_height(app.canvas);
    int first = height - KB_ROWS * KB_ROW_H;
    if (!app.pointer_visible || app.py < first) return FALSE;
    app.kb_row = MIN((int)(app.py - first) / KB_ROW_H, KB_ROWS - 1);
    app.kb_col = CLAMP((int)(app.px * KB_COLS / width), 0, KB_COLS - 1);
    return TRUE;
}

/* ---------- buttons ---------- */

static void arrow(guint key) {
    if (app.menu) {
        guint total = webkit_option_menu_get_n_items(app.menu);
        if (key == GDK_KEY_Up && app.menu_index) app.menu_index--;
        if (key == GDK_KEY_Down && app.menu_index + 1 < total) app.menu_index++;
        refresh();
        return;
    }
    app.pointer_visible = FALSE;
    if (app.kb_open) move_key(key);
    else send_key(key, 0);
    refresh();
}

static gboolean repeat_again(gpointer data) {
    (void)data;
    arrow(app.repeat_key);
    app.repeat_timer = g_timeout_add(90, repeat_again, NULL);
    return G_SOURCE_REMOVE;
}

static void direction(guint key, gboolean down) {
    if (down) {
        if (app.repeat_timer) g_source_remove(app.repeat_timer);
        app.repeat_key = key;
        arrow(key);
        app.repeat_timer = g_timeout_add(400, repeat_again, NULL);
    } else if (app.repeat_timer && app.repeat_key == key) {
        g_source_remove(app.repeat_timer);
        app.repeat_timer = 0;
    }
}

static void zoom(double step) {
    double level = CLAMP(webkit_web_view_get_zoom_level(app.view) + step, 0.5, 2.5);
    webkit_web_view_set_zoom_level(app.view, level);
    char *message = g_strdup_printf("Zoom %d%%", (int)round(level * 100));
    toast(message);
    g_free(message);
}

static void press_a(void) {
    if (app.menu) {
        webkit_option_menu_activate_item(app.menu, app.menu_index);
        close_menu();
    } else if (app.kb_open && (!app.pointer_visible || pick_key())) {
        press_key();
    } else if (app.pointer_visible) {
        send_pointer(GDK_BUTTON_PRESS, 0, 0);
        send_pointer(GDK_BUTTON_RELEASE, 0, 0);
        g_timeout_add(120, check_after_click, NULL);
    } else {
        webkit_web_view_evaluate_javascript(app.view, FOCUS_KIND, -1, NULL, NULL, NULL, on_focus_kind, NULL);
    }
}

static void press_b(void) {
    if (app.menu) close_menu();
    else if (app.kb_open) close_keyboard();
    else if (webkit_web_view_is_loading(app.view) && webkit_web_view_get_estimated_load_progress(app.view) < 1
             && webkit_web_view_get_uri(app.view)) webkit_web_view_stop_loading(app.view), toast("Carregamento interrompido");
    else if (webkit_web_view_can_go_back(app.view)) webkit_web_view_go_back(app.view);
    else toast("Select + Start fecha o navegador");
}

static void button(int code, gboolean down) {
    switch (code) {
        case BTN_DPAD_UP: direction(GDK_KEY_Up, down); return;
        case BTN_DPAD_DOWN: direction(GDK_KEY_Down, down); return;
        case BTN_DPAD_LEFT: direction(GDK_KEY_Left, down); return;
        case BTN_DPAD_RIGHT: direction(GDK_KEY_Right, down); return;
        case BTN_SELECT:
            /* Alone it goes home, but only on release: it is also half of the exit combination. */
            if (!down && app.select_down && !app.select_used) {
                close_keyboard();
                close_menu();
                webkit_web_view_load_uri(app.view, HOME_URI);
            }
            app.select_down = down;
            app.select_used = FALSE;
            return;
    }
    if (!down) return;
    if (app.select_down) {
        app.select_used = TRUE;
        if (code == BTN_START) gtk_main_quit();
        return;
    }
    switch (code) {
        /* ROCKNIX reports the key printed "A" as BTN_EAST and "B" as BTN_SOUTH. */
        case BTN_EAST: press_a(); break;
        case BTN_SOUTH: press_b(); break;
        case BTN_NORTH: webkit_web_view_reload(app.view); toast("Atualizando"); break;
        case BTN_WEST: app.kb_open ? close_keyboard() : open_keyboard(TARGET_PAGE); break;
        case BTN_START: app.kb_open ? close_keyboard() : open_keyboard(TARGET_ADDRESS); break;
        case BTN_TL: send_key(GDK_KEY_Page_Up, 0); break;
        case BTN_TR: send_key(GDK_KEY_Page_Down, 0); break;
        case BTN_TL2: zoom(-.1); break;
        case BTN_TR2: zoom(.1); break;
    }
}

static gboolean on_tick(gpointer data) {
    (void)data;
    double x = 0, y = 0, scroll = 0;
    for (guint i = 0; i < app.pads->len; i++) {
        Pad *pad = g_ptr_array_index(app.pads, i);
        x += pad->x.value;
        y += pad->y.value;
        scroll += pad->ry.value;
    }
    if (!x && !y && !scroll) {
        app.tick = 0;
        return G_SOURCE_REMOVE;
    }
    if (x || y) {
        /* Squared response: slow near the centre for small links. */
        double speed = hypot(x, y) * 9;
        app.px = CLAMP(app.px + x * speed, 0, gtk_widget_get_allocated_width(app.canvas) - 1);
        app.py = CLAMP(app.py + y * speed, 0, gtk_widget_get_allocated_height(app.canvas) - 1);
        app.pointer_visible = TRUE;
        if (app.kb_open) pick_key();
        send_pointer(GDK_MOTION_NOTIFY, 0, 0);
        refresh();
    }
    if (scroll) send_pointer(GDK_SCROLL, 0, scroll * fabs(scroll) * .45);
    return G_SOURCE_CONTINUE;
}

static void set_axis(Axis *axis, int raw) {
    double middle = (axis->min + axis->max) / 2, half = (axis->max - axis->min) / 2;
    double value = half ? CLAMP((raw - middle) / half, -1, 1) : 0;
    axis->value = fabs(value) < .18 ? 0 : (value - copysign(.18, value)) / .82;
    if (axis->value && !app.tick) app.tick = g_timeout_add(TICK_MS, on_tick, NULL);
}

static void hat(int *previous, int value, guint negative, guint positive) {
    if (*previous < 0 && value >= 0) direction(negative, FALSE);
    if (*previous > 0 && value <= 0) direction(positive, FALSE);
    if (value < 0 && *previous >= 0) direction(negative, TRUE);
    if (value > 0 && *previous <= 0) direction(positive, TRUE);
    *previous = value;
}

static gboolean on_input(gint fd, GIOCondition condition, gpointer data) {
    Pad *pad = data;
    struct input_event events[32];
    ssize_t size = condition & (G_IO_HUP | G_IO_ERR) && !(condition & G_IO_IN) ? 0 : read(fd, events, sizeof events);
    if (size < 0 && (errno == EAGAIN || errno == EINTR)) return G_SOURCE_CONTINUE;
    if (size <= 0) { /* unplugged */
        pad->x.value = pad->y.value = pad->rx.value = pad->ry.value = 0;
        return G_SOURCE_REMOVE;
    }
    for (size_t i = 0; i < size / sizeof *events; i++) {
        int code = events[i].code, value = events[i].value;
        if (events[i].type == EV_KEY && value != 2) button(code, value);
        else if (events[i].type != EV_ABS) continue;
        else if (code == ABS_X) set_axis(&pad->x, value);
        else if (code == ABS_Y) set_axis(&pad->y, value);
        else if (code == pad->right_x_code) set_axis(&pad->rx, value);
        else if (code == pad->right_y_code) set_axis(&pad->ry, value);
        else if (code == ABS_HAT0X) hat(&pad->hat_x, value, GDK_KEY_Left, GDK_KEY_Right);
        else if (code == ABS_HAT0Y) hat(&pad->hat_y, value, GDK_KEY_Up, GDK_KEY_Down);
    }
    return G_SOURCE_CONTINUE;
}

static void axis_range(int fd, int code, Axis *axis) {
    struct input_absinfo info;
    if (ioctl(fd, EVIOCGABS(code), &info) == 0 && info.maximum > info.minimum) {
        axis->min = info.minimum;
        axis->max = info.maximum;
    } else {
        axis->min = -1800;
        axis->max = 1800;
    }
}

/* The launcher opened the devices as root and passes only their descriptors. */
static void open_pads(void) {
    const char *list = g_getenv("FIRE4NIX_INPUT_FDS");
    char **fds = g_strsplit(list ? list : "", ",", -1);
    for (int i = 0; fds[i]; i++) {
        if (!*fds[i]) continue;
        Pad *pad = g_new0(Pad, 1);
        struct input_absinfo info;
        pad->fd = atoi(fds[i]);
        gboolean uses_z = ioctl(pad->fd, EVIOCGABS(ABS_RX), &info) == 0 && info.maximum <= info.minimum;
        pad->right_x_code = uses_z ? ABS_Z : ABS_RX;
        pad->right_y_code = uses_z ? ABS_RZ : ABS_RY;
        axis_range(pad->fd, ABS_X, &pad->x);
        axis_range(pad->fd, ABS_Y, &pad->y);
        axis_range(pad->fd, pad->right_x_code, &pad->rx);
        axis_range(pad->fd, pad->right_y_code, &pad->ry);
        g_unix_set_fd_nonblocking(pad->fd, TRUE, NULL);
        g_unix_fd_add(pad->fd, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, pad);
        g_ptr_array_add(app.pads, pad);
    }
    g_strfreev(fds);
    g_unsetenv("FIRE4NIX_INPUT_FDS");
    g_message("gamepads=%u", app.pads->len);
}

/* ---------- WebKit signals ---------- */

static void on_load(WebKitWebView *view, WebKitLoadEvent event, gpointer data) {
    (void)data;
    if (event == WEBKIT_LOAD_STARTED) close_menu();
    if (event == WEBKIT_LOAD_FINISHED && !app.page_loaded) {
        app.page_loaded = TRUE;
        g_message("first_page_loaded=yes");
    }
    (void)view;
}

static void on_progress(WebKitWebView *view, GParamSpec *spec, gpointer data) {
    (void)spec; (void)data;
    app.progress = webkit_web_view_get_estimated_load_progress(view);
    refresh();
}

static void error_page(const char *uri, const char *title, const char *detail) {
    char *safe_uri = g_markup_escape_text(uri, -1), *safe_detail = g_markup_escape_text(detail, -1);
    char *html = g_strdup_printf(
        "<!doctype html><html lang=pt-BR><meta charset=utf-8><title>%s</title>"
        "<style>body{background:#101725;color:#f3f6fb;font:18px sans-serif;margin:0;padding:40px 32px}"
        "h1{font-size:26px;margin:0 0 12px}p{color:#a9b7cd;margin:0 0 14px;overflow-wrap:anywhere}"
        "a{display:inline-block;margin:10px 10px 0 0;padding:12px 18px;border-radius:10px;background:#ff8a1f;color:#1d0f00;"
        "text-decoration:none;font-weight:600}a+a{background:#2b3a55;color:#f3f6fb}a:focus{outline:3px solid #fff}</style>"
        "<h1>%s</h1><p>%s</p><p>%s</p><a href=\"%s\" autofocus>Tentar de novo</a>",
        title, title, safe_detail, safe_uri, safe_uri);
    webkit_web_view_load_alternate_html(app.view, html, uri, NULL);
    g_free(html);
    g_free(safe_uri);
    g_free(safe_detail);
}

static gboolean on_load_failed(WebKitWebView *view, WebKitLoadEvent event, char *uri, GError *error, gpointer data) {
    (void)view; (void)event; (void)data;
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED) ||
        g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE))
        return TRUE;
    g_message("load_failed domain=%s code=%d", g_quark_to_string(error->domain), error->code);
    error_page(uri, "Não consegui abrir a página",
               "Confira o endereço e a conexão. O R36H precisa de um adaptador Wi-Fi USB para acessar a internet.");
    return TRUE;
}

static gboolean on_tls_failed(WebKitWebView *view, char *uri, GTlsCertificate *certificate,
                              GTlsCertificateFlags errors, gpointer data) {
    (void)view; (void)certificate; (void)data;
    gboolean date = errors & (G_TLS_CERTIFICATE_EXPIRED | G_TLS_CERTIFICATE_NOT_ACTIVATED);
    g_message("tls_failed flags=%u", errors);
    error_page(uri, "Conexão não segura", date
               ? "O certificado parece fora da validade. Quase sempre é a data do console errada: acerte a data e a hora no ROCKNIX."
               : "O certificado deste site não é confiável, então a página não foi aberta.");
    return TRUE;
}

static void on_crash(WebKitWebView *view, WebKitWebProcessTerminationReason reason, gpointer data) {
    (void)data;
    g_message("web_process_ended reason=%d", reason);
    if (!app.page_loaded) { /* The engine itself does not start: an error page would fail as well. */
        app.exit_code = 3;
        gtk_main_quit();
        return;
    }
    const char *uri = webkit_web_view_get_uri(view);
    error_page(uri ? uri : HOME_URI, "A página fechou",
               reason == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT
               ? "Ela precisou de mais memória do que o console tem."
               : "O motor parou nesta página. O navegador continua funcionando.");
}

/* One window only: links that ask for another one open in place. */
static gboolean on_policy(WebKitWebView *view, WebKitPolicyDecision *decision, WebKitPolicyDecisionType type, gpointer data) {
    (void)data;
    if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        WebKitNavigationAction *action =
            webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
        webkit_web_view_load_request(view, webkit_navigation_action_get_request(action));
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }
    if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE &&
        !webkit_response_policy_decision_is_mime_type_supported(WEBKIT_RESPONSE_POLICY_DECISION(decision))) {
        toast("Este tipo de arquivo não abre no navegador");
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }
    return FALSE;
}

static void on_download(WebKitWebContext *context, WebKitDownload *download, gpointer data) {
    (void)context; (void)data;
    webkit_download_cancel(download);
    toast("Downloads não estão disponíveis");
}

static gboolean on_permission(WebKitWebView *view, WebKitPermissionRequest *request, gpointer data) {
    (void)view; (void)data;
    webkit_permission_request_deny(request);
    return TRUE;
}

static gboolean on_context_menu(void) { return TRUE; }

static void on_menu_closed(WebKitOptionMenu *menu, gpointer data) {
    (void)data;
    if (menu == app.menu) g_clear_object(&app.menu);
    refresh();
}

static gboolean on_option_menu(WebKitWebView *view, WebKitOptionMenu *menu, GdkEvent *event, GdkRectangle *area, gpointer data) {
    (void)view; (void)event; (void)area; (void)data;
    close_menu();
    app.menu = g_object_ref(menu);
    app.menu_index = 0;
    for (guint i = 0; i < webkit_option_menu_get_n_items(menu); i++)
        if (webkit_option_menu_item_is_selected(webkit_option_menu_get_item(menu, i))) app.menu_index = i;
    g_signal_connect(menu, "close", G_CALLBACK(on_menu_closed), NULL);
    refresh();
    return TRUE;
}

/* ---------- start ---------- */

/* A console without a keyboard never receives wl_keyboard.enter, so GTK would
 * treat the window as inactive and WebKit would hide the caret and the focus. */
static gboolean activate_window(gpointer data) {
    (void)data;
    if (!gtk_window_is_active(GTK_WINDOW(app.window))) {
        GdkEvent *event = gdk_event_new(GDK_FOCUS_CHANGE);
        event->focus_change.window = g_object_ref(gtk_widget_get_window(app.window));
        event->focus_change.in = TRUE;
        GdkSeat *seat = gdk_display_get_default_seat(gdk_display_get_default());
        gdk_event_set_device(event, gdk_seat_get_keyboard(seat));
        gtk_main_do_event(event);
        gdk_event_free(event);
    }
    return G_SOURCE_REMOVE;
}

/* Bubblewrap needs unprivileged user namespaces. */
static gboolean user_namespaces_work(void) {
    pid_t child = fork();
    if (child == 0) _exit(unshare(CLONE_NEWUSER | CLONE_NEWNS) == 0 ? 0 : 1);
    int status = 1;
    return child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static gboolean on_signal(gpointer data) {
    (void)data;
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

static WebKitWebView *create_view(void) {
    char *data_dir = g_build_filename(g_get_user_data_dir(), "fire4nix", NULL);
    char *cache_dir = g_build_filename(g_get_user_cache_dir(), "fire4nix", NULL);
    char *cookies = g_build_filename(data_dir, "cookies.sqlite", NULL);
    g_mkdir_with_parents(data_dir, 0700);
    WebKitWebsiteDataManager *manager = webkit_website_data_manager_new(
        "base-data-directory", data_dir, "base-cache-directory", cache_dir, NULL);
    WebKitMemoryPressureSettings *memory = webkit_memory_pressure_settings_new();
    webkit_memory_pressure_settings_set_memory_limit(memory, 420);
    WebKitWebContext *context = g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "website-data-manager", manager,
                                             "memory-pressure-settings", memory, NULL);
    gboolean sandbox = user_namespaces_work();
    if (sandbox) {
        webkit_web_context_set_sandbox_enabled(context, TRUE);
        webkit_web_context_add_path_to_sandbox(context, "/usr/share/fire4nix", TRUE);
    }
    g_message("web_sandbox=%s", sandbox ? "on" : "off_no_user_namespaces");
    webkit_web_context_set_cache_model(context, WEBKIT_CACHE_MODEL_DOCUMENT_BROWSER);
    webkit_cookie_manager_set_persistent_storage(webkit_web_context_get_cookie_manager(context), cookies,
                                                 WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
    webkit_cookie_manager_set_accept_policy(webkit_web_context_get_cookie_manager(context),
                                            WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
    g_signal_connect(context, "download-started", G_CALLBACK(on_download), NULL);

    WebKitSettings *settings = webkit_settings_new();
    webkit_settings_set_hardware_acceleration_policy(settings, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
    webkit_settings_set_enable_webgl(settings, FALSE);
    webkit_settings_set_enable_smooth_scrolling(settings, FALSE);
    webkit_settings_set_enable_page_cache(settings, FALSE);
    webkit_settings_set_enable_spatial_navigation(settings, TRUE);
    webkit_settings_set_enable_media_stream(settings, FALSE);
    webkit_settings_set_media_playback_requires_user_gesture(settings, TRUE);
    webkit_settings_set_default_font_size(settings, 17);
    /* Ask for phone layouts: they fit 640 pixels and are far lighter. */
    webkit_settings_set_user_agent(settings,
        "Mozilla/5.0 (Linux; Android 14; R36H) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile Safari/605.1.15");
    /* The focus frame is the cursor of anyone using the D-pad, and many sites hide it. */
    WebKitUserContentManager *content = webkit_user_content_manager_new();
    WebKitUserStyleSheet *style = webkit_user_style_sheet_new(
        "a:focus,button:focus,input:focus,select:focus,textarea:focus,summary:focus,[tabindex]:focus"
        "{outline:3px solid #ff8a1f !important;outline-offset:1px !important}",
        WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
    webkit_user_content_manager_add_style_sheet(content, style);
    webkit_user_style_sheet_unref(style);
    WebKitWebView *view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "web-context", context, "settings", settings,
                                       "user-content-manager", content, NULL);
    g_object_unref(content);
    GdkRGBA background = {.063, .09, .145, 1};
    webkit_web_view_set_background_color(view, &background);
    webkit_memory_pressure_settings_free(memory);
    g_object_unref(settings);
    g_object_unref(manager);
    g_free(data_dir);
    g_free(cache_dir);
    g_free(cookies);
    return view;
}

int main(int argc, char **argv) {
    if (!gtk_init_check(&argc, &argv)) {
        g_printerr("fire4nix: sem acesso ao compositor Wayland\n");
        return 69;
    }
    app.pads = g_ptr_array_new();
    app.address = g_string_new(NULL);
    app.px = 320;
    app.py = 240;
    app.view = create_view();
    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    app.overlay = gtk_overlay_new();
    app.canvas = gtk_drawing_area_new();
    gtk_window_set_title(GTK_WINDOW(app.window), "Fire4Nix");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(app.window), 640, 480);
    gtk_container_add(GTK_CONTAINER(app.window), app.overlay);
    gtk_container_add(GTK_CONTAINER(app.overlay), GTK_WIDGET(app.view));
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.canvas);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(app.overlay), app.canvas, TRUE);

    g_signal_connect(app.canvas, "draw", G_CALLBACK(on_draw), NULL);
    g_signal_connect(app.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.view, "load-changed", G_CALLBACK(on_load), NULL);
    g_signal_connect(app.view, "notify::estimated-load-progress", G_CALLBACK(on_progress), NULL);
    g_signal_connect(app.view, "load-failed", G_CALLBACK(on_load_failed), NULL);
    g_signal_connect(app.view, "load-failed-with-tls-errors", G_CALLBACK(on_tls_failed), NULL);
    g_signal_connect(app.view, "web-process-terminated", G_CALLBACK(on_crash), NULL);
    g_signal_connect(app.view, "decide-policy", G_CALLBACK(on_policy), NULL);
    g_signal_connect(app.view, "permission-request", G_CALLBACK(on_permission), NULL);
    g_signal_connect(app.view, "context-menu", G_CALLBACK(on_context_menu), NULL);
    g_signal_connect(app.view, "show-option-menu", G_CALLBACK(on_option_menu), NULL);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);

    gtk_window_fullscreen(GTK_WINDOW(app.window));
    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(GTK_WIDGET(app.view));
    g_timeout_add(300, activate_window, NULL);
    open_pads();
    char *uri = argc > 1 && *argv[1] ? address_to_uri(argv[1]) : g_strdup(HOME_URI);
    webkit_web_view_load_uri(app.view, uri);
    g_free(uri);
    gtk_main();
    g_message("closed_normally=yes");
    return app.exit_code;
}
