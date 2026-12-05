#include "flag_maker_window.h"
#include "startup_window.h"
#include "flag_generator.h"
#include "color_utils.h"
#include "cJSON.h"
#include "path_utils.h"
#include <glib/gstdio.h>
#include <math.h>
#include <string.h>

#define MAX_UNDO_HISTORY 50

struct _FlagMakerWindow {
    AdwApplicationWindow parent_instance;

    AdwToastOverlay *toast_overlay;
    Workspace *workspace;
    SvgViewer *svg_viewer;
    AdwOverlaySplitView *split_view;
    AdwWindowTitle *title_widget;

    GtkWidget *undo_btn;
    GtkWidget *redo_btn;

    char *current_file_path;
    char *flag_name;

    GtkWidget *ratio_x_row;
    GtkWidget *ratio_y_row;
    SquareColorButton *base_color_btn;

    FlagOrientation orientation;
    GtkWidget *ori_horizontal;
    GtkWidget *ori_vertical;
    GtkWidget *ori_diagonal_t;
    GtkWidget *ori_diagonal_b;

    GtkWidget *stripes_flowbox;
    GList *stripes; // List of StripeItem*

    GtkWidget *objects_listbox;
    GList *objects; // List of RenderObject*
    RenderObject *selected_object;

    // Undo / Redo & Dirty State
    GList *undo_stack;     // List of gchar* JSON snapshots (head = most recent)
    GList *redo_stack;     // List of gchar* JSON snapshots (head = most recent)
    gchar *last_snapshot;  // Current committed state JSON
    guint debounce_timer_id;
    guint scroll_idle_id;
    guint scroll_settle_id;
    gboolean is_restoring_state;
    gboolean is_dirty;
    gboolean force_close;
    gboolean close_after_save;
};

typedef struct {
    GtkWidget *box;
    SquareColorButton *btn;
    GdkRGBA rgba;
    FlagMakerWindow *window;
} StripeItem;

G_DEFINE_TYPE(FlagMakerWindow, flag_maker_window, ADW_TYPE_APPLICATION_WINDOW)

static void update_flag(FlagMakerWindow *win);
static void on_remove_object(ObjectRow *row, gpointer user_data);
static void on_update_object(ObjectRow *row, gpointer user_data);
static void on_focus_object(RenderObject *obj, gpointer user_data);
static void on_move_object(ObjectRow *row, int direction, gpointer user_data);
static void on_duplicate_object(ObjectRow *row, gpointer user_data);
static void on_save_clicked(gpointer btn, gpointer user_data);
static void on_save_as_clicked(GtkButton *btn, gpointer user_data);
void flag_maker_window_update_title(FlagMakerWindow *win);

/* =========================================================================
 * State Serialization, Undo / Redo & Dirty State
 * ========================================================================= */

static gchar* serialize_current_state(FlagMakerWindow *win) {
    const char *x_str = gtk_editable_get_text(GTK_EDITABLE(win->ratio_x_row));
    const char *y_str = gtk_editable_get_text(GTK_EDITABLE(win->ratio_y_row));
    double rx = (x_str && *x_str) ? fmax(0.01, g_strtod(x_str, NULL)) : 2.0;
    double ry = (y_str && *y_str) ? fmax(0.01, g_strtod(y_str, NULL)) : 1.0;

    GdkRGBA base_col;
    square_color_button_get_rgba(win->base_color_btn, &base_col);

    GList *stripe_colors = NULL;
    for (GList *l = win->stripes; l != NULL; l = l->next) {
        StripeItem *it = (StripeItem*)l->data;
        stripe_colors = g_list_prepend(stripe_colors, &it->rgba);
    }
    stripe_colors = g_list_reverse(stripe_colors);

    char *raw = flag_project_to_json_string(rx, ry, &base_col, win->orientation, stripe_colors, win->objects);
    g_list_free(stripe_colors);

    gchar *copy = raw ? g_strdup(raw) : NULL;
    if (raw) cJSON_free(raw);
    return copy;
}

static void update_undo_redo_buttons(FlagMakerWindow *win) {
    if (win->undo_btn) {
        gtk_widget_set_sensitive(win->undo_btn, win->undo_stack != NULL);
    }
    if (win->redo_btn) {
        gtk_widget_set_sensitive(win->redo_btn, win->redo_stack != NULL);
    }
}

static void clear_undo_redo_history(FlagMakerWindow *win) {
    if (win->debounce_timer_id > 0) {
        g_source_remove(win->debounce_timer_id);
        win->debounce_timer_id = 0;
    }
    g_list_free_full(win->undo_stack, g_free);
    win->undo_stack = NULL;
    g_list_free_full(win->redo_stack, g_free);
    win->redo_stack = NULL;
    g_free(win->last_snapshot);
    win->last_snapshot = serialize_current_state(win);
    update_undo_redo_buttons(win);
}

static void record_undo_snapshot(FlagMakerWindow *win) {
    if (!win || win->is_restoring_state) return;

    if (win->debounce_timer_id > 0) {
        g_source_remove(win->debounce_timer_id);
        win->debounce_timer_id = 0;
    }

    gchar *curr = serialize_current_state(win);
    if (!curr) return;

    if (win->last_snapshot && g_strcmp0(win->last_snapshot, curr) == 0) {
        g_free(curr);
        return;
    }

    if (win->last_snapshot) {
        win->undo_stack = g_list_prepend(win->undo_stack, win->last_snapshot);
        // Trim stack to MAX_UNDO_HISTORY
        if (g_list_length(win->undo_stack) > MAX_UNDO_HISTORY) {
            GList *last = g_list_last(win->undo_stack);
            if (last) {
                g_free(last->data);
                win->undo_stack = g_list_delete_link(win->undo_stack, last);
            }
        }
    }

    win->last_snapshot = curr;

    // Any new edit clears redo stack
    if (win->redo_stack) {
        g_list_free_full(win->redo_stack, g_free);
        win->redo_stack = NULL;
    }

    if (!win->is_dirty) {
        win->is_dirty = TRUE;
        flag_maker_window_update_title(win);
    }
    update_undo_redo_buttons(win);
}

static gboolean on_debounce_snapshot_timeout(gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    win->debounce_timer_id = 0;
    record_undo_snapshot(win);
    return G_SOURCE_REMOVE;
}

static void schedule_debounced_snapshot(FlagMakerWindow *win) {
    if (!win || win->is_restoring_state) return;
    if (win->debounce_timer_id > 0) {
        g_source_remove(win->debounce_timer_id);
    }
    win->debounce_timer_id = g_timeout_add(350, on_debounce_snapshot_timeout, win);
    if (!win->is_dirty) {
        win->is_dirty = TRUE;
        flag_maker_window_update_title(win);
    }
}

static void update_move_button_sensitivity(FlagMakerWindow *win) {
    guint num = g_list_length(win->objects);
    guint idx = 0;
    for (GList *l = win->objects; l != NULL; l = l->next, idx++) {
        RenderObject *obj = (RenderObject*)l->data;
        if (obj->row_widget) {
            object_row_set_move_sensitivity((ObjectRow*)obj->row_widget,
                                           (idx > 0 && num > 1),
                                           (idx < num - 1 && num > 1));
        }
    }
}

static void update_flag(FlagMakerWindow *win) {
    const char *x_str = gtk_editable_get_text(GTK_EDITABLE(win->ratio_x_row));
    const char *y_str = gtk_editable_get_text(GTK_EDITABLE(win->ratio_y_row));
    double rx = (x_str && *x_str) ? fmax(0.01, g_strtod(x_str, NULL)) : 2.0;
    double ry = (y_str && *y_str) ? fmax(0.01, g_strtod(y_str, NULL)) : 1.0;

    double w = (ry > rx) ? 1000.0 : 1000.0 * (rx / ry);
    double h = (rx > ry) ? 1000.0 : 1000.0 * (ry / rx);

    GdkRGBA base_rgba;
    square_color_button_get_rgba(win->base_color_btn, &base_rgba);

    GList *stripe_colors = NULL;
    for (GList *l = win->stripes; l != NULL; l = l->next) {
        StripeItem *item = (StripeItem*)l->data;
        stripe_colors = g_list_prepend(stripe_colors, &item->rgba);
    }
    stripe_colors = g_list_reverse(stripe_colors);

    workspace_set_properties(win->workspace, w, h, &base_rgba, stripe_colors, win->objects, win->orientation);
    g_list_free(stripe_colors);
}

static void on_ratio_changed(FlagMakerWindow *win) {
    if (win->is_restoring_state) return;
    update_flag(win);
    schedule_debounced_snapshot(win);
}

static void on_workspace_moved(double x_amount, double y_amount, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    if (!win->selected_object || !win->selected_object->row_widget) return;

    double x_per = (x_amount / win->workspace->flag_width) * 100.0;
    double y_per = (y_amount / win->workspace->flag_height) * 100.0;

    win->selected_object->x_perc += x_per;
    win->selected_object->y_perc += y_per;

    object_row_sync_from_object((ObjectRow*)win->selected_object->row_widget);
    gtk_widget_queue_draw(workspace_get_widget(win->workspace));
}

