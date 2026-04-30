#include <pebble.h>

// AppMessage keys — must match package.json appKeys
#define KEY_STATUS        0
#define KEY_PROGRESS      1
#define KEY_NOZZLE_TEMP   2
#define KEY_NOZZLE_TARGET 3
#define KEY_BED_TEMP      4
#define KEY_BED_TARGET    5
#define KEY_COMMAND       6
#define KEY_JOB_NAME      7
#define KEY_ERROR         8

// Commands sent to phone
#define CMD_PAUSE   0
#define CMD_RESUME  1
#define CMD_STOP    2
#define CMD_REFRESH 3

// ── State ─────────────────────────────────────────────────────────────────────
static char s_status_buf[32]   = "Connecting...";
static char s_job_buf[64]      = "No job";
static char s_nozzle_buf[24]   = "Nozzle: --/--\xC2\xB0";
static char s_bed_buf[24]      = "Bed:    --/--\xC2\xB0";
static char s_error_buf[64]    = "";
static int  s_progress         = 0;
static bool s_is_paused        = false;

// ── Layers ────────────────────────────────────────────────────────────────────
static Window          *s_main_window;
static Window          *s_ctrl_window;
static TextLayer       *s_title_layer;
static TextLayer       *s_status_layer;
static TextLayer       *s_job_layer;
static Layer           *s_bar_layer;
static TextLayer       *s_nozzle_layer;
static TextLayer       *s_bed_layer;
static TextLayer       *s_error_layer;
static SimpleMenuLayer *s_menu_layer;

// ── Progress bar ──────────────────────────────────────────────────────────────
static void bar_update_proc(Layer *layer, GContext *ctx) {
    GRect b = layer_get_bounds(layer);

    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite));
    graphics_fill_rect(ctx, b, 0, GCornerNone);

    if (s_progress > 0) {
        GRect fill = GRect(0, 0, b.size.w * s_progress / 100, b.size.h);
        graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorGreen, GColorBlack));
        graphics_fill_rect(ctx, fill, 0, GCornerNone);
    }

    graphics_context_set_stroke_color(ctx, GColorBlack);
    graphics_draw_rect(ctx, b);

    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", s_progress);
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, pct,
        fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
        b, GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

// ── Commands ──────────────────────────────────────────────────────────────────
static void send_command(int cmd) {
    DictionaryIterator *iter;
    if (app_message_outbox_begin(&iter) != APP_MSG_OK) return;
    dict_write_int(iter, KEY_COMMAND, &cmd, sizeof(int), true);
    app_message_outbox_send();
}

// ── Control window ────────────────────────────────────────────────────────────
static SimpleMenuSection s_menu_section;
static SimpleMenuItem    s_menu_items[3];

static void cb_pause_resume(int index, void *ctx) {
    send_command(s_is_paused ? CMD_RESUME : CMD_PAUSE);
    window_stack_pop(true);
}
static void cb_stop(int index, void *ctx) {
    send_command(CMD_STOP);
    window_stack_pop(true);
}
static void cb_refresh(int index, void *ctx) {
    send_command(CMD_REFRESH);
    window_stack_pop(true);
}

static void ctrl_window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect  b    = layer_get_bounds(root);

    s_menu_items[0] = (SimpleMenuItem){ .title = s_is_paused ? "Resume" : "Pause", .callback = cb_pause_resume };
    s_menu_items[1] = (SimpleMenuItem){ .title = "Stop Job",  .callback = cb_stop    };
    s_menu_items[2] = (SimpleMenuItem){ .title = "Refresh",   .callback = cb_refresh };

    s_menu_section = (SimpleMenuSection){
        .title    = "Controls",
        .items    = s_menu_items,
        .num_items = 3
    };

    s_menu_layer = simple_menu_layer_create(b, window, &s_menu_section, 1, NULL);
    layer_add_child(root, simple_menu_layer_get_layer(s_menu_layer));
}

static void ctrl_window_unload(Window *window) {
    simple_menu_layer_destroy(s_menu_layer);
}

// ── Main window ───────────────────────────────────────────────────────────────
static void select_click(ClickRecognizerRef r, void *ctx) {
    window_stack_push(s_ctrl_window, true);
}

static void click_config_provider(void *ctx) {
    window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
}

