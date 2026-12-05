#include "startup_window.h"
#include "flag_maker_window.h"
#include "workspace.h"
#include "path_utils.h"
#include <glib/gstdio.h>
#include <time.h>

struct _StartupWindow {
    AdwApplicationWindow parent_instance;

    AdwToastOverlay *toast_overlay;
    GtkWidget *flow_box;
    GtkWidget *empty_page;
    GtkWidget *count_label;
    GtkWidget *search_entry;
    gchar *search_query;
};

G_DEFINE_TYPE(StartupWindow, startup_window, ADW_TYPE_APPLICATION_WINDOW)

static StartupWindow *g_startup_window = NULL;

typedef struct {
    char *filepath;
    char *pngpath;
    char *title;
    gint64 mtime;
    StartupWindow *window;
} FlagCardData;

static void flag_card_data_free(FlagCardData *data) {
    if (!data) return;
    g_free(data->filepath);
    g_free(data->pngpath);
    g_free(data->title);
    g_free(data);
}

static void init_startup_css(void) {
    static gboolean css_loaded = FALSE;
    if (css_loaded) return;
    css_loaded = TRUE;

    GtkCssProvider *provider = gtk_css_provider_new();
    const char *css = 
        ".flag-card {\n"
        "  border-radius: 12px;\n"
        "  border: 1px solid alpha(currentColor, 0.12);\n"
        "  background: alpha(currentColor, 0.02);\n"
        "  transition: all 160ms ease-in-out;\n"
        "}\n"
        ".flag-card:hover {\n"
        "  background: alpha(currentColor, 0.07);\n"
        "  border-color: alpha(currentColor, 0.28);\n"
        "  box-shadow: 0 4px 14px alpha(black, 0.14);\n"
        "}\n"
        ".flag-card-preview-box {\n"
        "  background: alpha(currentColor, 0.04);\n"
        "  border-top-left-radius: 11px;\n"
        "  border-top-right-radius: 11px;\n"
        "  padding: 10px;\n"
        "}\n"
        ".flag-card-preview {\n"
        "  border-radius: 6px;\n"
        "  box-shadow: 0 2px 8px alpha(black, 0.16);\n"
        "}\n";
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static char* format_relative_or_date(gint64 mtime) {
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    gint64 diff = now - mtime;
    if (diff < 60) {
        return g_strdup("Modified just now");
    } else if (diff < 3600) {
        int mins = (int)(diff / 60);
        return g_strdup_printf("Modified %d min%s ago", mins, mins == 1 ? "" : "s");
    } else if (diff < 86400) {
        int hours = (int)(diff / 3600);
        return g_strdup_printf("Modified %d hour%s ago", hours, hours == 1 ? "" : "s");
    } else {
        GDateTime *dt = g_date_time_new_from_unix_local(mtime);
        if (dt) {
            gchar *formatted = g_date_time_format(dt, "Modified %b %d, %Y");
            g_date_time_unref(dt);
            if (formatted) return formatted;
        }
        return g_strdup("Modified recently");
    }
}

static gint compare_entries_by_mtime(gconstpointer a, gconstpointer b) {
    const FlagCardData *ea = (const FlagCardData*)a;
    const FlagCardData *eb = (const FlagCardData*)b;
    if (ea->mtime < eb->mtime) return 1;
    if (ea->mtime > eb->mtime) return -1;
    return 0;
}

static void open_flag_in_window(GtkApplication *app, const char *filepath) {
    // Check if window is already open with this filepath
    GList *windows = gtk_application_get_windows(app);
    for (GList *l = windows; l != NULL; l = l->next) {
        if (FLAG_MAKER_IS_WINDOW(l->data)) {
            FlagMakerWindow *fwin = FLAG_MAKER_WINDOW(l->data);
            const char *open_path = flag_maker_window_get_file_path(fwin);
            if (g_strcmp0(open_path, filepath) == 0) {
                gtk_window_present(GTK_WINDOW(fwin));
                return;
            }
        }
    }

    FlagMakerWindow *new_win = flag_maker_window_new_with_file(app, filepath);
    gtk_window_present(GTK_WINDOW(new_win));
}

typedef struct {
    StartupWindow *window;
    char *filepath;
    char *pngpath;
} DeleteContext;

static void on_card_pressed(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)n_press; (void)user_data;
    GtkWidget *card = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    GtkWidget *picked = gtk_widget_pick(card, x, y, GTK_PICK_DEFAULT);
    if (picked && (GTK_IS_BUTTON(picked) || gtk_widget_get_ancestor(picked, GTK_TYPE_BUTTON) != NULL)) {
        gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_DENIED);
    }
}