static void init_editor_css(void) {
    static gboolean css_loaded = FALSE;
    if (css_loaded) return;
    css_loaded = TRUE;

    GtkCssProvider *provider = gtk_css_provider_new();
    const char *css =
        ".selected-object-row {\n"
        "  box-shadow: inset 3px 0 0 0 @accent_bg_color;\n"
        "  background-color: alpha(@accent_bg_color, 0.08);\n"
        "}\n";
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static void update_selected_row_highlight(FlagMakerWindow *win) {
    if (!win) return;
    for (GList *l = win->objects; l != NULL; l = l->next) {
        RenderObject *obj = (RenderObject*)l->data;
        if (obj && obj->row_widget) {
            GtkWidget *w = object_row_get_widget((ObjectRow*)obj->row_widget);
            if (w) {
                if (obj == win->selected_object) {
                    gtk_widget_add_css_class(w, "selected-object-row");
                } else {
                    gtk_widget_remove_css_class(w, "selected-object-row");
                }
            }
        }
    }
}

static void scroll_sidebar_to_selected_object(FlagMakerWindow *win) {
    if (!win || !win->selected_object || !win->selected_object->row_widget) return;

    ObjectRow *row = (ObjectRow*)win->selected_object->row_widget;
    GtkWidget *row_widget = object_row_get_widget(row);
    if (!row_widget || !gtk_widget_get_mapped(row_widget)) return;

    GtkWidget *viewport = gtk_widget_get_ancestor(row_widget, GTK_TYPE_VIEWPORT);
    if (!viewport) return;

    GtkWidget *vp_child = gtk_viewport_get_child(GTK_VIEWPORT(viewport));
    GtkAdjustment *vadj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(viewport));
    if (!vp_child || !vadj) return;

    graphene_rect_t bounds;
    if (gtk_widget_compute_bounds(row_widget, vp_child, &bounds)) {
        double lower = gtk_adjustment_get_lower(vadj);
        double upper = gtk_adjustment_get_upper(vadj);
        double page_size = gtk_adjustment_get_page_size(vadj);
        double max_val = fmax(lower, upper - page_size);
        double target = bounds.origin.y - 12.0;
        gtk_adjustment_set_value(vadj, CLAMP(target, lower, max_val));
    }
}

static gboolean on_scroll_idle_cb(gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    win->scroll_idle_id = 0;
    scroll_sidebar_to_selected_object(win);
    return G_SOURCE_REMOVE;
}

static gboolean on_scroll_settle_cb(gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    win->scroll_settle_id = 0;
    scroll_sidebar_to_selected_object(win);
    return G_SOURCE_REMOVE;
}

static void schedule_scroll_to_selected_object(FlagMakerWindow *win, gboolean newly_expanded) {
    if (!win) return;
    if (win->scroll_idle_id > 0) {
        g_source_remove(win->scroll_idle_id);
        win->scroll_idle_id = 0;
    }
    if (win->scroll_settle_id > 0) {
        g_source_remove(win->scroll_settle_id);
        win->scroll_settle_id = 0;
    }
    if (!win->selected_object) return;

    win->scroll_idle_id = g_idle_add(on_scroll_idle_cb, win);
    if (newly_expanded) {
        // Re-align after AdwExpanderRow revealer animation expands total scroll range
        win->scroll_settle_id = g_timeout_add(240, on_scroll_settle_cb, win);
    }
}

static void on_workspace_focused(RenderObject *obj, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    win->selected_object = obj;
    workspace_set_selected_object(win->workspace, obj);
    update_selected_row_highlight(win);

    if (obj && obj->row_widget) {
        ObjectRow *row = (ObjectRow*)obj->row_widget;
        gboolean was_expanded = adw_expander_row_get_expanded(row->expander_row);
        if (!was_expanded) {
            adw_expander_row_set_expanded(row->expander_row, TRUE);
        }
        schedule_scroll_to_selected_object(win, !was_expanded);
    } else {
        schedule_scroll_to_selected_object(win, FALSE);
    }
}

static void on_workspace_transformed(RenderObject *obj, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    if (obj && obj->row_widget) {
        object_row_sync_from_object((ObjectRow*)obj->row_widget);
    }
    if (win && !win->is_dirty) {
        win->is_dirty = TRUE;
        flag_maker_window_update_title(win);
    }
}

static void on_workspace_commit(gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    record_undo_snapshot(win);
}

static void on_remove_strip(GtkButton *btn, gpointer user_data) {
    (void)btn;
    StripeItem *item = (StripeItem*)user_data;
    FlagMakerWindow *win = item->window;

    win->stripes = g_list_remove(win->stripes, item);
    gtk_flow_box_remove(GTK_FLOW_BOX(win->stripes_flowbox), item->box);
    g_free(item);

    update_flag(win);
    record_undo_snapshot(win);
}

static void on_strip_color_changed(SquareColorButton *btn, gpointer user_data) {
    StripeItem *item = (StripeItem*)user_data;
    square_color_button_get_rgba(btn, &item->rgba);
    update_flag(item->window);
    record_undo_snapshot(item->window);
}

static void add_strip_item(FlagMakerWindow *win, const GdkRGBA *color) {
    StripeItem *item = g_new0(StripeItem, 1);
    item->window = win;
    item->rgba = color ? *color : (GdkRGBA){ 0.8, 0.8, 0.8, 1.0 };

    item->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    item->btn = square_color_button_new(&item->rgba, on_strip_color_changed, item);
    gtk_box_append(GTK_BOX(item->box), square_color_button_get_widget(item->btn));

    GtkWidget *del_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_add_css_class(del_btn, "flat");
    gtk_widget_set_size_request(del_btn, 32, 32);
    gtk_widget_set_tooltip_text(del_btn, "Remove Stripe");
    g_signal_connect(del_btn, "clicked", G_CALLBACK(on_remove_strip), item);
    gtk_box_append(GTK_BOX(item->box), del_btn);

    gtk_flow_box_insert(GTK_FLOW_BOX(win->stripes_flowbox), item->box, -1);
    win->stripes = g_list_append(win->stripes, item);
    if (!win->is_restoring_state) {
        update_flag(win);
    }
}

static void on_add_strip_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    add_strip_item(win, NULL);
    record_undo_snapshot(win);
}

static void on_orientation_toggled(GtkToggleButton *btn, gpointer user_data) {
    if (!gtk_toggle_button_get_active(btn)) return;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;

    if (GTK_WIDGET(btn) == win->ori_horizontal) win->orientation = FLAG_ORIENTATION_HORIZONTAL;
    else if (GTK_WIDGET(btn) == win->ori_vertical) win->orientation = FLAG_ORIENTATION_VERTICAL;
    else if (GTK_WIDGET(btn) == win->ori_diagonal_t) win->orientation = FLAG_ORIENTATION_DIAGONAL_T;
    else if (GTK_WIDGET(btn) == win->ori_diagonal_b) win->orientation = FLAG_ORIENTATION_DIAGONAL_B;

    if (!win->is_restoring_state) {
        update_flag(win);
        record_undo_snapshot(win);
    }
}

static void add_object_to_window(FlagMakerWindow *win, RenderObject *obj, gboolean select_obj) {
    ObjectRow *row = object_row_new(obj, on_remove_object, on_update_object,
                                    on_focus_object, on_move_object, on_duplicate_object, win);

    win->objects = g_list_append(win->objects, obj);
    gtk_list_box_append(GTK_LIST_BOX(win->objects_listbox), object_row_get_widget(row));

    if (select_obj) {
        on_focus_object(obj, win);
        adw_expander_row_set_expanded(row->expander_row, TRUE);
        schedule_scroll_to_selected_object(win, TRUE);
    }
    if (!win->is_restoring_state) {
        update_move_button_sensitivity(win);
        update_flag(win);
    }
}

static void on_add_rect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    RenderObject *obj = render_object_new_rect(NULL);
    add_object_to_window(win, obj, TRUE);
    record_undo_snapshot(win);
}

static void on_add_circle_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    RenderObject *obj = render_object_new_circle(NULL);
    add_object_to_window(win, obj, TRUE);
    record_undo_snapshot(win);
}

static void on_emblem_selected(const char *svg_file_path, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    gchar *content = NULL;
    gsize len = 0;
    if (!g_file_get_contents(svg_file_path, &content, &len, NULL)) return;

    double a_ratio = (win->workspace->flag_height > 0.0) ?
                     (win->workspace->flag_width / win->workspace->flag_height) : 1.0;

    RenderObject *obj = render_object_new_svg(content, len, a_ratio);
    g_free(content);

    add_object_to_window(win, obj, TRUE);
    record_undo_snapshot(win);

    gchar *base = g_path_get_basename(svg_file_path);
    gchar *msg = g_strdup_printf("Added emblem: %s", base);
    adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
    g_free(base);
    g_free(msg);
}