static void main_window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect  b    = layer_get_bounds(root);
    int16_t w   = b.size.w;
    int y = 2;

    // Title bar
    s_title_layer = text_layer_create(GRect(0, y, w, 20));
    text_layer_set_text(s_title_layer, "SNAPMAKER U1");
    text_layer_set_font(s_title_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD));
    text_layer_set_text_alignment(s_title_layer, GTextAlignmentCenter);
    text_layer_set_background_color(s_title_layer, GColorBlack);
    text_layer_set_text_color(s_title_layer, GColorWhite);
    layer_add_child(root, text_layer_get_layer(s_title_layer));
    y += 22;

    // Status
    s_status_layer = text_layer_create(GRect(2, y, w - 4, 18));
    text_layer_set_text(s_status_layer, s_status_buf);
    text_layer_set_font(s_status_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD));
    layer_add_child(root, text_layer_get_layer(s_status_layer));
    y += 18;

    // Job name
    s_job_layer = text_layer_create(GRect(2, y, w - 4, 28));
    text_layer_set_text(s_job_layer, s_job_buf);
    text_layer_set_font(s_job_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_overflow_mode(s_job_layer, GTextOverflowModeTrailingEllipsis);
    layer_add_child(root, text_layer_get_layer(s_job_layer));
    y += 28;

    // Progress bar
    s_bar_layer = layer_create(GRect(4, y, w - 8, 20));
    layer_set_update_proc(s_bar_layer, bar_update_proc);
    layer_add_child(root, s_bar_layer);
    y += 24;

    // Nozzle temp
    s_nozzle_layer = text_layer_create(GRect(2, y, w - 4, 18));
    text_layer_set_text(s_nozzle_layer, s_nozzle_buf);
    text_layer_set_font(s_nozzle_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    layer_add_child(root, text_layer_get_layer(s_nozzle_layer));
    y += 18;

    // Bed temp
    s_bed_layer = text_layer_create(GRect(2, y, w - 4, 18));
    text_layer_set_text(s_bed_layer, s_bed_buf);
    text_layer_set_font(s_bed_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    layer_add_child(root, text_layer_get_layer(s_bed_layer));
    y += 20;

    // Error line
    s_error_layer = text_layer_create(GRect(2, y, w - 4, 28));
    text_layer_set_text(s_error_layer, "");
    text_layer_set_font(s_error_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_text_color(s_error_layer, PBL_IF_COLOR_ELSE(GColorRed, GColorBlack));
    text_layer_set_overflow_mode(s_error_layer, GTextOverflowModeTrailingEllipsis);
    layer_add_child(root, text_layer_get_layer(s_error_layer));

    // Hint
    window_set_click_config_provider(window, click_config_provider);
}

static void main_window_unload(Window *window) {
    text_layer_destroy(s_title_layer);
    text_layer_destroy(s_status_layer);
    text_layer_destroy(s_job_layer);
    layer_destroy(s_bar_layer);
    text_layer_destroy(s_nozzle_layer);
    text_layer_destroy(s_bed_layer);
    text_layer_destroy(s_error_layer);
}

// ── AppMessage callbacks ───────────────────────────────────────────────────────
static void inbox_received(DictionaryIterator *it, void *ctx) {
    Tuple *status_t  = dict_find(it, KEY_STATUS);
    Tuple *prog_t    = dict_find(it, KEY_PROGRESS);
    Tuple *noz_t     = dict_find(it, KEY_NOZZLE_TEMP);
    Tuple *noz_tgt_t = dict_find(it, KEY_NOZZLE_TARGET);
    Tuple *bed_t     = dict_find(it, KEY_BED_TEMP);
    Tuple *bed_tgt_t = dict_find(it, KEY_BED_TARGET);
    Tuple *job_t     = dict_find(it, KEY_JOB_NAME);
    Tuple *err_t     = dict_find(it, KEY_ERROR);

    if (err_t) {
        snprintf(s_error_buf, sizeof(s_error_buf), "Err: %s", err_t->value->cstring);
        text_layer_set_text(s_error_layer, s_error_buf);
    } else {
        s_error_buf[0] = '\0';
        text_layer_set_text(s_error_layer, "");
    }

    if (status_t) {
        snprintf(s_status_buf, sizeof(s_status_buf), "%s", status_t->value->cstring);
        text_layer_set_text(s_status_layer, s_status_buf);
        s_is_paused = (strcmp(status_t->value->cstring, "PAUSED") == 0);
    }

    if (prog_t) {
        s_progress = (int)prog_t->value->int32;
        layer_mark_dirty(s_bar_layer);
    }

    if (noz_t && noz_tgt_t) {
        snprintf(s_nozzle_buf, sizeof(s_nozzle_buf),
                 "Nozzle:%3d/%d\xC2\xB0",
                 (int)noz_t->value->int32, (int)noz_tgt_t->value->int32);
        text_layer_set_text(s_nozzle_layer, s_nozzle_buf);
    }

    if (bed_t && bed_tgt_t) {
        snprintf(s_bed_buf, sizeof(s_bed_buf),
                 "Bed:   %3d/%d\xC2\xB0",
                 (int)bed_t->value->int32, (int)bed_tgt_t->value->int32);
        text_layer_set_text(s_bed_layer, s_bed_buf);
    }

    if (job_t) {
        snprintf(s_job_buf, sizeof(s_job_buf), "%s", job_t->value->cstring);
        text_layer_set_text(s_job_layer, s_job_buf);
    }
}

static void inbox_dropped(AppMessageResult reason, void *ctx) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Inbox drop: %d", (int)reason);
}

static void outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *ctx) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Outbox fail: %d", (int)reason);
}

// ── App lifecycle ─────────────────────────────────────────────────────────────
static void init(void) {
    s_main_window = window_create();
    window_set_window_handlers(s_main_window, (WindowHandlers){
        .load   = main_window_load,
        .unload = main_window_unload
    });
    window_stack_push(s_main_window, true);

    s_ctrl_window = window_create();
    window_set_window_handlers(s_ctrl_window, (WindowHandlers){
        .load   = ctrl_window_load,
        .unload = ctrl_window_unload
    });

    app_message_register_inbox_received(inbox_received);
    app_message_register_inbox_dropped(inbox_dropped);
    app_message_register_outbox_failed(outbox_failed);
    app_message_open(512, 256);
}

static void deinit(void) {
    window_destroy(s_main_window);
    window_destroy(s_ctrl_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
}