static void on_card_released(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)n_press;
    FlagCardData *data = (FlagCardData*)user_data;
    GtkWidget *card = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    GtkWidget *picked = gtk_widget_pick(card, x, y, GTK_PICK_DEFAULT);
    if (picked && (GTK_IS_BUTTON(picked) || gtk_widget_get_ancestor(picked, GTK_TYPE_BUTTON) != NULL)) {
        return;
    }
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(data->window));
    open_flag_in_window(app, data->filepath);
}

static void on_delete_dialog_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    DeleteContext *ctx = (DeleteContext*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "delete") == 0) {
        GtkApplication *app = gtk_window_get_application(GTK_WINDOW(ctx->window));

        // If any open window has this file, reset its path to untitled
        GList *windows = gtk_application_get_windows(app);
        for (GList *l = windows; l != NULL; l = l->next) {
            if (FLAG_MAKER_IS_WINDOW(l->data)) {
                FlagMakerWindow *fwin = FLAG_MAKER_WINDOW(l->data);
                const char *open_path = flag_maker_window_get_file_path(fwin);
                if (g_strcmp0(open_path, ctx->filepath) == 0) {
                    flag_maker_window_reset_file_path(fwin);
                }
            }
        }

        g_remove(ctx->filepath);
        g_remove(ctx->pngpath);

        startup_window_refresh(ctx->window);

        adw_toast_overlay_add_toast(ctx->window->toast_overlay,
                                    adw_toast_new("Flag project deleted"));
    }
    g_free(ctx->filepath);
    g_free(ctx->pngpath);
    g_free(ctx);
}

static void on_delete_flag_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagCardData *data = (FlagCardData*)user_data;

    gchar *heading = g_strdup_printf("Delete \"%s\"?", data->title);
    AdwDialog *dlg = adw_alert_dialog_new(heading,
                                          "Are you sure you want to permanently delete this flag project? This cannot be undone.");
    g_free(heading);

    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "delete", "Delete");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "delete", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "cancel");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

    DeleteContext *ctx = g_new0(DeleteContext, 1);
    ctx->window = data->window;
    ctx->filepath = g_strdup(data->filepath);
    ctx->pngpath = g_strdup(data->pngpath);

    adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(data->window), NULL, on_delete_dialog_response, ctx);
}