static void on_remove_object(ObjectRow *row, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    if (!row || !win) return;
    RenderObject *obj = row->object;

    if (win->selected_object == obj) {
        win->selected_object = NULL;
        workspace_set_selected_object(win->workspace, NULL);
    }
    if (win->workspace && win->workspace->active_object == obj) {
        win->workspace->active_object = NULL;
        win->workspace->drag_mode = NULL;
    }

    win->objects = g_list_remove(win->objects, obj);
    gtk_list_box_remove(GTK_LIST_BOX(win->objects_listbox), object_row_get_widget(row));

    render_object_free(obj);
    object_row_free(row);

    update_move_button_sensitivity(win);
    update_flag(win);
    record_undo_snapshot(win);
}

static void on_update_object(ObjectRow *row, gpointer user_data) {
    (void)row;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    update_flag(win);
    schedule_debounced_snapshot(win);
}

static void on_focus_object(RenderObject *obj, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    win->selected_object = obj;
    workspace_set_selected_object(win->workspace, obj);
    update_selected_row_highlight(win);
}

static void on_move_object(ObjectRow *row, int direction, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    RenderObject *obj = row->object;

    int idx = g_list_index(win->objects, obj);
    if (idx < 0) return;
    int new_idx = idx + direction;
    int total = g_list_length(win->objects);
    if (new_idx < 0 || new_idx >= total) return;

    win->objects = g_list_remove(win->objects, obj);
    win->objects = g_list_insert(win->objects, obj, new_idx);

    GtkWidget *widget = object_row_get_widget(row);
    g_object_ref(widget);
    gtk_list_box_remove(GTK_LIST_BOX(win->objects_listbox), widget);
    gtk_list_box_insert(GTK_LIST_BOX(win->objects_listbox), widget, new_idx);
    g_object_unref(widget);

    update_move_button_sensitivity(win);
    update_flag(win);
    record_undo_snapshot(win);
}

static RenderObject* clone_render_object(const RenderObject *src) {
    if (!src) return NULL;
    RenderObject *dup = NULL;
    if (src->type == OBJ_TYPE_CIRCLE) {
        dup = render_object_new_circle(&src->color);
    } else if (src->type == OBJ_TYPE_SVG) {
        dup = render_object_new_svg(src->svg_bytes, src->svg_len, 1.0);
        dup->hflip = src->hflip;
        dup->vflip = src->vflip;
    } else {
        dup = render_object_new_rect(&src->color);
    }
    dup->width_perc = src->width_perc;
    dup->height_perc = src->height_perc;
    dup->x_perc = fmin(95.0, src->x_perc + 4.0);
    dup->y_perc = fmin(95.0, src->y_perc + 4.0);
    dup->rot_radians = src->rot_radians;
    return dup;
}

static void duplicate_render_object(FlagMakerWindow *win, RenderObject *src) {
    if (!win || !src) return;
    RenderObject *dup = clone_render_object(src);
    if (!dup) return;

    int idx = g_list_index(win->objects, src);
    int insert_pos = (idx >= 0) ? (idx + 1) : (int)g_list_length(win->objects);

    ObjectRow *row = object_row_new(dup, on_remove_object, on_update_object,
                                    on_focus_object, on_move_object, on_duplicate_object, win);
    win->objects = g_list_insert(win->objects, dup, insert_pos);
    gtk_list_box_insert(GTK_LIST_BOX(win->objects_listbox), object_row_get_widget(row), insert_pos);

    on_focus_object(dup, win);
    adw_expander_row_set_expanded(row->expander_row, TRUE);
    schedule_scroll_to_selected_object(win, TRUE);
    update_move_button_sensitivity(win);
    update_flag(win);
    record_undo_snapshot(win);
}

static void on_duplicate_object(ObjectRow *row, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    if (!row || !win) return;
    duplicate_render_object(win, row->object);
}

/* =========================================================================
 * Apply Full State (Used by Load, Undo/Redo, and Random Flag Generator)
 * ========================================================================= */

static void clear_flag_widgets(FlagMakerWindow *win) {
    // Clear existing stripes
    while (win->stripes) {
        StripeItem *it = (StripeItem*)win->stripes->data;
        win->stripes = g_list_remove(win->stripes, it);
        gtk_flow_box_remove(GTK_FLOW_BOX(win->stripes_flowbox), it->box);
        g_free(it);
    }

    // Clear existing objects
    while (win->objects) {
        RenderObject *obj = (RenderObject*)win->objects->data;
        win->objects = g_list_remove(win->objects, obj);
        if (obj->row_widget) {
            gtk_list_box_remove(GTK_LIST_BOX(win->objects_listbox), object_row_get_widget((ObjectRow*)obj->row_widget));
            object_row_free((ObjectRow*)obj->row_widget);
        }
        render_object_free(obj);
    }
    win->selected_object = NULL;
    workspace_set_selected_object(win->workspace, NULL);
}

static void apply_flag_components(FlagMakerWindow *win,
                                  double rx, double ry,
                                  const GdkRGBA *base_col,
                                  FlagOrientation ori,
                                  GList *stripes,
                                  GList *objects) {
    win->is_restoring_state = TRUE;

    clear_flag_widgets(win);

    // Apply settings
    gchar *rx_str = g_strdup_printf("%.4g", rx);
    gchar *ry_str = g_strdup_printf("%.4g", ry);
    gtk_editable_set_text(GTK_EDITABLE(win->ratio_x_row), rx_str);
    gtk_editable_set_text(GTK_EDITABLE(win->ratio_y_row), ry_str);
    g_free(rx_str);
    g_free(ry_str);

    square_color_button_set_rgba(win->base_color_btn, base_col);

    win->orientation = ori;
    if (ori == FLAG_ORIENTATION_VERTICAL) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(win->ori_vertical), TRUE);
    else if (ori == FLAG_ORIENTATION_DIAGONAL_T) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(win->ori_diagonal_t), TRUE);
    else if (ori == FLAG_ORIENTATION_DIAGONAL_B) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(win->ori_diagonal_b), TRUE);
    else gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(win->ori_horizontal), TRUE);

    // Add stripes (takes ownership of GdkRGBA* nodes)
    for (GList *l = stripes; l != NULL; l = l->next) {
        GdkRGBA *col = (GdkRGBA*)l->data;
        add_strip_item(win, col);
        g_free(col);
    }
    g_list_free(stripes);

    // Add objects (takes ownership of RenderObject* nodes)
    for (GList *l = objects; l != NULL; l = l->next) {
        RenderObject *obj = (RenderObject*)l->data;
        add_object_to_window(win, obj, FALSE);
    }
    g_list_free(objects);

    win->is_restoring_state = FALSE;
    update_move_button_sensitivity(win);
    update_flag(win);
}

static gboolean apply_json_snapshot(FlagMakerWindow *win, const char *json_str) {
    double rx = 2.0, ry = 1.0;
    GdkRGBA base_col;
    FlagOrientation ori = FLAG_ORIENTATION_HORIZONTAL;
    GList *stripes = NULL;
    GList *objects = NULL;

    if (!flag_project_from_json_string(json_str, &rx, &ry, &base_col, &ori, &stripes, &objects)) {
        return FALSE;
    }

    apply_flag_components(win, rx, ry, &base_col, ori, stripes, objects);
    return TRUE;
}

static void perform_undo(FlagMakerWindow *win) {
    if (!win || !win->undo_stack) return;

    // Flush any pending debounced edits first
    if (win->debounce_timer_id > 0) {
        g_source_remove(win->debounce_timer_id);
        win->debounce_timer_id = 0;
    }

    gchar *target_state = (gchar*)win->undo_stack->data;
    win->undo_stack = g_list_delete_link(win->undo_stack, win->undo_stack);

    if (win->last_snapshot) {
        win->redo_stack = g_list_prepend(win->redo_stack, win->last_snapshot);
    }
    win->last_snapshot = target_state;

    apply_json_snapshot(win, target_state);
    win->is_dirty = TRUE;
    flag_maker_window_update_title(win);
    update_undo_redo_buttons(win);
}

static void perform_redo(FlagMakerWindow *win) {
    if (!win || !win->redo_stack) return;

    if (win->debounce_timer_id > 0) {
        g_source_remove(win->debounce_timer_id);
        win->debounce_timer_id = 0;
    }

    gchar *target_state = (gchar*)win->redo_stack->data;
    win->redo_stack = g_list_delete_link(win->redo_stack, win->redo_stack);

    if (win->last_snapshot) {
        win->undo_stack = g_list_prepend(win->undo_stack, win->last_snapshot);
    }
    win->last_snapshot = target_state;

    apply_json_snapshot(win, target_state);
    win->is_dirty = TRUE;
    flag_maker_window_update_title(win);
    update_undo_redo_buttons(win);
}

static void on_undo_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    perform_undo((FlagMakerWindow*)user_data);
}

static void on_redo_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    perform_redo((FlagMakerWindow*)user_data);
}

/* =========================================================================
 * Random Flag Generator
 * ========================================================================= */

void flag_maker_window_generate_random(FlagMakerWindow *win) {
    if (!win) return;
    GeneratedFlag *gf = flag_generator_generate(0);
    if (!gf) return;

    // Transfer ownership of stripes & objects into apply_flag_components
    GList *stripes = gf->stripes;
    GList *objects = gf->objects;
    gf->stripes = NULL;
    gf->objects = NULL;

    apply_flag_components(win, gf->ratio_x, gf->ratio_y, &gf->base_color, gf->orientation, stripes, objects);
    record_undo_snapshot(win);

    if (win->toast_overlay) {
        gchar *msg = g_strdup_printf("Generated flag: %s", gf->style_name ? gf->style_name : "Classic");
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
        g_free(msg);
    }

    generated_flag_free(gf);
}

static void on_random_flag_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    flag_maker_window_generate_random((FlagMakerWindow*)user_data);
}

/* =========================================================================
 * Aspect Ratio Presets
 * ========================================================================= */

static void apply_ratio_preset(FlagMakerWindow *win, const char *rx, const char *ry) {
    win->is_restoring_state = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(win->ratio_x_row), rx);
    gtk_editable_set_text(GTK_EDITABLE(win->ratio_y_row), ry);
    win->is_restoring_state = FALSE;
    update_flag(win);
    record_undo_snapshot(win);
}

static void on_preset_2_1(GtkButton *b, gpointer d) { (void)b; apply_ratio_preset((FlagMakerWindow*)d, "2", "1"); }
static void on_preset_3_2(GtkButton *b, gpointer d) { (void)b; apply_ratio_preset((FlagMakerWindow*)d, "3", "2"); }
static void on_preset_5_3(GtkButton *b, gpointer d) { (void)b; apply_ratio_preset((FlagMakerWindow*)d, "5", "3"); }
static void on_preset_1_1(GtkButton *b, gpointer d) { (void)b; apply_ratio_preset((FlagMakerWindow*)d, "1", "1"); }

/* =========================================================================
 * Export (SVG, PNG, Project)
 * ========================================================================= */

static void on_export_svg_finish(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GError *error = NULL;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), res, &error);
    if (!file) {
        if (error) g_error_free(error);
        return;
    }

    char *path = g_file_get_path(file);
    g_object_unref(file);
    if (!path) return;

    gchar *full_path = g_str_has_suffix(path, ".svg") ? g_strdup(path) : g_strdup_printf("%s.svg", path);
    g_free(path);

    if (workspace_export_svg(win->workspace, full_path, &error)) {
        char *base = g_path_get_basename(full_path);
        gchar *msg = g_strdup_printf("Exported SVG to %s", base);
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
        g_free(msg);
        g_free(base);
    } else {
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(error ? error->message : "Export failed"));
        if (error) g_error_free(error);
    }
    g_free(full_path);
}

static void on_export_svg_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Export Flag as SVG");

    gchar *default_name = g_strdup_printf("%s.svg", win->flag_name ? win->flag_name : "my_flag");
    gtk_file_dialog_set_initial_name(dialog, default_name);
    g_free(default_name);

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "SVG files (*.svg)");
    gtk_file_filter_add_pattern(filter, "*.svg");

    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, filter);
    g_object_unref(filter);

    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(store));
    g_object_unref(store);

    gtk_file_dialog_save(dialog, GTK_WINDOW(win), NULL, on_export_svg_finish, win);
    g_object_unref(dialog);
}

static void on_export_png_finish(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GError *error = NULL;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), res, &error);
    if (!file) {
        if (error) g_error_free(error);
        return;
    }

    char *path = g_file_get_path(file);
    g_object_unref(file);
    if (!path) return;

    gchar *full_path = g_str_has_suffix(path, ".png") ? g_strdup(path) : g_strdup_printf("%s.png", path);
    g_free(path);

    // Export high-resolution PNG preserving exact flag aspect ratio (longest edge = 2000px)
    double fw = fmax(1.0, win->workspace->flag_width);
    double fh = fmax(1.0, win->workspace->flag_height);
    int out_w, out_h;
    if (fw >= fh) {
        out_w = 2000;
        out_h = (int)fmax(1.0, round(2000.0 * (fh / fw)));
    } else {
        out_h = 2000;
        out_w = (int)fmax(1.0, round(2000.0 * (fw / fh)));
    }

    if (workspace_render_to_png(win->workspace, full_path, out_w, out_h)) {
        char *base = g_path_get_basename(full_path);
        gchar *msg = g_strdup_printf("Exported PNG (%dx%d) to %s", out_w, out_h, base);
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
        g_free(msg);
        g_free(base);
    } else {
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new("Error exporting PNG"));
    }
    g_free(full_path);
}

static void on_export_png_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Export Flag as PNG");

    gchar *default_name = g_strdup_printf("%s.png", win->flag_name ? win->flag_name : "my_flag");
    gtk_file_dialog_set_initial_name(dialog, default_name);
    g_free(default_name);

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "PNG images (*.png)");
    gtk_file_filter_add_pattern(filter, "*.png");

    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, filter);
    g_object_unref(filter);

    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(store));
    g_object_unref(store);

    gtk_file_dialog_save(dialog, GTK_WINDOW(win), NULL, on_export_png_finish, win);
    g_object_unref(dialog);
}

static void on_export_flag_as_finish(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GError *error = NULL;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), res, &error);
    if (!file) {
        if (error) g_error_free(error);
        return;
    }

    char *path = g_file_get_path(file);
    g_object_unref(file);
    if (!path) return;

    gchar *full_path = (g_str_has_suffix(path, ".flag") || g_str_has_suffix(path, ".json"))
                       ? g_strdup(path)
                       : g_strdup_printf("%s.flag", path);
    g_free(path);

    gchar *json = serialize_current_state(win);

    if (json && g_file_set_contents(full_path, json, -1, &error)) {
        char *base = g_path_get_basename(full_path);
        gchar *msg = g_strdup_printf("Project exported to %s", base);
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
        g_free(msg);
        g_free(base);
    } else {
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new("Error exporting project"));
        if (error) g_error_free(error);
    }
    g_free(json);
    g_free(full_path);
}

static void on_export_flag_as_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Export Flag Project As...");

    gchar *default_name = g_strdup_printf("%s.flag", win->flag_name ? win->flag_name : "my_flag");
    gtk_file_dialog_set_initial_name(dialog, default_name);
    g_free(default_name);

    GtkFileFilter *filter_flag = gtk_file_filter_new();
    gtk_file_filter_set_name(filter_flag, "Flag Projects (*.flag)");
    gtk_file_filter_add_pattern(filter_flag, "*.flag");

    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, filter_flag);
    g_object_unref(filter_flag);

    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(store));
    g_object_unref(store);

    gtk_file_dialog_save(dialog, GTK_WINDOW(win), NULL, on_export_flag_as_finish, win);
    g_object_unref(dialog);
}

/* =========================================================================
 * Save, Load & Rename
 * ========================================================================= */

void flag_maker_window_update_title(FlagMakerWindow *win) {
    if (!win) return;
    const char *name = win->flag_name ? win->flag_name : "Untitled Flag";
    gchar *title_str = g_strdup_printf("%s%s — Vexi", win->is_dirty ? "• " : "", name);
    gtk_window_set_title(GTK_WINDOW(win), title_str);
    g_free(title_str);

    if (win->title_widget) {
        adw_window_title_set_title(win->title_widget, name);
        adw_window_title_set_subtitle(win->title_widget, win->is_dirty ? "Unsaved changes" : "Vexi");
    }
}

gboolean flag_maker_window_save_current(FlagMakerWindow *win) {
    if (!win || !win->current_file_path) return FALSE;

    gchar *json = serialize_current_state(win);

    GError *error = NULL;
    if (!json || !g_file_set_contents(win->current_file_path, json, -1, &error)) {
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new("Error saving project"));
        if (error) g_error_free(error);
        g_free(json);
        return FALSE;
    }
    g_free(json);

    // Save thumbnail preview
    char *png_path = g_strdup(win->current_file_path);
    char *dot = strrchr(png_path, '.');
    if (dot) *dot = '\0';
    char *full_png = g_strdup_printf("%s.png", png_path);
    g_free(png_path);

    workspace_render_to_png(win->workspace, full_png, 320, 192);
    g_free(full_png);

    win->is_dirty = FALSE;
    flag_maker_window_update_title(win);

    gchar *msg = g_strdup_printf("Saved \"%s\"", win->flag_name ? win->flag_name : "flag");
    adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
    g_free(msg);

    StartupWindow *hub = startup_window_get_instance();
    if (hub) {
        startup_window_refresh(hub);
    }

    if (win->close_after_save) {
        win->close_after_save = FALSE;
        win->force_close = TRUE;
        gtk_window_close(GTK_WINDOW(win));
    }
    return TRUE;
}