void startup_window_refresh(StartupWindow *self) {
    if (!self || !self->flow_box) return;

    // Clear flow box
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->flow_box)) != NULL) {
        gtk_flow_box_remove(GTK_FLOW_BOX(self->flow_box), child);
    }

    gchar *saved_flags_dir = path_get_saved_flags_dir();

    GError *err = NULL;
    GDir *dir = g_dir_open(saved_flags_dir, 0, &err);
    if (!dir) {
        if (err) g_error_free(err);
        g_free(saved_flags_dir);
        gtk_widget_set_visible(self->empty_page, TRUE);
        gtk_widget_set_visible(self->flow_box, FALSE);
        gtk_label_set_text(GTK_LABEL(self->count_label), "0 saved flags");
        return;
    }

    GList *entries = NULL;
    const char *fname = NULL;
    while ((fname = g_dir_read_name(dir)) != NULL) {
        if (!g_str_has_suffix(fname, ".flag") && !g_str_has_suffix(fname, ".json")) {
            continue;
        }

        gchar *full_path = g_build_filename(saved_flags_dir, fname, NULL);
        GStatBuf st_flag;
        if (g_stat(full_path, &st_flag) != 0) {
            g_free(full_path);
            continue;
        }

        gchar *stem = g_strdup(fname);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        gchar *png_fname = g_strdup_printf("%s.png", stem);
        gchar *png_path = g_build_filename(saved_flags_dir, png_fname, NULL);
        g_free(png_fname);

        // Check if thumbnail preview exists or needs regeneration
        GStatBuf st_png;
        gboolean need_render = FALSE;
        if (g_stat(png_path, &st_png) != 0) {
            need_render = TRUE;
        } else if (st_flag.st_mtime > st_png.st_mtime) {
            need_render = TRUE;
        }

        if (need_render) {
            workspace_render_flag_file_preview(full_path, png_path, 320, 192);
        }

        FlagCardData *data = g_new0(FlagCardData, 1);
        data->filepath = full_path;
        data->pngpath = png_path;
        data->title = stem;
        data->mtime = st_flag.st_mtime;
        data->window = self;

        entries = g_list_prepend(entries, data);
    }
    g_dir_close(dir);
    g_free(saved_flags_dir);

    entries = g_list_sort(entries, compare_entries_by_mtime);
    guint count = g_list_length(entries);

    if (count == 0) {
        gtk_widget_set_visible(self->empty_page, TRUE);
        gtk_widget_set_visible(self->flow_box, FALSE);
        gtk_label_set_text(GTK_LABEL(self->count_label), "0 saved flags");
        return;
    }

    gtk_widget_set_visible(self->empty_page, FALSE);
    gtk_widget_set_visible(self->flow_box, TRUE);

    gchar *count_str = g_strdup_printf("%u saved flag%s", count, count == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(self->count_label), count_str);
    g_free(count_str);

    for (GList *l = entries; l != NULL; l = l->next) {
        FlagCardData *data = (FlagCardData*)l->data;

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(card, "card");
        gtk_widget_add_css_class(card, "flag-card");
        gtk_widget_set_cursor_from_name(card, "pointer");
        gtk_widget_set_size_request(card, 240, -1);

        // Preview box
        GtkWidget *prev_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(prev_box, "flag-card-preview-box");
        gtk_widget_set_halign(prev_box, GTK_ALIGN_FILL);

        GtkWidget *picture = gtk_picture_new_for_filename(data->pngpath);
        gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);
        gtk_widget_set_size_request(picture, 220, 132);
        gtk_widget_add_css_class(picture, "flag-card-preview");
        gtk_box_append(GTK_BOX(prev_box), picture);
        gtk_box_append(GTK_BOX(card), prev_box);

        GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
        gtk_box_append(GTK_BOX(card), sep);

        // Details bar
        GtkWidget *details_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_margin_start(details_box, 12);
        gtk_widget_set_margin_end(details_box, 8);
        gtk_widget_set_margin_top(details_box, 8);
        gtk_widget_set_margin_bottom(details_box, 8);

        GtkWidget *text_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_hexpand(text_box, TRUE);

        GtkWidget *title_lbl = gtk_label_new(data->title);
        gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0);
        gtk_label_set_ellipsize(GTK_LABEL(title_lbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(title_lbl, "heading");
        gtk_box_append(GTK_BOX(text_box), title_lbl);

        char *date_str = format_relative_or_date(data->mtime);
        GtkWidget *date_lbl = gtk_label_new(date_str);
        g_free(date_str);
        gtk_label_set_xalign(GTK_LABEL(date_lbl), 0.0);
        gtk_widget_add_css_class(date_lbl, "dim-label");
        gtk_box_append(GTK_BOX(text_box), date_lbl);

        gtk_box_append(GTK_BOX(details_box), text_box);

        // Delete button
        GtkWidget *del_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_add_css_class(del_btn, "flat");
        gtk_widget_add_css_class(del_btn, "destructive-action");
        gtk_widget_set_cursor_from_name(del_btn, "pointer");
        gtk_widget_set_tooltip_text(del_btn, "Delete Flag");
        g_signal_connect(del_btn, "clicked", G_CALLBACK(on_delete_flag_clicked), data);
        gtk_box_append(GTK_BOX(details_box), del_btn);

        gtk_box_append(GTK_BOX(card), details_box);

        // Click gesture on card to open project
        GtkGesture *click = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
        g_signal_connect(click, "pressed", G_CALLBACK(on_card_pressed), data);
        g_signal_connect(click, "released", G_CALLBACK(on_card_released), data);
        gtk_widget_add_controller(card, GTK_EVENT_CONTROLLER(click));

        g_object_set_data_full(G_OBJECT(card), "flag-card-data", data, (GDestroyNotify)flag_card_data_free);

        gtk_flow_box_insert(GTK_FLOW_BOX(self->flow_box), card, -1);
    }

    g_list_free(entries);
}