typedef struct {
    FlagMakerWindow *win;
    char *name;
    char *target_path;
} OverwriteSaveCtx;

static void on_overwrite_confirm_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    OverwriteSaveCtx *ctx = (OverwriteSaveCtx*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "replace") == 0) {
        g_free(ctx->win->flag_name);
        ctx->win->flag_name = g_strdup(ctx->name);
        g_free(ctx->win->current_file_path);
        ctx->win->current_file_path = g_strdup(ctx->target_path);
        flag_maker_window_update_title(ctx->win);
        flag_maker_window_save_current(ctx->win);
    } else {
        ctx->win->close_after_save = FALSE;
    }
    g_free(ctx->name);
    g_free(ctx->target_path);
    g_free(ctx);
}

static void on_save_prompt_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "save") == 0) {
        GtkWidget *entry = adw_alert_dialog_get_extra_child(ADW_ALERT_DIALOG(source));
        const char *entered = gtk_editable_get_text(GTK_EDITABLE(entry));
        gchar *name = g_strstrip(g_strdup(entered ? entered : ""));
        if (strlen(name) == 0) {
            g_free(name);
            name = g_strdup("untitled_flag");
        }
        for (char *p = name; *p; p++) {
            if (*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|') {
                *p = '_';
            }
        }
        gchar *saved_flags_dir = path_get_saved_flags_dir();
        gchar *flag_fname = g_strdup_printf("%s.flag", name);
        gchar *target_path = g_build_filename(saved_flags_dir, flag_fname, NULL);
        g_free(flag_fname);
        g_free(saved_flags_dir);

        // Guard against accidentally overwriting an existing saved flag
        if (g_file_test(target_path, G_FILE_TEST_EXISTS)) {
            gchar *heading = g_strdup_printf("Replace \"%s\"?", name);
            AdwDialog *confirm = adw_alert_dialog_new(heading,
                                                      "A saved flag with this name already exists. Do you want to overwrite it?");
            g_free(heading);
            adw_alert_dialog_add_response(ADW_ALERT_DIALOG(confirm), "cancel", "Cancel");
            adw_alert_dialog_add_response(ADW_ALERT_DIALOG(confirm), "replace", "Replace");
            adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(confirm), "replace", ADW_RESPONSE_DESTRUCTIVE);
            adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(confirm), "cancel");
            adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(confirm), "cancel");

            OverwriteSaveCtx *ctx = g_new0(OverwriteSaveCtx, 1);
            ctx->win = win;
            ctx->name = name;
            ctx->target_path = target_path;
            adw_alert_dialog_choose(ADW_ALERT_DIALOG(confirm), GTK_WIDGET(win), NULL, on_overwrite_confirm_response, ctx);
            return;
        }

        g_free(win->flag_name);
        win->flag_name = name;

        g_free(win->current_file_path);
        win->current_file_path = target_path;

        flag_maker_window_update_title(win);
        flag_maker_window_save_current(win);
    } else {
        win->close_after_save = FALSE;
    }
}

static void prompt_save_flag_as(FlagMakerWindow *win, gboolean is_save_as) {
    const char *heading = is_save_as ? "Save Flag As" : "Save Flag";
    const char *body = is_save_as
        ? "Enter a name to save a new copy of this flag project:"
        : "Enter a name for this flag project:";

    AdwDialog *dlg = adw_alert_dialog_new(heading, body);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "save", "Save");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "e.g. My Flag");

    gchar *suggested = NULL;
    if (is_save_as && win->flag_name && *win->flag_name) {
        suggested = g_strdup_printf("%s Copy", win->flag_name);
    } else {
        suggested = g_strdup(win->flag_name ? win->flag_name : "My Flag");
    }
    gtk_editable_set_text(GTK_EDITABLE(entry), suggested);
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
    g_free(suggested);

    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), entry);

    adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(win), NULL, on_save_prompt_response, win);
}

static void on_save_clicked(gpointer btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    if (win->current_file_path) {
        flag_maker_window_save_current(win);
    } else {
        prompt_save_flag_as(win, FALSE);
    }
}

static void on_save_as_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    prompt_save_flag_as(win, TRUE);
}

gboolean flag_maker_window_load_file(FlagMakerWindow *win, const char *path) {
    if (!win || !path) return FALSE;

    GError *error = NULL;
    gchar *content = NULL;
    if (!g_file_get_contents(path, &content, NULL, &error)) {
        if (win->toast_overlay) {
            adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new("Error reading project file"));
        }
        if (error) g_error_free(error);
        return FALSE;
    }

    gboolean ok = apply_json_snapshot(win, content);
    g_free(content);
    if (!ok) {
        if (win->toast_overlay) {
            adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new("Invalid project JSON"));
        }
        return FALSE;
    }

    g_free(win->current_file_path);
    win->current_file_path = g_strdup(path);

    g_free(win->flag_name);
    char *base = g_path_get_basename(path);
    char *dot = strrchr(base, '.');
    if (dot) *dot = '\0';
    win->flag_name = g_strdup(base);
    g_free(base);

    win->is_dirty = FALSE;
    clear_undo_redo_history(win);
    flag_maker_window_update_title(win);

    if (win->toast_overlay) {
        char *fname = g_path_get_basename(path);
        gchar *msg = g_strdup_printf("Loaded project from %s", fname);
        adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
        g_free(msg);
        g_free(fname);
    }
    return TRUE;
}

static void on_projects_hub_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(win));
    startup_window_present_hub(app);
}

static void present_hub_if_last_editor(GtkWindow *closing_window) {
    GtkApplication *app = gtk_window_get_application(closing_window);
    if (!app) return;
    guint count = 0;
    GList *windows = gtk_application_get_windows(app);
    for (GList *l = windows; l != NULL; l = l->next) {
        if (FLAG_MAKER_IS_WINDOW(l->data) && l->data != closing_window) {
            count++;
        }
    }
    if (count == 0) {
        startup_window_present_hub(app);
    }
}

static void on_close_confirm_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "discard") == 0) {
        win->force_close = TRUE;
        gtk_window_close(GTK_WINDOW(win));
    } else if (g_strcmp0(resp, "save") == 0) {
        win->close_after_save = TRUE;
        on_save_clicked(NULL, win);
    }
}

static gboolean on_close_request(GtkWindow *window, gpointer user_data) {
    (void)user_data;
    FlagMakerWindow *win = FLAG_MAKER_WINDOW(window);

    if (win->is_dirty && !win->force_close) {
        const char *name = win->flag_name ? win->flag_name : "Untitled Flag";
        gchar *heading = g_strdup_printf("Save changes to \"%s\"?", name);
        AdwDialog *dlg = adw_alert_dialog_new(heading,
                                              "Your flag has unsaved changes. If you close without saving, your changes will be lost.");
        g_free(heading);

        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "discard", "Discard");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "save", "Save");
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "discard", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "save", ADW_RESPONSE_SUGGESTED);
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "save");
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

        adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(win), NULL, on_close_confirm_response, win);
        return TRUE; // Block close until user responds
    }

    present_hub_if_last_editor(window);
    return FALSE;
}

static void on_sidebar_toggled(GtkToggleButton *btn, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    adw_overlay_split_view_set_show_sidebar(win->split_view, gtk_toggle_button_get_active(btn));
}

static void on_base_color_changed(SquareColorButton *btn, gpointer user_data) {
    (void)btn;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    update_flag(win);
    record_undo_snapshot(win);
}

static void on_rename_editor_dialog_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "rename") == 0) {
        GtkWidget *entry = adw_alert_dialog_get_extra_child(ADW_ALERT_DIALOG(source));
        const char *entered = gtk_editable_get_text(GTK_EDITABLE(entry));
        gchar *new_name = g_strstrip(g_strdup(entered ? entered : ""));
        if (strlen(new_name) == 0) {
            g_free(new_name);
            return;
        }

        for (char *p = new_name; *p; p++) {
            if (*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|') {
                *p = '_';
            }
        }

        const char *old_name = win->flag_name ? win->flag_name : "Untitled Flag";
        if (g_strcmp0(old_name, new_name) == 0) {
            g_free(new_name);
            return;
        }

        if (win->current_file_path) {
            gchar *parent_dir = g_path_get_dirname(win->current_file_path);
            gchar *flag_fname = g_strdup_printf("%s.flag", new_name);
            gchar *png_fname = g_strdup_printf("%s.png", new_name);
            gchar *new_flag_path = g_build_filename(parent_dir, flag_fname, NULL);
            gchar *new_png_path = g_build_filename(parent_dir, png_fname, NULL);
            g_free(flag_fname);
            g_free(png_fname);
            g_free(parent_dir);

            if (g_strcmp0(win->current_file_path, new_flag_path) != 0 && g_file_test(new_flag_path, G_FILE_TEST_EXISTS)) {
                gchar *msg = g_strdup_printf("A flag named \"%s\" already exists", new_name);
                adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
                g_free(msg);
                g_free(new_name);
                g_free(new_flag_path);
                g_free(new_png_path);
                return;
            }

            char *old_png = g_strdup(win->current_file_path);
            char *dot = strrchr(old_png, '.');
            if (dot) *dot = '\0';
            char *full_old_png = g_strdup_printf("%s.png", old_png);
            g_free(old_png);

            if (g_file_test(win->current_file_path, G_FILE_TEST_EXISTS)) {
                g_rename(win->current_file_path, new_flag_path);
            }
            if (g_file_test(full_old_png, G_FILE_TEST_EXISTS)) {
                g_rename(full_old_png, new_png_path);
            }
            g_free(full_old_png);

            g_free(win->flag_name);
            win->flag_name = new_name;

            g_free(win->current_file_path);
            win->current_file_path = new_flag_path;

            g_free(new_png_path);

            flag_maker_window_update_title(win);
            flag_maker_window_save_current(win);
        } else {
            g_free(win->flag_name);
            win->flag_name = new_name;
            flag_maker_window_update_title(win);

            gchar *msg = g_strdup_printf("Flag named \"%s\"", win->flag_name);
            adw_toast_overlay_add_toast(win->toast_overlay, adw_toast_new(msg));
            g_free(msg);
        }
    }
}

static void on_title_clicked(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)gesture; (void)n_press; (void)x; (void)y;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;

    const char *cur_name = win->flag_name ? win->flag_name : "Untitled Flag";
    gchar *heading = g_strdup_printf("Rename \"%s\"", cur_name);
    AdwDialog *dlg = adw_alert_dialog_new(heading, "Enter a new name for this flag project:");
    g_free(heading);

    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "rename", "Rename");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "rename", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "rename");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), win->flag_name ? win->flag_name : "");
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "e.g. My Flag");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), entry);

    adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(win), NULL, on_rename_editor_dialog_response, win);
}

/* =========================================================================
 * Window Keyboard Shortcuts
 * ========================================================================= */

static gboolean on_window_key_pressed(GtkEventControllerKey *controller,
                                      guint keyval,
                                      guint keycode,
                                      GdkModifierType state,
                                      gpointer user_data) {
    (void)controller; (void)keycode;
    FlagMakerWindow *win = (FlagMakerWindow*)user_data;
    gboolean ctrl = (state & GDK_CONTROL_MASK) != 0;
    gboolean shift = (state & GDK_SHIFT_MASK) != 0;

    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(win));
    gboolean typing_in_entry = (focus != NULL) && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT(focus) || GTK_IS_TEXT_VIEW(focus));

    if (ctrl) {
        if (keyval == GDK_KEY_s || keyval == GDK_KEY_S) {
            if (shift) prompt_save_flag_as(win, TRUE);
            else on_save_clicked(NULL, win);
            return GDK_EVENT_STOP;
        }
        if ((keyval == GDK_KEY_z || keyval == GDK_KEY_Z) && !typing_in_entry) {
            if (shift) perform_redo(win);
            else perform_undo(win);
            return GDK_EVENT_STOP;
        }
        if ((keyval == GDK_KEY_y || keyval == GDK_KEY_Y) && !typing_in_entry) {
            perform_redo(win);
            return GDK_EVENT_STOP;
        }
        if (keyval == GDK_KEY_r || keyval == GDK_KEY_R) {
            flag_maker_window_generate_random(win);
            return GDK_EVENT_STOP;
        }
        if ((keyval == GDK_KEY_d || keyval == GDK_KEY_D) && !typing_in_entry) {
            if (win->selected_object) {
                duplicate_render_object(win, win->selected_object);
                return GDK_EVENT_STOP;
            }
        }
        return GDK_EVENT_PROPAGATE;
    }

    if (typing_in_entry) {
        return GDK_EVENT_PROPAGATE;
    }

    if (keyval == GDK_KEY_Escape && win->selected_object) {
        on_focus_object(NULL, win);
        return GDK_EVENT_STOP;
    }

    if ((keyval == GDK_KEY_Delete || keyval == GDK_KEY_BackSpace) && win->selected_object && win->selected_object->row_widget) {
        on_remove_object((ObjectRow*)win->selected_object->row_widget, win);
        return GDK_EVENT_STOP;
    }

    if (win->selected_object) {
        double step = shift ? 5.0 : 0.5;
        gboolean nudged = FALSE;
        if (keyval == GDK_KEY_Left)       { win->selected_object->x_perc -= step; nudged = TRUE; }
        else if (keyval == GDK_KEY_Right) { win->selected_object->x_perc += step; nudged = TRUE; }
        else if (keyval == GDK_KEY_Up)    { win->selected_object->y_perc -= step; nudged = TRUE; }
        else if (keyval == GDK_KEY_Down)  { win->selected_object->y_perc += step; nudged = TRUE; }

        if (nudged) {
            win->selected_object->x_perc = round(win->selected_object->x_perc * 100.0) / 100.0;
            win->selected_object->y_perc = round(win->selected_object->y_perc * 100.0) / 100.0;
            if (win->selected_object->row_widget) {
                object_row_sync_from_object((ObjectRow*)win->selected_object->row_widget);
            }
            gtk_widget_queue_draw(workspace_get_widget(win->workspace));
            schedule_debounced_snapshot(win);
            return GDK_EVENT_STOP;
        }
    }

    return GDK_EVENT_PROPAGATE;
}

/* =========================================================================
 * Window Construction & Disposal
 * ========================================================================= */