static void on_new_flag_action(GtkButton *btn, gpointer user_data) {
    (void)btn;
    StartupWindow *self = (StartupWindow*)user_data;
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    FlagMakerWindow *win = flag_maker_window_new(app);
    gtk_window_present(GTK_WINDOW(win));
}

static void on_random_flag_action(GtkButton *btn, gpointer user_data) {
    (void)btn;
    StartupWindow *self = (StartupWindow*)user_data;
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    FlagMakerWindow *win = flag_maker_window_new_random(app);
    gtk_window_present(GTK_WINDOW(win));
}

static gboolean on_flow_box_filter(GtkFlowBoxChild *child, gpointer user_data) {
    StartupWindow *self = (StartupWindow*)user_data;
    if (!self->search_query || !*self->search_query) return TRUE;

    GtkWidget *card = gtk_flow_box_child_get_child(child);
    if (!card) return TRUE;
    FlagCardData *data = (FlagCardData*)g_object_get_data(G_OBJECT(card), "flag-card-data");
    if (!data || !data->title) return TRUE;

    gchar *title_lower = g_ascii_strdown(data->title, -1);
    gboolean match = (strstr(title_lower, self->search_query) != NULL);
    g_free(title_lower);
    return match;
}

static void on_hub_search_changed(GtkSearchEntry *entry, gpointer user_data) {
    StartupWindow *self = (StartupWindow*)user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
    g_free(self->search_query);
    if (text && *text) {
        self->search_query = g_ascii_strdown(text, -1);
        g_strstrip(self->search_query);
    } else {
        self->search_query = NULL;
    }
    if (self->flow_box) {
        gtk_flow_box_invalidate_filter(GTK_FLOW_BOX(self->flow_box));
    }
}

static GtkWidget* make_icon_label_button(const char *icon_name, const char *label) {
    GtkWidget *btn = gtk_button_new();
    AdwButtonContent *content = ADW_BUTTON_CONTENT(adw_button_content_new());
    adw_button_content_set_icon_name(content, icon_name);
    adw_button_content_set_label(content, label);
    gtk_button_set_child(GTK_BUTTON(btn), GTK_WIDGET(content));
    return btn;
}

static void on_open_file_dialog_finish(GObject *source, GAsyncResult *res, gpointer user_data) {
    StartupWindow *self = (StartupWindow*)user_data;
    GError *error = NULL;
    GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), res, &error);
    if (!file) {
        if (error) g_error_free(error);
        return;
    }

    char *path = g_file_get_path(file);
    g_object_unref(file);
    if (!path) return;

    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    open_flag_in_window(app, path);
    g_free(path);
}

static void on_open_file_action(GtkButton *btn, gpointer user_data) {
    (void)btn;
    StartupWindow *self = (StartupWindow*)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Open Flag Project");

    GtkFileFilter *filter_flag = gtk_file_filter_new();
    gtk_file_filter_set_name(filter_flag, "Flag Projects (*.flag, *.json)");
    gtk_file_filter_add_pattern(filter_flag, "*.flag");
    gtk_file_filter_add_pattern(filter_flag, "*.json");

    GtkFileFilter *filter_all = gtk_file_filter_new();
    gtk_file_filter_set_name(filter_all, "All Files (*.*)");
    gtk_file_filter_add_pattern(filter_all, "*");

    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter_flag);
    g_list_store_append(filters, filter_all);
    g_object_unref(filter_flag);
    g_object_unref(filter_all);

    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    gtk_file_dialog_set_default_filter(dialog, filter_flag);
    g_object_unref(filters);

    gtk_file_dialog_open(dialog, GTK_WINDOW(self), NULL, on_open_file_dialog_finish, self);
    g_object_unref(dialog);
}