static void flag_maker_window_init(FlagMakerWindow *self) {
    init_editor_css();
    gtk_window_set_default_size(GTK_WINDOW(self), 1200, 800);
    gtk_window_set_title(GTK_WINDOW(self), "Untitled Flag — Vexi");
    g_signal_connect(self, "close-request", G_CALLBACK(on_close_request), NULL);

    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_window_key_pressed), self);
    gtk_widget_add_controller(GTK_WIDGET(self), key_ctrl);

    self->toast_overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(self), GTK_WIDGET(self->toast_overlay));

    AdwToolbarView *toolbar_view = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    adw_toast_overlay_set_child(self->toast_overlay, GTK_WIDGET(toolbar_view));

    // Header bar
    AdwHeaderBar *header_bar = ADW_HEADER_BAR(adw_header_bar_new());
    adw_toolbar_view_add_top_bar(toolbar_view, GTK_WIDGET(header_bar));

    GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(title_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(title_box, GTK_ALIGN_CENTER);
    gtk_widget_set_cursor_from_name(title_box, "pointer");
    gtk_widget_set_tooltip_text(title_box, "Click to rename flag");

    self->title_widget = ADW_WINDOW_TITLE(adw_window_title_new("Untitled Flag", "Vexi"));
    gtk_box_append(GTK_BOX(title_box), GTK_WIDGET(self->title_widget));

    GtkWidget *edit_icon = gtk_image_new_from_icon_name("document-edit-symbolic");
    gtk_widget_add_css_class(edit_icon, "dim-label");
    gtk_box_append(GTK_BOX(title_box), edit_icon);

    GtkGesture *title_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(title_click), GDK_BUTTON_PRIMARY);
    g_signal_connect(title_click, "pressed", G_CALLBACK(on_title_clicked), self);
    gtk_widget_add_controller(title_box, GTK_EVENT_CONTROLLER(title_click));

    adw_header_bar_set_title_widget(header_bar, title_box);

    // Header buttons (pack_start)
    GtkWidget *sidebar_toggle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(sidebar_toggle), "sidebar-show-right-symbolic");
    gtk_widget_set_tooltip_text(sidebar_toggle, "Toggle Controls Panel");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sidebar_toggle), TRUE);
    g_signal_connect(sidebar_toggle, "toggled", G_CALLBACK(on_sidebar_toggled), self);
    adw_header_bar_pack_start(header_bar, sidebar_toggle);

    GtkWidget *projects_btn = gtk_button_new();
    AdwButtonContent *proj_content = ADW_BUTTON_CONTENT(adw_button_content_new());
    adw_button_content_set_icon_name(proj_content, "view-grid-symbolic");
    adw_button_content_set_label(proj_content, "Projects");
    gtk_button_set_child(GTK_BUTTON(projects_btn), GTK_WIDGET(proj_content));
    gtk_widget_set_tooltip_text(projects_btn, "Flag Projects Hub");
    g_signal_connect(projects_btn, "clicked", G_CALLBACK(on_projects_hub_clicked), self);
    adw_header_bar_pack_start(header_bar, projects_btn);

    // Linked Undo / Redo buttons
    GtkWidget *undo_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(undo_box, "linked");

    self->undo_btn = gtk_button_new_from_icon_name("edit-undo-symbolic");
    gtk_widget_set_tooltip_text(self->undo_btn, "Undo (Ctrl+Z)");
    gtk_widget_set_sensitive(self->undo_btn, FALSE);
    g_signal_connect(self->undo_btn, "clicked", G_CALLBACK(on_undo_clicked), self);
    gtk_box_append(GTK_BOX(undo_box), self->undo_btn);

    self->redo_btn = gtk_button_new_from_icon_name("edit-redo-symbolic");
    gtk_widget_set_tooltip_text(self->redo_btn, "Redo (Ctrl+Shift+Z)");
    gtk_widget_set_sensitive(self->redo_btn, FALSE);
    g_signal_connect(self->redo_btn, "clicked", G_CALLBACK(on_redo_clicked), self);
    gtk_box_append(GTK_BOX(undo_box), self->redo_btn);

    adw_header_bar_pack_start(header_bar, undo_box);

    // Random Flag Generator button
    GtkWidget *random_btn = gtk_button_new();
    AdwButtonContent *rand_content = ADW_BUTTON_CONTENT(adw_button_content_new());
    adw_button_content_set_icon_name(rand_content, "media-playlist-shuffle-symbolic");
    adw_button_content_set_label(rand_content, "Random");
    gtk_button_set_child(GTK_BUTTON(random_btn), GTK_WIDGET(rand_content));
    gtk_widget_set_tooltip_text(random_btn, "Generate Random Flag (Ctrl+R)");
    g_signal_connect(random_btn, "clicked", G_CALLBACK(on_random_flag_clicked), self);
    adw_header_bar_pack_start(header_bar, random_btn);

    // Header buttons (pack_end)
    GtkWidget *save_split = adw_split_button_new();
    adw_split_button_set_label(ADW_SPLIT_BUTTON(save_split), "Save");
    gtk_widget_add_css_class(save_split, "suggested-action");
    gtk_widget_set_tooltip_text(save_split, "Save Flag Project (Ctrl+S)");
    adw_split_button_set_dropdown_tooltip(ADW_SPLIT_BUTTON(save_split), "Save Options");
    g_signal_connect(save_split, "clicked", G_CALLBACK(on_save_clicked), self);

    GtkWidget *save_popover = gtk_popover_new();
    GtkWidget *save_pop_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_start(save_pop_box, 6);
    gtk_widget_set_margin_end(save_pop_box, 6);
    gtk_widget_set_margin_top(save_pop_box, 6);
    gtk_widget_set_margin_bottom(save_pop_box, 6);

    GtkWidget *pop_save_btn = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(pop_save_btn, "flat");
    gtk_widget_set_tooltip_text(pop_save_btn, "Save current project (Ctrl+S)");
    g_signal_connect_swapped(pop_save_btn, "clicked", G_CALLBACK(gtk_popover_popdown), save_popover);
    g_signal_connect(pop_save_btn, "clicked", G_CALLBACK(on_save_clicked), self);
    gtk_box_append(GTK_BOX(save_pop_box), pop_save_btn);

    GtkWidget *pop_save_as_btn = gtk_button_new_with_label("Save As...");
    gtk_widget_add_css_class(pop_save_as_btn, "flat");
    gtk_widget_set_tooltip_text(pop_save_as_btn, "Save a copy as a new project (Ctrl+Shift+S)");
    g_signal_connect_swapped(pop_save_as_btn, "clicked", G_CALLBACK(gtk_popover_popdown), save_popover);
    g_signal_connect(pop_save_as_btn, "clicked", G_CALLBACK(on_save_as_clicked), self);
    gtk_box_append(GTK_BOX(save_pop_box), pop_save_as_btn);

    gtk_popover_set_child(GTK_POPOVER(save_popover), save_pop_box);
    adw_split_button_set_popover(ADW_SPLIT_BUTTON(save_split), GTK_POPOVER(save_popover));
    adw_header_bar_pack_end(header_bar, save_split);

    GtkWidget *export_menu_btn = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(export_menu_btn), "Export");
    gtk_widget_set_tooltip_text(export_menu_btn, "Export SVG, PNG, or Project");

    GtkWidget *export_popover = gtk_popover_new();
    GtkWidget *pop_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_start(pop_box, 6);
    gtk_widget_set_margin_end(pop_box, 6);
    gtk_widget_set_margin_top(pop_box, 6);
    gtk_widget_set_margin_bottom(pop_box, 6);

    GtkWidget *exp_svg_btn = gtk_button_new_with_label("SVG");
    gtk_widget_add_css_class(exp_svg_btn, "flat");
    g_signal_connect_swapped(exp_svg_btn, "clicked", G_CALLBACK(gtk_popover_popdown), export_popover);
    g_signal_connect(exp_svg_btn, "clicked", G_CALLBACK(on_export_svg_clicked), self);
    gtk_box_append(GTK_BOX(pop_box), exp_svg_btn);

    GtkWidget *exp_png_btn = gtk_button_new_with_label("PNG");
    gtk_widget_add_css_class(exp_png_btn, "flat");
    g_signal_connect_swapped(exp_png_btn, "clicked", G_CALLBACK(gtk_popover_popdown), export_popover);
    g_signal_connect(exp_png_btn, "clicked", G_CALLBACK(on_export_png_clicked), self);
    gtk_box_append(GTK_BOX(pop_box), exp_png_btn);

    GtkWidget *exp_flag_btn = gtk_button_new_with_label("Project");
    gtk_widget_add_css_class(exp_flag_btn, "flat");
    g_signal_connect_swapped(exp_flag_btn, "clicked", G_CALLBACK(gtk_popover_popdown), export_popover);
    g_signal_connect(exp_flag_btn, "clicked", G_CALLBACK(on_export_flag_as_clicked), self);
    gtk_box_append(GTK_BOX(pop_box), exp_flag_btn);

    gtk_popover_set_child(GTK_POPOVER(export_popover), pop_box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(export_menu_btn), export_popover);
    adw_header_bar_pack_end(header_bar, export_menu_btn);

    // Overlay Split View
    self->split_view = ADW_OVERLAY_SPLIT_VIEW(adw_overlay_split_view_new());
    adw_overlay_split_view_set_sidebar_position(self->split_view, GTK_PACK_END);
    adw_overlay_split_view_set_show_sidebar(self->split_view, TRUE);
    adw_toolbar_view_set_content(toolbar_view, GTK_WIDGET(self->split_view));

    // Workspace & SvgViewer in central box
    GtkWidget *content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    self->workspace = workspace_new();
    self->workspace->move_cb = on_workspace_moved;
    self->workspace->focus_cb = on_workspace_focused;
    self->workspace->transform_cb = on_workspace_transformed;
    self->workspace->commit_cb = on_workspace_commit;
    self->workspace->callback_user_data = self;

    self->svg_viewer = svg_viewer_new(on_emblem_selected, self->toast_overlay, self);

    gtk_box_append(GTK_BOX(content_box), workspace_get_widget(self->workspace));
    gtk_box_append(GTK_BOX(content_box), svg_viewer_get_widget(self->svg_viewer));
    adw_overlay_split_view_set_content(self->split_view, content_box);

    // Sidebar: Preferences Page (AdwPreferencesPage already has its own native GtkScrolledWindow)
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());
    gtk_widget_set_size_request(GTK_WIDGET(page), 380, -1);
    gtk_widget_set_vexpand(GTK_WIDGET(page), TRUE);
    adw_overlay_split_view_set_sidebar(self->split_view, GTK_WIDGET(page));

    // Group 1: Flag Properties
    AdwPreferencesGroup *flag_group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(flag_group, "Flag Properties");
    adw_preferences_page_add(page, flag_group);

    // Aspect Ratio Presets Row
    AdwActionRow *presets_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(presets_row), "Ratio Presets");
    GtkWidget *presets_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(presets_box, "linked");
    gtk_widget_set_valign(presets_box, GTK_ALIGN_CENTER);

    GtkWidget *p21 = gtk_button_new_with_label("2:1");
    g_signal_connect(p21, "clicked", G_CALLBACK(on_preset_2_1), self);
    gtk_box_append(GTK_BOX(presets_box), p21);

    GtkWidget *p32 = gtk_button_new_with_label("3:2");
    g_signal_connect(p32, "clicked", G_CALLBACK(on_preset_3_2), self);
    gtk_box_append(GTK_BOX(presets_box), p32);

    GtkWidget *p53 = gtk_button_new_with_label("5:3");
    g_signal_connect(p53, "clicked", G_CALLBACK(on_preset_5_3), self);
    gtk_box_append(GTK_BOX(presets_box), p53);

    GtkWidget *p11 = gtk_button_new_with_label("1:1");
    g_signal_connect(p11, "clicked", G_CALLBACK(on_preset_1_1), self);
    gtk_box_append(GTK_BOX(presets_box), p11);

    adw_action_row_add_suffix(presets_row, presets_box);
    adw_preferences_group_add(flag_group, GTK_WIDGET(presets_row));

    self->ratio_x_row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(self->ratio_x_row), "Ratio X");
    gtk_editable_set_text(GTK_EDITABLE(self->ratio_x_row), "2");
    g_signal_connect_swapped(self->ratio_x_row, "changed", G_CALLBACK(on_ratio_changed), self);
    adw_preferences_group_add(flag_group, self->ratio_x_row);

    self->ratio_y_row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(self->ratio_y_row), "Ratio Y");
    gtk_editable_set_text(GTK_EDITABLE(self->ratio_y_row), "1");
    g_signal_connect_swapped(self->ratio_y_row, "changed", G_CALLBACK(on_ratio_changed), self);
    adw_preferences_group_add(flag_group, self->ratio_y_row);

    AdwActionRow *base_color_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(base_color_row), "Base Color");
    GdkRGBA default_base = { 1.0, 1.0, 1.0, 1.0 };
    self->base_color_btn = square_color_button_new(&default_base, on_base_color_changed, self);
    adw_action_row_add_suffix(base_color_row, square_color_button_get_widget(self->base_color_btn));
    adw_preferences_group_add(flag_group, GTK_WIDGET(base_color_row));

    // Group 2: Stripes
    AdwPreferencesGroup *stripes_group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(stripes_group, "Stripes");
    adw_preferences_page_add(page, stripes_group);

    GtkWidget *add_strip_btn = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_set_tooltip_text(add_strip_btn, "Add Stripe");
    g_signal_connect(add_strip_btn, "clicked", G_CALLBACK(on_add_strip_clicked), self);
    adw_preferences_group_set_header_suffix(stripes_group, add_strip_btn);

    // Orientation buttons box
    GtkWidget *ori_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(ori_box, "linked");
    gtk_widget_set_margin_top(ori_box, 6);
    gtk_widget_set_margin_bottom(ori_box, 6);

    self->ori_horizontal = gtk_toggle_button_new_with_label("Horiz");
    gtk_widget_set_hexpand(self->ori_horizontal, TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->ori_horizontal), TRUE);
    g_signal_connect(self->ori_horizontal, "toggled", G_CALLBACK(on_orientation_toggled), self);
    gtk_box_append(GTK_BOX(ori_box), self->ori_horizontal);

    self->ori_vertical = gtk_toggle_button_new_with_label("Vert");
    gtk_widget_set_hexpand(self->ori_vertical, TRUE);
    gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(self->ori_vertical), GTK_TOGGLE_BUTTON(self->ori_horizontal));
    g_signal_connect(self->ori_vertical, "toggled", G_CALLBACK(on_orientation_toggled), self);
    gtk_box_append(GTK_BOX(ori_box), self->ori_vertical);

    self->ori_diagonal_t = gtk_toggle_button_new_with_label("Diag \\");
    gtk_widget_set_hexpand(self->ori_diagonal_t, TRUE);
    gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(self->ori_diagonal_t), GTK_TOGGLE_BUTTON(self->ori_horizontal));
    g_signal_connect(self->ori_diagonal_t, "toggled", G_CALLBACK(on_orientation_toggled), self);
    gtk_box_append(GTK_BOX(ori_box), self->ori_diagonal_t);

    self->ori_diagonal_b = gtk_toggle_button_new_with_label("Diag /");
    gtk_widget_set_hexpand(self->ori_diagonal_b, TRUE);
    gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(self->ori_diagonal_b), GTK_TOGGLE_BUTTON(self->ori_horizontal));
    g_signal_connect(self->ori_diagonal_b, "toggled", G_CALLBACK(on_orientation_toggled), self);
    gtk_box_append(GTK_BOX(ori_box), self->ori_diagonal_b);

    adw_preferences_group_add(stripes_group, ori_box);

    // Stripe colors flowbox
    AdwActionRow *stripes_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(stripes_row), "Colors");
    self->stripes_flowbox = gtk_flow_box_new();
    gtk_widget_set_valign(self->stripes_flowbox, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(self->stripes_flowbox, GTK_ALIGN_START);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(self->stripes_flowbox), GTK_SELECTION_NONE);
    adw_action_row_add_suffix(stripes_row, self->stripes_flowbox);
    adw_preferences_group_add(stripes_group, GTK_WIDGET(stripes_row));

    // Group 3: Objects
    AdwPreferencesGroup *objects_group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(objects_group, "Objects");
    adw_preferences_page_add(page, objects_group);

    GtkWidget *obj_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *add_rect_btn = gtk_button_new_with_label("+ Rect");
    gtk_widget_set_tooltip_text(add_rect_btn, "Add Rectangle");
    g_signal_connect(add_rect_btn, "clicked", G_CALLBACK(on_add_rect_clicked), self);
    gtk_box_append(GTK_BOX(obj_actions), add_rect_btn);

    GtkWidget *add_circle_btn = gtk_button_new_with_label("+ Circle");
    gtk_widget_set_tooltip_text(add_circle_btn, "Add Circle/Ellipse");
    g_signal_connect(add_circle_btn, "clicked", G_CALLBACK(on_add_circle_clicked), self);
    gtk_box_append(GTK_BOX(obj_actions), add_circle_btn);

    adw_preferences_group_set_header_suffix(objects_group, obj_actions);

    self->objects_listbox = gtk_list_box_new();
    gtk_widget_add_css_class(self->objects_listbox, "boxed-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(self->objects_listbox), GTK_SELECTION_NONE);
    adw_preferences_group_add(objects_group, self->objects_listbox);

    update_flag(self);
    clear_undo_redo_history(self);
}