static void on_refresh_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    StartupWindow *self = (StartupWindow*)user_data;
    startup_window_refresh(self);
}

static void startup_window_init(StartupWindow *self) {
    g_startup_window = self;
    init_startup_css();

    gtk_window_set_default_size(GTK_WINDOW(self), 880, 640);
    gtk_window_set_title(GTK_WINDOW(self), "Vexi");

    self->toast_overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(self), GTK_WIDGET(self->toast_overlay));

    AdwToolbarView *toolbar_view = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    adw_toast_overlay_set_child(self->toast_overlay, GTK_WIDGET(toolbar_view));

    // Header Bar
    AdwHeaderBar *header_bar = ADW_HEADER_BAR(adw_header_bar_new());
    AdwWindowTitle *title_widget = ADW_WINDOW_TITLE(adw_window_title_new("Vexi", "Project Hub"));
    adw_header_bar_set_title_widget(header_bar, GTK_WIDGET(title_widget));

    GtkWidget *header_new_btn = make_icon_label_button("list-add-symbolic", "New Flag");
    gtk_widget_add_css_class(header_new_btn, "suggested-action");
    g_signal_connect(header_new_btn, "clicked", G_CALLBACK(on_new_flag_action), self);
    adw_header_bar_pack_end(header_bar, header_new_btn);

    adw_toolbar_view_add_top_bar(toolbar_view, GTK_WIDGET(header_bar));

    // Scrolled Content
    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    adw_toolbar_view_set_content(toolbar_view, scrolled);

    AdwClamp *clamp = ADW_CLAMP(adw_clamp_new());
    adw_clamp_set_maximum_size(clamp, 860);
    adw_clamp_set_tightening_threshold(clamp, 640);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), GTK_WIDGET(clamp));

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 24);
    gtk_widget_set_margin_start(main_box, 24);
    gtk_widget_set_margin_end(main_box, 24);
    gtk_widget_set_margin_top(main_box, 28);
    gtk_widget_set_margin_bottom(main_box, 36);
    adw_clamp_set_child(clamp, main_box);

    // Hero Header Section
    GtkWidget *hero_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_halign(hero_box, GTK_ALIGN_CENTER);

    GtkWidget *app_icon = NULL;
    gchar *logo_path = path_get_asset_path("logo.png");
    if (logo_path && g_file_test(logo_path, G_FILE_TEST_EXISTS)) {
        app_icon = gtk_picture_new_for_filename(logo_path);
        gtk_widget_set_size_request(app_icon, 72, 72);
    } else {
        app_icon = gtk_image_new_from_icon_name("flag-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(app_icon), 64);
    }
    g_free(logo_path);
    gtk_widget_set_halign(app_icon, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hero_box), app_icon);

    GtkWidget *hero_title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hero_title), "<span size=\"x-large\" weight=\"bold\">Vexi</span>");
    gtk_box_append(GTK_BOX(hero_box), hero_title);

    GtkWidget *hero_sub = gtk_label_new("Design, customize, and export flags");
    gtk_widget_add_css_class(hero_sub, "dim-label");
    gtk_box_append(GTK_BOX(hero_box), hero_sub);

    // Hero Action Buttons
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(btn_box, 8);

    GtkWidget *hero_new_btn = make_icon_label_button("list-add-symbolic", "New Flag");
    gtk_widget_add_css_class(hero_new_btn, "suggested-action");
    gtk_widget_add_css_class(hero_new_btn, "pill");
    g_signal_connect(hero_new_btn, "clicked", G_CALLBACK(on_new_flag_action), self);
    gtk_box_append(GTK_BOX(btn_box), hero_new_btn);

    GtkWidget *hero_rand_btn = make_icon_label_button("media-playlist-shuffle-symbolic", "Random Flag");
    gtk_widget_add_css_class(hero_rand_btn, "pill");
    gtk_widget_set_tooltip_text(hero_rand_btn, "Generate a random classic flag design");
    g_signal_connect(hero_rand_btn, "clicked", G_CALLBACK(on_random_flag_action), self);
    gtk_box_append(GTK_BOX(btn_box), hero_rand_btn);

    GtkWidget *hero_open_btn = make_icon_label_button("document-open-symbolic", "Open File...");
    gtk_widget_add_css_class(hero_open_btn, "pill");
    g_signal_connect(hero_open_btn, "clicked", G_CALLBACK(on_open_file_action), self);
    gtk_box_append(GTK_BOX(btn_box), hero_open_btn);

    gtk_box_append(GTK_BOX(hero_box), btn_box);
    gtk_box_append(GTK_BOX(main_box), hero_box);

    // Section Header: Saved Flags
    GtkWidget *sec_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(sec_box, 8);

    GtkWidget *sec_title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(sec_title), "<span weight=\"bold\" size=\"large\">Saved Flags</span>");
    gtk_widget_set_hexpand(sec_title, FALSE);
    gtk_box_append(GTK_BOX(sec_box), sec_title);

    self->count_label = gtk_label_new("0 saved flags");
    gtk_widget_add_css_class(self->count_label, "dim-label");
    gtk_widget_set_hexpand(self->count_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(self->count_label), 0.0);
    gtk_box_append(GTK_BOX(sec_box), self->count_label);

    self->search_entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(self->search_entry), "Filter saved flags...");
    gtk_widget_set_size_request(self->search_entry, 200, -1);
    g_signal_connect(self->search_entry, "search-changed", G_CALLBACK(on_hub_search_changed), self);
    gtk_box_append(GTK_BOX(sec_box), self->search_entry);

    GtkWidget *refresh_btn = gtk_button_new_from_icon_name("view-refresh-symbolic");
    gtk_widget_add_css_class(refresh_btn, "flat");
    gtk_widget_set_tooltip_text(refresh_btn, "Refresh saved flags");
    g_signal_connect(refresh_btn, "clicked", G_CALLBACK(on_refresh_clicked), self);
    gtk_box_append(GTK_BOX(sec_box), refresh_btn);

    gtk_box_append(GTK_BOX(main_box), sec_box);

    // Grid of saved flags
    self->flow_box = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(self->flow_box), GTK_SELECTION_NONE);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(self->flow_box), FALSE);
    gtk_flow_box_set_filter_func(GTK_FLOW_BOX(self->flow_box), on_flow_box_filter, self, NULL);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(self->flow_box), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(self->flow_box), 3);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(self->flow_box), 18);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(self->flow_box), 18);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(self->flow_box), TRUE);
    gtk_box_append(GTK_BOX(main_box), self->flow_box);

    // Empty state page
    self->empty_page = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(self->empty_page), "document-new-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(self->empty_page), "No Saved Flags Yet");
    adw_status_page_set_description(ADW_STATUS_PAGE(self->empty_page),
                                    "Create a new flag or save your work to access it here with visual previews.");
    gtk_widget_set_visible(self->empty_page, FALSE);
    gtk_box_append(GTK_BOX(main_box), self->empty_page);

    startup_window_refresh(self);
}

static void startup_window_dispose(GObject *object) {
    StartupWindow *self = STARTUP_WINDOW(object);
    if (g_startup_window == self) {
        g_startup_window = NULL;
    }
    g_free(self->search_query);
    self->search_query = NULL;
    G_OBJECT_CLASS(startup_window_parent_class)->dispose(object);
}

static void startup_window_class_init(StartupWindowClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = startup_window_dispose;
}

StartupWindow* startup_window_new(GtkApplication *app) {
    return g_object_new(STARTUP_TYPE_WINDOW, "application", app, NULL);
}

StartupWindow* startup_window_get_instance(void) {
    return g_startup_window;
}

void startup_window_present_hub(GtkApplication *app) {
    if (g_startup_window) {
        startup_window_refresh(g_startup_window);
        gtk_window_present(GTK_WINDOW(g_startup_window));
    } else {
        StartupWindow *win = startup_window_new(app);
        gtk_window_present(GTK_WINDOW(win));
    }
}