static void flag_maker_window_dispose(GObject *object) {
    FlagMakerWindow *self = FLAG_MAKER_WINDOW(object);

    if (self->debounce_timer_id > 0) {
        g_source_remove(self->debounce_timer_id);
        self->debounce_timer_id = 0;
    }

    if (self->scroll_idle_id > 0) {
        g_source_remove(self->scroll_idle_id);
        self->scroll_idle_id = 0;
    }

    if (self->scroll_settle_id > 0) {
        g_source_remove(self->scroll_settle_id);
        self->scroll_settle_id = 0;
    }

    g_list_free_full(self->undo_stack, g_free);
    self->undo_stack = NULL;

    g_list_free_full(self->redo_stack, g_free);
    self->redo_stack = NULL;

    g_free(self->last_snapshot);
    self->last_snapshot = NULL;

    if (self->svg_viewer) {
        svg_viewer_free(self->svg_viewer);
        self->svg_viewer = NULL;
    }

    if (self->workspace) {
        workspace_free(self->workspace);
        self->workspace = NULL;
    }

    while (self->stripes) {
        StripeItem *it = (StripeItem*)self->stripes->data;
        self->stripes = g_list_remove(self->stripes, it);
        g_free(it);
    }

    while (self->objects) {
        RenderObject *obj = (RenderObject*)self->objects->data;
        self->objects = g_list_remove(self->objects, obj);
        if (obj->row_widget) {
            object_row_free((ObjectRow*)obj->row_widget);
        }
        render_object_free(obj);
    }

    g_free(self->current_file_path);
    self->current_file_path = NULL;

    g_free(self->flag_name);
    self->flag_name = NULL;

    G_OBJECT_CLASS(flag_maker_window_parent_class)->dispose(object);
}

static void flag_maker_window_class_init(FlagMakerWindowClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = flag_maker_window_dispose;
}

FlagMakerWindow* flag_maker_window_new(GtkApplication *app) {
    return g_object_new(FLAG_MAKER_TYPE_WINDOW, "application", app, NULL);
}

FlagMakerWindow* flag_maker_window_new_with_file(GtkApplication *app, const char *file_path) {
    FlagMakerWindow *win = flag_maker_window_new(app);
    if (file_path) {
        flag_maker_window_load_file(win, file_path);
    }
    return win;
}

FlagMakerWindow* flag_maker_window_new_random(GtkApplication *app) {
    FlagMakerWindow *win = flag_maker_window_new(app);
    flag_maker_window_generate_random(win);
    return win;
}

const char* flag_maker_window_get_file_path(FlagMakerWindow *win) {
    return win ? win->current_file_path : NULL;
}

const char* flag_maker_window_get_flag_name(FlagMakerWindow *win) {
    return win ? win->flag_name : NULL;
}

void flag_maker_window_reset_file_path(FlagMakerWindow *win) {
    if (!win) return;
    g_free(win->current_file_path);
    win->current_file_path = NULL;
    g_free(win->flag_name);
    win->flag_name = NULL;
    flag_maker_window_update_title(win);
}

void flag_maker_window_update_name_and_path(FlagMakerWindow *win, const char *new_name, const char *new_path) {
    if (!win) return;
    g_free(win->flag_name);
    win->flag_name = g_strdup(new_name);

    g_free(win->current_file_path);
    win->current_file_path = g_strdup(new_path);

    flag_maker_window_update_title(win);
}
