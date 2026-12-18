#include "svg_viewer.h"
#include "cJSON.h"
#include "path_utils.h"
#include <librsvg/rsvg.h>
#include <cairo.h>
#include <math.h>
#include <glib/gstdio.h>
#include "object_row.h"

#define CELL_WIDTH 74
#define CELL_HEIGHT 74
#define THUMBNAIL_PIXEL_SIZE 54

/* =========================================================================
 * EmblemItem GObject (Data Model)
 * ========================================================================= */

#define TYPE_EMBLEM_ITEM (emblem_item_get_type())
G_DECLARE_FINAL_TYPE(EmblemItem, emblem_item, EMBLEM, ITEM, GObject)

struct _EmblemItem {
    GObject parent_instance;
    gchar *stem;
    gchar *stem_lower;
    gchar *png_path;
    gchar *svg_path;
    gchar *tooltip;
    GList *tags; // References GList* inside viewer->svg_json
    gboolean is_fav;
    gboolean is_custom;
};

G_DEFINE_TYPE(EmblemItem, emblem_item, G_TYPE_OBJECT)

static void emblem_item_dispose(GObject *gobject) {
    EmblemItem *self = EMBLEM_ITEM(gobject);
    g_clear_pointer(&self->stem, g_free);
    g_clear_pointer(&self->stem_lower, g_free);
    g_clear_pointer(&self->png_path, g_free);
    g_clear_pointer(&self->svg_path, g_free);
    g_clear_pointer(&self->tooltip, g_free);
    G_OBJECT_CLASS(emblem_item_parent_class)->dispose(gobject);
}

static void emblem_item_init(EmblemItem *self) {
    (void)self;
}

static void emblem_item_class_init(EmblemItemClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = emblem_item_dispose;
}

static EmblemItem* emblem_item_new(const char *stem, const char *png_path, const char *svg_path,
                                   const char *tooltip, GList *tags, gboolean is_fav, gboolean is_custom) {
    EmblemItem *item = g_object_new(TYPE_EMBLEM_ITEM, NULL);
    item->stem = g_strdup(stem);
    item->stem_lower = g_ascii_strdown(stem, -1);
    item->png_path = g_strdup(png_path);
    item->svg_path = g_strdup(svg_path);
    item->tooltip = g_strdup(tooltip);
    item->tags = tags;
    item->is_fav = is_fav;
    item->is_custom = is_custom;
    return item;
}

/* =========================================================================
 * Favorites Persistence
 * ========================================================================= */

static void save_favorites_to_disk(SvgViewer *viewer) {
    cJSON *root = cJSON_CreateObject();
    cJSON *favs = cJSON_CreateArray();

    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, viewer->svg_favs);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        if (GPOINTER_TO_INT(value)) {
            cJSON_AddItemToArray(favs, cJSON_CreateString((const char*)key));
        }
    }
    cJSON_AddItemToObject(root, "favorites", favs);

    char *out = cJSON_Print(root);
    if (out) {
        gchar *fav_path = path_get_favorites_json_path();
        g_file_set_contents(fav_path, out, -1, NULL);
        g_free(fav_path);
        cJSON_free(out);
    }
    cJSON_Delete(root);
}

static gchar* normalize_fav_key(const char *raw) {
    if (!raw || !*raw) return g_strdup("");
    char *base = g_path_get_basename(raw);
    // Also handle Windows backslashes if loaded on Linux
    const char *last_bs = strrchr(base, '\\');
    gchar *stem = g_strdup(last_bs ? last_bs + 1 : base);
    g_free(base);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
    return stem;
}

static void load_favorites_from_disk(SvgViewer *viewer) {
    gchar *content = NULL;
    gchar *fav_path = path_get_favorites_json_path();
    if (!g_file_get_contents(fav_path, &content, NULL, NULL)) {
        g_free(fav_path);
        return;
    }
    g_free(fav_path);

    cJSON *root = cJSON_Parse(content);
    g_free(content);
    if (!root) return;

    cJSON *favs = cJSON_GetObjectItem(root, "favorites");
    if (favs && cJSON_IsArray(favs)) {
        int n = cJSON_GetArraySize(favs);
        for (int i = 0; i < n; i++) {
            cJSON *item = cJSON_GetArrayItem(favs, i);
            if (item && cJSON_IsString(item)) {
                gchar *norm = normalize_fav_key(item->valuestring);
                if (norm && *norm) {
                    g_hash_table_insert(viewer->svg_favs, norm, GINT_TO_POINTER(1));
                } else {
                    g_free(norm);
                }
            }
        }
    }
    cJSON_Delete(root);
}

/* =========================================================================
 * Fast Tag Loading (O(N) sequential traversal)
 * ========================================================================= */

static void free_tag_list(gpointer data) {
    GList *list = (GList*)data;
    g_list_free_full(list, g_free);
}

static void load_json_tags(SvgViewer *viewer, const char *json_path) {
    gchar *content = NULL;
    if (!g_file_get_contents(json_path, &content, NULL, NULL)) return;

    cJSON *root = cJSON_Parse(content);
    g_free(content);
    if (!root) return;

    cJSON *child = root->child;
    while (child) {
        const char *id = child->string;
        cJSON *tags_arr = cJSON_GetObjectItem(child, "tags");
        if (tags_arr && cJSON_IsArray(tags_arr)) {
            GList *tag_list = NULL;
            int n = cJSON_GetArraySize(tags_arr);
            for (int i = 0; i < n; i++) {
                cJSON *t = cJSON_GetArrayItem(tags_arr, i);
                if (t && cJSON_IsString(t)) {
                    tag_list = g_list_prepend(tag_list, g_ascii_strdown(t->valuestring, -1));
                }
            }
            g_hash_table_insert(viewer->svg_json, g_strdup(id), tag_list);
        }
        child = child->next;
    }
    cJSON_Delete(root);
}

/* =========================================================================
 * Filter Function & Count Label
 * ========================================================================= */

static gboolean emblem_filter_func(gpointer item_ptr, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    EmblemItem *emblem = EMBLEM_ITEM(item_ptr);

    if (gtk_switch_get_active(GTK_SWITCH(viewer->toggle_favs)) && !emblem->is_fav) {
        return FALSE;
    }

    if (!viewer->current_search || !*viewer->current_search) {
        return TRUE;
    }

    if (strstr(emblem->stem_lower, viewer->current_search) != NULL) {
        return TRUE;
    }

    for (GList *l = emblem->tags; l != NULL; l = l->next) {
        const char *tag = (const char*)l->data;
        if (strstr(tag, viewer->current_search) != NULL) {
            return TRUE;
        }
    }

    return FALSE;
}

static void update_count_label(SvgViewer *viewer) {
    if (!viewer->count_label || !viewer->filter_model) return;
    guint n = g_list_model_get_n_items(G_LIST_MODEL(viewer->filter_model));
    guint total = viewer->store ? g_list_model_get_n_items(G_LIST_MODEL(viewer->store)) : 0;

    gchar *text;
    if (viewer->current_search || gtk_switch_get_active(GTK_SWITCH(viewer->toggle_favs))) {
        text = g_strdup_printf("%u / %u emblems", n, total);
    } else {
        text = g_strdup_printf("%u emblems", total);
    }
    gtk_label_set_text(GTK_LABEL(viewer->count_label), text);
    g_free(text);
}

/* =========================================================================
 * Asynchronous Thumbnail Decoding & Caching
 * ========================================================================= */

typedef struct {
    SvgViewer *viewer;
    GtkWidget *img;
    gchar *png_path;
    GdkTexture *texture;
    gboolean *is_alive;
} ThumbnailTask;

static gboolean apply_thumbnail_idle(gpointer data) {
    ThumbnailTask *task = (ThumbnailTask*)data;
    gboolean alive = task->is_alive ? *task->is_alive : FALSE;
    if (!alive || !task->viewer || task->viewer->cancel_loading) {
        if (task->texture) g_object_unref(task->texture);
        g_object_unref(task->img);
        g_free(task->png_path);
        if (task->is_alive) g_rc_box_release(task->is_alive);
        g_free(task);
        return G_SOURCE_REMOVE;
    }

    if (task->texture) {
        // Cache texture in hash table
        g_hash_table_insert(task->viewer->texture_cache, g_strdup(task->png_path), g_object_ref(task->texture));

        // Check if img is still bound to this png_path
        const char *current_path = (const char*)g_object_get_data(G_OBJECT(task->img), "current_path");
        if (current_path && g_strcmp0(current_path, task->png_path) == 0) {
            gtk_image_set_from_paintable(GTK_IMAGE(task->img), GDK_PAINTABLE(task->texture));
        }

        g_object_unref(task->texture);
    }

    g_object_unref(task->img);
    g_free(task->png_path);
    if (task->is_alive) g_rc_box_release(task->is_alive);
    g_free(task);
    return G_SOURCE_REMOVE;
}

static void load_thumbnail_worker(gpointer data, gpointer user_data) {
    (void)user_data;
    ThumbnailTask *task = (ThumbnailTask*)data;
    gboolean alive = task->is_alive ? *task->is_alive : FALSE;
    if (!alive || !task->viewer || task->viewer->cancel_loading) {
        g_idle_add(apply_thumbnail_idle, task);
        return;
    }

    task->texture = gdk_texture_new_from_filename(task->png_path, NULL);
    g_idle_add(apply_thumbnail_idle, task);
}

/* =========================================================================
 * Factory Handlers for GtkGridView
 * ========================================================================= */

static void on_item_button_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    SvgViewer *viewer = (SvgViewer*)user_data;
    GtkWidget *overlay = gtk_widget_get_ancestor(GTK_WIDGET(btn), GTK_TYPE_OVERLAY);
    if (!overlay) return;

    EmblemItem *item = (EmblemItem*)g_object_get_data(G_OBJECT(overlay), "bound-item");
    if (!item || !item->svg_path) return;

    if (viewer->on_svg_selected && g_file_test(item->svg_path, G_FILE_TEST_EXISTS)) {
        viewer->on_svg_selected(item->svg_path, viewer->callback_user_data);
    }
}

static void on_fav_button_clicked(GtkButton *fav_btn, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    GtkWidget *overlay = gtk_widget_get_ancestor(GTK_WIDGET(fav_btn), GTK_TYPE_OVERLAY);
    if (!overlay) return;

    EmblemItem *item = (EmblemItem*)g_object_get_data(G_OBJECT(overlay), "bound-item");
    if (!item) return;

    item->is_fav = !item->is_fav;
    g_hash_table_insert(viewer->svg_favs, g_strdup(item->stem), GINT_TO_POINTER(item->is_fav));

    gtk_button_set_child(fav_btn, gtk_image_new_from_paintable(item->is_fav ? viewer->star_filled : viewer->star_empty));

    save_favorites_to_disk(viewer);

    if (gtk_switch_get_active(GTK_SWITCH(viewer->toggle_favs))) {
        gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
        update_count_label(viewer);
    }
}

/* =========================================================================
 * Custom Emblem Deletion
 * ========================================================================= */

static void remove_custom_svg_tag_data(const char *stem) {
    gchar *json_path = path_get_custom_svgs_json_path();
    cJSON *root = NULL;
    gchar *content = NULL;
    if (g_file_get_contents(json_path, &content, NULL, NULL)) {
        root = cJSON_Parse(content);
        g_free(content);
    }
    if (root) {
        if (cJSON_GetObjectItem(root, stem)) {
            cJSON_DeleteItemFromObject(root, stem);
            char *json_out = cJSON_Print(root);
            if (json_out) {
                g_file_set_contents(json_path, json_out, -1, NULL);
                cJSON_free(json_out);
            }
        }
        cJSON_Delete(root);
    }
    g_free(json_path);
}

typedef struct {
    SvgViewer *viewer;
    char *stem;
    char *svg_path;
    char *png_path;
} DeleteEmblemData;

static void execute_delete_custom_emblem(SvgViewer *viewer, const char *stem, const char *svg_path, const char *png_path) {
    // 1. Delete files on disk
    if (svg_path && *svg_path) g_remove(svg_path);
    if (png_path && *png_path) g_remove(png_path);

    // 2. Remove tag info from custom_svgs/custom_svg_data.json
    remove_custom_svg_tag_data(stem);

    // 3. Invalidate caches
    if (png_path) {
        g_hash_table_remove(viewer->texture_cache, png_path);
    }
    if (stem && g_hash_table_remove(viewer->svg_favs, stem)) {
        save_favorites_to_disk(viewer);
    }

    // 4. Remove from in-memory tags
    g_hash_table_remove(viewer->svg_json, stem);

    // 5. Remove from list store
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(viewer->store));
    for (guint i = 0; i < n_items; i++) {
        EmblemItem *it = (EmblemItem*)g_list_model_get_item(G_LIST_MODEL(viewer->store), i);
        if (it) {
            if (g_strcmp0(it->stem, stem) == 0) {
                g_list_store_remove(viewer->store, i);
                g_object_unref(it);
                break;
            }
            g_object_unref(it);
        }
    }

    // 6. Update filter and count
    gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
    update_count_label(viewer);

    // 7. Toast feedback
    if (viewer->toast_overlay) {
        char *msg = g_strdup_printf("Deleted custom emblem: %s", stem);
        adw_toast_overlay_add_toast(viewer->toast_overlay, adw_toast_new(msg));
        g_free(msg);
    }
}

static void on_delete_dialog_response(GObject *source, GAsyncResult *res, gpointer user_data) {
    DeleteEmblemData *data = (DeleteEmblemData*)user_data;
    const char *resp = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(source), res);
    if (g_strcmp0(resp, "delete") == 0) {
        execute_delete_custom_emblem(data->viewer, data->stem, data->svg_path, data->png_path);
    }
    g_free(data->stem);
    g_free(data->svg_path);
    g_free(data->png_path);
    g_free(data);
}

static void confirm_delete_custom_emblem(SvgViewer *viewer, EmblemItem *item) {
    if (!item || !item->is_custom) return;

    DeleteEmblemData *data = g_new0(DeleteEmblemData, 1);
    data->viewer = viewer;
    data->stem = g_strdup(item->stem);
    data->svg_path = g_strdup(item->svg_path);
    data->png_path = g_strdup(item->png_path);

    char *heading = g_strdup_printf("Delete \"%s\"?", item->stem);
    AdwDialog *dlg = adw_alert_dialog_new("Delete Custom Emblem?",
                                          "Are you sure you want to delete this custom emblem? Its SVG file, thumbnail, and tags will be permanently removed.");
    adw_alert_dialog_set_heading(ADW_ALERT_DIALOG(dlg), heading);
    g_free(heading);

    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "delete", "Delete");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "delete", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "cancel");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dlg), "cancel");

    GtkWidget *parent = viewer->container;
    adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), parent, NULL, on_delete_dialog_response, data);
}

static void on_del_button_clicked(GtkButton *del_btn, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    GtkWidget *overlay = gtk_widget_get_ancestor(GTK_WIDGET(del_btn), GTK_TYPE_OVERLAY);
    if (!overlay) return;

    EmblemItem *item = (EmblemItem*)g_object_get_data(G_OBJECT(overlay), "bound-item");
    if (!item || !item->is_custom) return;

    confirm_delete_custom_emblem(viewer, item);
}

static void on_item_right_clicked(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)n_press; (void)x; (void)y;
    SvgViewer *viewer = (SvgViewer*)user_data;
    GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    if (!widget) return;

    EmblemItem *item = (EmblemItem*)g_object_get_data(G_OBJECT(widget), "bound-item");
    if (!item || !item->is_custom) return;

    confirm_delete_custom_emblem(viewer, item);
}

static void on_factory_setup(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data) {
    (void)factory;
    SvgViewer *viewer = (SvgViewer*)user_data;

    GtkWidget *overlay = gtk_overlay_new();
    gtk_widget_set_size_request(overlay, CELL_WIDTH, CELL_HEIGHT);
    gtk_widget_set_margin_start(overlay, 2);
    gtk_widget_set_margin_end(overlay, 2);
    gtk_widget_set_margin_top(overlay, 2);
    gtk_widget_set_margin_bottom(overlay, 2);

    // Item Button
    GtkWidget *btn = gtk_button_new();
    gtk_widget_add_css_class(btn, "flat");
    gtk_widget_add_css_class(btn, "card");
    gtk_widget_set_size_request(btn, CELL_WIDTH - 4, CELL_HEIGHT - 4);
    gtk_widget_set_cursor_from_name(btn, "pointer");

    GtkWidget *img = gtk_image_new();
    gtk_image_set_pixel_size(GTK_IMAGE(img), THUMBNAIL_PIXEL_SIZE);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_button_set_child(GTK_BUTTON(btn), img);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), btn);

    // Favorite Button
    GtkWidget *fav_btn = gtk_button_new();
    gtk_widget_add_css_class(fav_btn, "flat");
    gtk_widget_set_size_request(fav_btn, 22, 22);
    gtk_widget_set_halign(fav_btn, GTK_ALIGN_END);
    gtk_widget_set_valign(fav_btn, GTK_ALIGN_START);
    gtk_widget_set_margin_end(fav_btn, 2);
    gtk_widget_set_margin_top(fav_btn, 2);
    gtk_widget_set_cursor_from_name(fav_btn, "pointer");
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), fav_btn);

    // Delete Button (for custom emblems only)
    GtkWidget *del_btn = gtk_button_new();
    gtk_widget_add_css_class(del_btn, "flat");
    gtk_widget_add_css_class(del_btn, "destructive-action");
    gtk_widget_set_size_request(del_btn, 22, 22);
    gtk_widget_set_halign(del_btn, GTK_ALIGN_START);
    gtk_widget_set_valign(del_btn, GTK_ALIGN_START);
    gtk_widget_set_margin_start(del_btn, 2);
    gtk_widget_set_margin_top(del_btn, 2);
    gtk_widget_set_cursor_from_name(del_btn, "pointer");
    gtk_button_set_icon_name(GTK_BUTTON(del_btn), "user-trash-symbolic");
    gtk_widget_set_tooltip_text(del_btn, "Delete custom emblem");
    gtk_widget_set_visible(del_btn, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), del_btn);

    // Right-click gesture on overlay
    GtkGesture *right_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
    g_signal_connect(right_click, "released", G_CALLBACK(on_item_right_clicked), viewer);
    gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(right_click));

    g_object_set_data(G_OBJECT(overlay), "item-btn", btn);
    g_object_set_data(G_OBJECT(overlay), "img-widget", img);
    g_object_set_data(G_OBJECT(overlay), "fav-btn", fav_btn);
    g_object_set_data(G_OBJECT(overlay), "del-btn", del_btn);

    g_signal_connect(btn, "clicked", G_CALLBACK(on_item_button_clicked), viewer);
    g_signal_connect(fav_btn, "clicked", G_CALLBACK(on_fav_button_clicked), viewer);
    g_signal_connect(del_btn, "clicked", G_CALLBACK(on_del_button_clicked), viewer);

    gtk_list_item_set_child(list_item, overlay);
}

static void on_factory_bind(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data) {
    (void)factory;
    SvgViewer *viewer = (SvgViewer*)user_data;
    EmblemItem *item = EMBLEM_ITEM(gtk_list_item_get_item(list_item));
    GtkWidget *overlay = gtk_list_item_get_child(list_item);
    if (!item || !overlay) return;

    g_object_set_data(G_OBJECT(overlay), "bound-item", item);

    GtkWidget *btn = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "item-btn"));
    GtkWidget *img = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "img-widget"));
    GtkWidget *fav_btn = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "fav-btn"));
    GtkWidget *del_btn = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "del-btn"));

    // Delete button visible only for custom emblems
    if (del_btn) {
        gtk_widget_set_visible(del_btn, item->is_custom);
    }

    // Lazy Tooltip creation on demand
    if (!item->tooltip) {
        if (item->tags) {
            GString *tip = g_string_new("");
            guint count = 0;
            for (GList *t = item->tags; t != NULL && count < 6; t = t->next, count++) {
                if (count > 0) g_string_append(tip, ", ");
                g_string_append(tip, (const char*)t->data);
            }
            item->tooltip = g_string_free(tip, FALSE);
        } else {
            gchar *readable = g_strdup(item->stem);
            g_strdelimit(readable, "_", ' ');
            item->tooltip = readable;
        }
    }
    gtk_widget_set_tooltip_text(btn, item->tooltip);

    // Favorite Star
    gtk_button_set_child(GTK_BUTTON(fav_btn), gtk_image_new_from_paintable(item->is_fav ? viewer->star_filled : viewer->star_empty));

    // Tag the img with current path
    g_object_set_data_full(G_OBJECT(img), "current_path", g_strdup(item->png_path), g_free);

    // Fast Texture Cache check
    GdkTexture *cached = (GdkTexture*)g_hash_table_lookup(viewer->texture_cache, item->png_path);
    if (cached) {
        gtk_image_set_from_paintable(GTK_IMAGE(img), GDK_PAINTABLE(cached));
    } else {
        gtk_image_set_from_icon_name(GTK_IMAGE(img), "image-loading-symbolic");

        ThumbnailTask *task = g_new0(ThumbnailTask, 1);
        task->viewer = viewer;
        task->is_alive = viewer->is_alive ? g_rc_box_acquire(viewer->is_alive) : NULL;
        task->img = g_object_ref(img);
        task->png_path = g_strdup(item->png_path);
        g_thread_pool_push(viewer->thread_pool, task, NULL);
    }
}

static void on_factory_unbind(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data) {
    (void)factory; (void)user_data;
    GtkWidget *overlay = gtk_list_item_get_child(list_item);
    if (!overlay) return;

    g_object_set_data(G_OBJECT(overlay), "bound-item", NULL);

    GtkWidget *del_btn = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "del-btn"));
    if (del_btn) {
        gtk_widget_set_visible(del_btn, FALSE);
    }

    GtkWidget *img = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "img-widget"));
    if (img) {
        g_object_set_data(G_OBJECT(img), "current_path", NULL);
        gtk_image_clear(GTK_IMAGE(img));
    }
}

/* =========================================================================
 * Search & Controls Events
 * ========================================================================= */

static void on_search_changed(GtkSearchEntry *entry, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
    g_free(viewer->current_search);
    if (text && *text) {
        viewer->current_search = g_ascii_strdown(text, -1);
        g_strstrip(viewer->current_search);
    } else {
        viewer->current_search = NULL;
    }
    gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
    update_count_label(viewer);
}

static void on_favs_toggled(GtkSwitch *sw, GParamSpec *pspec, gpointer user_data) {
    (void)sw; (void)pspec;
    SvgViewer *viewer = (SvgViewer*)user_data;
    gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
    update_count_label(viewer);
}

static void on_toggle_drawer_clicked(GtkButton *btn, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    gboolean is_visible = gtk_widget_get_visible(viewer->scrolled_window);
    gtk_widget_set_visible(viewer->scrolled_window, !is_visible);
    gtk_button_set_icon_name(btn, !is_visible ? "pan-down-symbolic" : "pan-up-symbolic");
}

/* =========================================================================
 * Custom Emblem Import
 * ========================================================================= */

typedef struct {
    SvgViewer *viewer;
    GPtrArray *source_paths;
    GtkWidget *dialog;
    GtkWidget *merge_check;
    GtkWidget *tags_entry;
} CustomEmblemDialogData;

static void free_custom_emblem_dialog_data(gpointer data) {
    CustomEmblemDialogData *d = (CustomEmblemDialogData*)data;
    if (!d) return;
    if (d->source_paths) g_ptr_array_unref(d->source_paths);
    g_free(d);
}

static GList* parse_tags_list(const char *tags_str) {
    GList *tag_list = NULL;
    if (tags_str && *tags_str) {
        gchar **tokens = g_strsplit(tags_str, ",", -1);
        for (int i = 0; tokens && tokens[i] != NULL; i++) {
            gchar *t = tokens[i];
            g_strstrip(t);
            if (*t) {
                gchar *lower = g_ascii_strdown(t, -1);
                gboolean found = FALSE;
                for (GList *l = tag_list; l != NULL; l = l->next) {
                    if (g_strcmp0((const char*)l->data, lower) == 0) {
                        found = TRUE;
                        break;
                    }
                }
                if (!found) {
                    tag_list = g_list_append(tag_list, lower);
                } else {
                    g_free(lower);
                }
            }
        }
        g_strfreev(tokens);
    }
    return tag_list;
}

static void update_json_root_tag_data(cJSON *root, const char *stem, GList *tag_list) {
    if (!root || !stem) return;
    if (cJSON_GetObjectItem(root, stem)) {
        cJSON_DeleteItemFromObject(root, stem);
    }
    cJSON *stem_obj = cJSON_CreateObject();
    cJSON *arr = cJSON_CreateArray();
    for (GList *l = tag_list; l != NULL; l = l->next) {
        cJSON_AddItemToArray(arr, cJSON_CreateString((const char*)l->data));
    }
    cJSON_AddItemToObject(stem_obj, "tags", arr);
    cJSON_AddItemToObject(root, stem, stem_obj);
}

static gboolean process_single_custom_svg(SvgViewer *viewer,
                                          const char *source_path,
                                          gboolean merge_colors,
                                          const char *tags_str,
                                          cJSON *json_root,
                                          char **out_basename) {
    char *basename = g_path_get_basename(source_path);
    char *stem = g_strdup(basename);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';

    gchar *custom_svgs_dir = path_get_custom_svgs_dir();
    gchar *custom_pngs_dir = path_get_custom_svgs_pngs_dir();

    char *dest_svg = g_build_filename(custom_svgs_dir, basename, NULL);
    gchar *png_name = g_strdup_printf("%s.png", stem);
    char *dest_png = g_build_filename(custom_pngs_dir, png_name, NULL);
    g_free(png_name);
    g_free(custom_svgs_dir);
    g_free(custom_pngs_dir);

    // Read source SVG
    gchar *raw_svg = NULL;
    gsize raw_len = 0;
    GError *err = NULL;
    if (!g_file_get_contents(source_path, &raw_svg, &raw_len, &err)) {
        if (err) g_error_free(err);
        if (out_basename) *out_basename = basename;
        else g_free(basename);
        g_free(stem);
        g_free(dest_svg);
        g_free(dest_png);
        return FALSE;
    }

    // Tag SVG colors based on merge_colors setting
    double threshold = merge_colors ? COLOR_CLUSTER_THRESHOLD : 2.0;
    gchar *tagged = tag_svg_colors(raw_svg, raw_len, threshold);
    const gchar *final_svg = tagged ? tagged : raw_svg;
    g_file_set_contents(dest_svg, final_svg, -1, NULL);
    if (tagged) g_free(tagged);
    g_free(raw_svg);

    // Rasterize thumbnail to PNG
    RsvgHandle *h = rsvg_handle_new_from_file(dest_svg, NULL);
    if (h) {
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 100, 100);
        cairo_t *cr = cairo_create(surf);
        double w = 100.0, height = 100.0;
        rsvg_handle_get_intrinsic_size_in_pixels(h, &w, &height);
        if (w <= 0.0 || height <= 0.0) {
            w = 100.0;
            height = 100.0;
        }
        double scale = 100.0 / fmax(w, height);
        double ox = (100.0 - w * scale) / 2.0;
        double oy = (100.0 - height * scale) / 2.0;
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, scale, scale);
        RsvgRectangle vp = { 0, 0, w, height };
        rsvg_handle_render_document(h, cr, &vp, NULL);
        cairo_surface_write_to_png(surf, dest_png);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        g_object_unref(h);
    }

    // Parse fresh tag list for this emblem
    GList *tag_list = parse_tags_list(tags_str);

    // Update JSON root in memory (persisted once at end of batch)
    update_json_root_tag_data(json_root, stem, tag_list);

    // Remove existing item from viewer->store if replacing
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(viewer->store));
    for (guint i = 0; i < n_items; i++) {
        EmblemItem *existing = (EmblemItem*)g_list_model_get_item(G_LIST_MODEL(viewer->store), i);
        if (existing) {
            if (g_strcmp0(existing->stem, stem) == 0) {
                g_list_store_remove(viewer->store, i);
                g_object_unref(existing);
                break;
            }
            g_object_unref(existing);
        }
    }

    // Update in-memory viewer->svg_json
    g_hash_table_remove(viewer->svg_json, stem);
    g_hash_table_insert(viewer->svg_json, g_strdup(stem), tag_list);

    // Invalidate cached texture if any
    g_hash_table_remove(viewer->texture_cache, dest_png);

    GList *tags_ref = (GList*)g_hash_table_lookup(viewer->svg_json, stem);
    gboolean is_fav = GPOINTER_TO_INT(g_hash_table_lookup(viewer->svg_favs, stem));
    EmblemItem *new_item = emblem_item_new(stem, dest_png, dest_svg, NULL, tags_ref, is_fav, TRUE);
    g_list_store_insert(viewer->store, 0, new_item);
    g_object_unref(new_item);

    if (out_basename) *out_basename = basename;
    else g_free(basename);
    g_free(stem);
    g_free(dest_svg);
    g_free(dest_png);
    return TRUE;
}

static void process_custom_svgs_batch(SvgViewer *viewer,
                                      GPtrArray *source_paths,
                                      gboolean merge_colors,
                                      const char *tags_str) {
    if (!viewer || !source_paths || source_paths->len == 0) return;

    gchar *json_path = path_get_custom_svgs_json_path();
    cJSON *json_root = NULL;
    gchar *content = NULL;
    if (g_file_get_contents(json_path, &content, NULL, NULL)) {
        json_root = cJSON_Parse(content);
        g_free(content);
    }
    if (!json_root) {
        json_root = cJSON_CreateObject();
    }

    guint imported = 0;
    guint failed = 0;
    char *single_basename = NULL;

    // Insert in reverse order so imported emblems appear in selection order at the top
    for (gint i = (gint)source_paths->len - 1; i >= 0; i--) {
        const char *path = (const char*)g_ptr_array_index(source_paths, i);
        char *bname = NULL;
        if (process_single_custom_svg(viewer, path, merge_colors, tags_str, json_root, &bname)) {
            imported++;
        } else {
            failed++;
        }
        if (source_paths->len == 1) {
            single_basename = bname;
        } else {
            g_free(bname);
        }
    }

    if (imported > 0) {
        char *json_out = cJSON_Print(json_root);
        if (json_out) {
            g_file_set_contents(json_path, json_out, -1, NULL);
            cJSON_free(json_out);
        }
        gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
        update_count_label(viewer);
    }

    cJSON_Delete(json_root);
    g_free(json_path);

    if (viewer->toast_overlay) {
        gchar *msg = NULL;
        if (source_paths->len == 1) {
            if (imported == 1) {
                msg = g_strdup_printf("Added custom emblem: %s", single_basename ? single_basename : "emblem");
            } else {
                msg = g_strdup_printf("Failed to read SVG: %s", single_basename ? single_basename : "file");
            }
        } else if (imported > 0 && failed == 0) {
            msg = g_strdup_printf("Added %u custom emblems", imported);
        } else if (imported > 0 && failed > 0) {
            msg = g_strdup_printf("Added %u custom emblems (%u failed)", imported, failed);
        } else {
            msg = g_strdup("Failed to import selected SVGs");
        }
        adw_toast_overlay_add_toast(viewer->toast_overlay, adw_toast_new(msg));
        g_free(msg);
    }

    g_free(single_basename);
}

static void on_dialog_add_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    CustomEmblemDialogData *data = (CustomEmblemDialogData*)user_data;
    if (!data || !data->dialog) return;

    gboolean merge_similar = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->merge_check));
    const char *tags_text = gtk_editable_get_text(GTK_EDITABLE(data->tags_entry));

    SvgViewer *viewer = data->viewer;
    GPtrArray *paths_ref = data->source_paths ? g_ptr_array_ref(data->source_paths) : NULL;
    char *tags_copy = g_strdup(tags_text ? tags_text : "");
    GtkWidget *dlg = data->dialog;
    data->dialog = NULL;

    gtk_window_destroy(GTK_WINDOW(dlg));

    if (paths_ref) {
        process_custom_svgs_batch(viewer, paths_ref, merge_similar, tags_copy);
        g_ptr_array_unref(paths_ref);
    }
    g_free(tags_copy);
}

static void on_dialog_cancel_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    CustomEmblemDialogData *data = (CustomEmblemDialogData*)user_data;
    if (!data || !data->dialog) return;

    GtkWidget *dlg = data->dialog;
    data->dialog = NULL;
    gtk_window_destroy(GTK_WINDOW(dlg));
}

static gboolean on_dialog_key_pressed(GtkEventControllerKey *controller,
                                      guint keyval,
                                      guint keycode,
                                      GdkModifierType state,
                                      gpointer user_data) {
    (void)controller; (void)keycode; (void)state;
    CustomEmblemDialogData *data = (CustomEmblemDialogData*)user_data;
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        on_dialog_add_clicked(NULL, data);
        return GDK_EVENT_STOP;
    } else if (keyval == GDK_KEY_Escape) {
        on_dialog_cancel_clicked(NULL, data);
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

static GdkPaintable* render_preview_paintable(GPtrArray *source_paths) {
    if (!source_paths || source_paths->len == 0) return NULL;
    const int sz = 100;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sz, sz);
    cairo_t *cr = cairo_create(surf);
    gboolean drew_any = FALSE;

    if (source_paths->len == 1) {
        const char *path = (const char*)g_ptr_array_index(source_paths, 0);
        RsvgHandle *h = rsvg_handle_new_from_file(path, NULL);
        if (h) {
            double pw = 64.0, ph = 64.0;
            rsvg_handle_get_intrinsic_size_in_pixels(h, &pw, &ph);
            if (pw <= 0.0 || ph <= 0.0) { pw = 64.0; ph = 64.0; }
            double scale = (double)sz / fmax(pw, ph);
            double ox = (sz - pw * scale) / 2.0;
            double oy = (sz - ph * scale) / 2.0;
            cairo_save(cr);
            cairo_translate(cr, ox, oy);
            cairo_scale(cr, scale, scale);
            RsvgRectangle vp = { 0, 0, pw, ph };
            rsvg_handle_render_document(h, cr, &vp, NULL);
            cairo_restore(cr);
            g_object_unref(h);
            drew_any = TRUE;
        }
    } else {
        // Render a crisp 2x2 preview collage of up to the first 4 selected SVGs
        guint preview_count = MIN(source_paths->len, 4);
        const double cell = 46.0;
        const double gap = 4.0;
        const double pad = 2.0;
        for (guint i = 0; i < preview_count; i++) {
            const char *path = (const char*)g_ptr_array_index(source_paths, i);
            RsvgHandle *h = rsvg_handle_new_from_file(path, NULL);
            if (!h) continue;
            double pw = 64.0, ph = 64.0;
            rsvg_handle_get_intrinsic_size_in_pixels(h, &pw, &ph);
            if (pw <= 0.0 || ph <= 0.0) { pw = 64.0; ph = 64.0; }
            double scale = cell / fmax(pw, ph);
            double cx = pad + (i % 2) * (cell + gap) + (cell - pw * scale) / 2.0;
            double cy = pad + (i / 2) * (cell + gap) + (cell - ph * scale) / 2.0;
            cairo_save(cr);
            cairo_translate(cr, cx, cy);
            cairo_scale(cr, scale, scale);
            RsvgRectangle vp = { 0, 0, pw, ph };
            rsvg_handle_render_document(h, cr, &vp, NULL);
            cairo_restore(cr);
            g_object_unref(h);
            drew_any = TRUE;
        }
    }

    cairo_destroy(cr);
    cairo_surface_flush(surf);

    GdkPaintable *paintable = NULL;
    if (drew_any) {
        int stride = cairo_image_surface_get_stride(surf);
        GBytes *bytes = g_bytes_new(cairo_image_surface_get_data(surf), stride * sz);
        GdkTexture *tex = gdk_memory_texture_new(sz, sz, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes, stride);
        g_bytes_unref(bytes);
        if (tex) paintable = GDK_PAINTABLE(tex);
    }
    cairo_surface_destroy(surf);
    return paintable;
}

static void show_custom_emblem_dialog(SvgViewer *viewer, GPtrArray *source_paths) {
    if (!source_paths || source_paths->len == 0) return;
    guint count = source_paths->len;
    gboolean is_bulk = (count > 1);

    GtkRoot *root = gtk_widget_get_root(viewer->container);
    GtkWindow *parent_win = GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL;

    gchar *win_title = is_bulk
        ? g_strdup_printf("Add %u Custom Emblems", count)
        : g_strdup("Add Custom Emblem");

    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), win_title);
    if (parent_win) {
        gtk_window_set_transient_for(GTK_WINDOW(dialog), parent_win);
    }
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 440, -1);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);

    CustomEmblemDialogData *data = g_new0(CustomEmblemDialogData, 1);
    data->viewer = viewer;
    data->source_paths = g_ptr_array_ref(source_paths);
    data->dialog = dialog;

    g_object_set_data_full(G_OBJECT(dialog), "custom-dialog-data", data, free_custom_emblem_dialog_data);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_top(main_box, 20);
    gtk_widget_set_margin_bottom(main_box, 20);
    gtk_widget_set_margin_start(main_box, 22);
    gtk_widget_set_margin_end(main_box, 22);
    gtk_window_set_child(GTK_WINDOW(dialog), main_box);

    // Header with thumbnail (single or 2x2 collage) & title
    GtkWidget *header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_valign(header_box, GTK_ALIGN_CENTER);

    GtkWidget *preview_img = NULL;
    GdkPaintable *preview_paintable = render_preview_paintable(source_paths);
    if (preview_paintable) {
        preview_img = gtk_image_new_from_paintable(preview_paintable);
        g_object_unref(preview_paintable);
    } else {
        preview_img = gtk_image_new_from_icon_name("image-x-generic-symbolic");
    }
    gtk_image_set_pixel_size(GTK_IMAGE(preview_img), 50);

    GtkWidget *icon_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(icon_card, "card");
    gtk_widget_set_size_request(icon_card, 56, 56);
    gtk_widget_set_valign(icon_card, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(icon_card, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(icon_card), preview_img);
    gtk_box_append(GTK_BOX(header_box), icon_card);

    GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_valign(title_box, GTK_ALIGN_CENTER);

    GtkWidget *title_lbl = gtk_label_new(win_title);
    gtk_widget_add_css_class(title_lbl, "title-4");
    gtk_widget_set_halign(title_lbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(title_box), title_lbl);
    g_free(win_title);

    gchar *subtitle = NULL;
    if (is_bulk) {
        subtitle = g_strdup_printf("%u SVG files selected — shared settings below apply to all.", count);
    } else {
        subtitle = g_path_get_basename((const char*)g_ptr_array_index(source_paths, 0));
    }
    GtkWidget *file_lbl = gtk_label_new(subtitle);
    gtk_widget_add_css_class(file_lbl, "dim-label");
    gtk_label_set_ellipsize(GTK_LABEL(file_lbl), PANGO_ELLIPSIZE_MIDDLE);
    gtk_widget_set_halign(file_lbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(title_box), file_lbl);
    g_free(subtitle);

    gtk_box_append(GTK_BOX(header_box), title_box);
    gtk_box_append(GTK_BOX(main_box), header_box);

    // Compact scrollable list of selected filenames for bulk imports
    if (is_bulk) {
        GtkWidget *list_scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(list_scroll), TRUE);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(list_scroll), 108);
        gtk_widget_add_css_class(list_scroll, "card");

        GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_margin_top(list_box, 8);
        gtk_widget_set_margin_bottom(list_box, 8);
        gtk_widget_set_margin_start(list_box, 10);
        gtk_widget_set_margin_end(list_box, 10);

        for (guint i = 0; i < count; i++) {
            char *bname = g_path_get_basename((const char*)g_ptr_array_index(source_paths, i));
            GtkWidget *row_lbl = gtk_label_new(bname);
            gtk_widget_add_css_class(row_lbl, "caption");
            gtk_widget_add_css_class(row_lbl, "dim-label");
            gtk_label_set_ellipsize(GTK_LABEL(row_lbl), PANGO_ELLIPSIZE_MIDDLE);
            gtk_widget_set_halign(row_lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(list_box), row_lbl);
            g_free(bname);
        }

        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(list_scroll), list_box);
        gtk_box_append(GTK_BOX(main_box), list_scroll);
    }

    gtk_box_append(GTK_BOX(main_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    // Option 1: Merge similar colors checkbox
    GtkWidget *merge_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    data->merge_check = gtk_check_button_new_with_label("Merge similar colors");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->merge_check), TRUE);
    gtk_box_append(GTK_BOX(merge_box), data->merge_check);

    GtkWidget *merge_desc = gtk_label_new(
        "Combines subtle variations into unified color groups. Uncheck to keep every distinct shade separate.");
    gtk_widget_add_css_class(merge_desc, "dim-label");
    gtk_widget_add_css_class(merge_desc, "caption");
    gtk_label_set_wrap(GTK_LABEL(merge_desc), TRUE);
    gtk_widget_set_halign(merge_desc, GTK_ALIGN_START);
    gtk_label_set_xalign(GTK_LABEL(merge_desc), 0.0);
    gtk_box_append(GTK_BOX(merge_box), merge_desc);
    gtk_box_append(GTK_BOX(main_box), merge_box);

    // Option 2: Tags entry
    GtkWidget *tags_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *tags_lbl = gtk_label_new(is_bulk ? "Shared Tags" : "Tags");
    gtk_widget_add_css_class(tags_lbl, "heading");
    gtk_widget_set_halign(tags_lbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(tags_box), tags_lbl);

    data->tags_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->tags_entry),
        is_bulk ? "e.g. hytale, faction, emblem" : "e.g. bird, animal, eagle");
    gtk_box_append(GTK_BOX(tags_box), data->tags_entry);

    gchar *tags_desc_str = is_bulk
        ? g_strdup_printf("Applied to all %u emblems. Separate tags with commas so you can find them via the search bar.", count)
        : g_strdup("Separate tags with commas so you can find this emblem via the search bar.");
    GtkWidget *tags_desc = gtk_label_new(tags_desc_str);
    g_free(tags_desc_str);
    gtk_widget_add_css_class(tags_desc, "dim-label");
    gtk_widget_add_css_class(tags_desc, "caption");
    gtk_label_set_wrap(GTK_LABEL(tags_desc), TRUE);
    gtk_widget_set_halign(tags_desc, GTK_ALIGN_START);
    gtk_label_set_xalign(GTK_LABEL(tags_desc), 0.0);
    gtk_box_append(GTK_BOX(tags_box), tags_desc);
    gtk_box_append(GTK_BOX(main_box), tags_box);

    // Action buttons
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    gtk_widget_set_margin_top(btn_box, 8);

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_dialog_cancel_clicked), data);
    gtk_box_append(GTK_BOX(btn_box), cancel_btn);

    gchar *add_lbl = is_bulk
        ? g_strdup_printf("Add %u Emblems", count)
        : g_strdup("Add Emblem");
    GtkWidget *add_btn = gtk_button_new_with_label(add_lbl);
    g_free(add_lbl);
    gtk_widget_add_css_class(add_btn, "suggested-action");
    g_signal_connect(add_btn, "clicked", G_CALLBACK(on_dialog_add_clicked), data);
    gtk_box_append(GTK_BOX(btn_box), add_btn);

    gtk_box_append(GTK_BOX(main_box), btn_box);

    // Keyboard controller for Enter and Escape
    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_dialog_key_pressed), data);
    gtk_widget_add_controller(dialog, key_ctrl);

    gtk_window_present(GTK_WINDOW(dialog));
}

static void on_custom_files_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    SvgViewer *viewer = (SvgViewer*)user_data;
    GError *error = NULL;
    GListModel *files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(source), res, &error);
    if (!files) {
        if (error) g_error_free(error);
        return;
    }

    GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
    guint n = g_list_model_get_n_items(files);
    for (guint i = 0; i < n; i++) {
        GFile *file = G_FILE(g_list_model_get_item(files, i));
        if (file) {
            char *path = g_file_get_path(file);
            if (path) {
                g_ptr_array_add(paths, path);
            }
            g_object_unref(file);
        }
    }
    g_object_unref(files);

    if (paths->len > 0) {
        show_custom_emblem_dialog(viewer, paths);
    }
    g_ptr_array_unref(paths);
}

static void on_add_custom_svg_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    SvgViewer *viewer = (SvgViewer*)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Select Custom SVG Emblem(s)");

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "SVG files (*.svg)");
    gtk_file_filter_add_pattern(filter, "*.svg");

    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    g_object_unref(filter);

    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    g_object_unref(filters);

    GtkRoot *root = gtk_widget_get_root(viewer->container);
    gtk_file_dialog_open_multiple(dialog, GTK_WINDOW(root), NULL, on_custom_files_chosen, viewer);
    g_object_unref(dialog);
}

/* =========================================================================
 * Scanning & Loading Emblems
 * ========================================================================= */

static void scan_and_add_folder_to_array(SvgViewer *viewer, const char *dir_path, const char *svg_dir_path, GPtrArray *items_array, gboolean is_custom) {
    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (!dir) return;

    GPtrArray *files = g_ptr_array_sized_new(6000);
    const gchar *entry;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (g_str_has_suffix(entry, ".png")) {
            g_ptr_array_add(files, g_strdup(entry));
        }
    }
    g_dir_close(dir);

    g_ptr_array_sort(files, (GCompareFunc)g_strcmp0);

    for (guint i = 0; i < files->len; i++) {
        const char *filename = (const char*)files->pdata[i];
        gchar *stem = g_strdup(filename);
        gchar *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        gchar *full_png = g_build_filename(dir_path, filename, NULL);
        gchar *svg_fname = g_strdup_printf("%s.svg", stem);
        gchar *full_svg = g_build_filename(svg_dir_path, svg_fname, NULL);
        g_free(svg_fname);

        GList *tags = (GList*)g_hash_table_lookup(viewer->svg_json, stem);
        gboolean is_fav = GPOINTER_TO_INT(g_hash_table_lookup(viewer->svg_favs, stem));

        EmblemItem *item = emblem_item_new(stem, full_png, full_svg, NULL, tags, is_fav, is_custom);
        g_ptr_array_add(items_array, item);

        g_free(stem);
        g_free(full_png);
        g_free(full_svg);
    }

    g_ptr_array_free(files, TRUE);
}

void svg_viewer_reload(SvgViewer *viewer) {
    load_favorites_from_disk(viewer);
    // Clear store before clearing viewer->svg_json so no EmblemItem ever holds a freed tag GList*
    g_list_store_remove_all(viewer->store);
    g_hash_table_remove_all(viewer->svg_json);

    gchar *svg_data_json = path_get_asset_path("SVGs/svg_data.json");
    load_json_tags(viewer, svg_data_json);
    g_free(svg_data_json);

    gchar *custom_json_path = path_get_custom_svgs_json_path();
    load_json_tags(viewer, custom_json_path);
    g_free(custom_json_path);

    GPtrArray *items = g_ptr_array_new();

    gchar *custom_pngs = path_get_custom_svgs_pngs_dir();
    gchar *custom_svgs = path_get_custom_svgs_dir();
    scan_and_add_folder_to_array(viewer, custom_pngs, custom_svgs, items, TRUE);
    g_free(custom_pngs);
    g_free(custom_svgs);

    gchar *svgs_pngs = path_get_asset_path("SVGs_pngs");
    gchar *svgs = path_get_asset_path("SVGs");
    scan_and_add_folder_to_array(viewer, svgs_pngs, svgs, items, FALSE);
    g_free(svgs_pngs);
    g_free(svgs);

    // Fast atomic insertion of all items in one operation
    if (items->len > 0) {
        g_list_store_splice(viewer->store, 0, 0, (gpointer*)items->pdata, items->len);
    }

    for (guint i = 0; i < items->len; i++) {
        g_object_unref(items->pdata[i]);
    }
    g_ptr_array_free(items, TRUE);

    gtk_filter_changed(GTK_FILTER(viewer->custom_filter), GTK_FILTER_CHANGE_DIFFERENT);
    update_count_label(viewer);
}

static GdkPaintable* create_fallback_star_paintable(gboolean filled, int size) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surf);

    double cx = size / 2.0;
    double cy = size / 2.0;
    double r_out = size * 0.44;
    double r_in = r_out * 0.42;
    cairo_new_path(cr);
    for (int i = 0; i < 5; i++) {
        double angle_out = -M_PI_2 + i * (2.0 * M_PI / 5.0);
        double angle_in = angle_out + (M_PI / 5.0);
        double x_out = cx + r_out * cos(angle_out);
        double y_out = cy + r_out * sin(angle_out);
        double x_in = cx + r_in * cos(angle_in);
        double y_in = cy + r_in * sin(angle_in);
        if (i == 0) cairo_move_to(cr, x_out, y_out);
        else cairo_line_to(cr, x_out, y_out);
        cairo_line_to(cr, x_in, y_in);
    }
    cairo_close_path(cr);

    if (filled) {
        cairo_set_source_rgb(cr, 0.933, 0.875, 0.165); // #eedf2a golden yellow
        cairo_fill_preserve(cr);
    }
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, size * 0.08);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke(cr);
    cairo_destroy(cr);

    cairo_surface_flush(surf);
    int stride = cairo_image_surface_get_stride(surf);
    guchar *data = cairo_image_surface_get_data(surf);
    GBytes *bytes = g_bytes_new(data, stride * size);
    GdkTexture *tex = gdk_memory_texture_new(size, size, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes, stride);
    g_bytes_unref(bytes);
    cairo_surface_destroy(surf);
    return tex ? GDK_PAINTABLE(tex) : NULL;
}

GdkPaintable* svg_viewer_load_star_paintable(const char *png_rel_path, const char *svg_rel_path, gboolean filled, int target_size) {
    // 1. Try PNG first (native GdkPixbuf loader, works on all platforms without external SVG loader modules)
    gchar *png_path = path_get_asset_path(png_rel_path);
    if (png_path && g_file_test(png_path, G_FILE_TEST_EXISTS)) {
        GError *err = NULL;
        GdkTexture *tex = gdk_texture_new_from_filename(png_path, &err);
        g_free(png_path);
        if (tex) return GDK_PAINTABLE(tex);
        if (err) g_error_free(err);
    } else {
        g_free(png_path);
    }

    // 2. Try rendering SVG directly using librsvg + Cairo in-memory
    gchar *svg_path = path_get_asset_path(svg_rel_path);
    if (svg_path && g_file_test(svg_path, G_FILE_TEST_EXISTS)) {
        GError *err = NULL;
        RsvgHandle *h = rsvg_handle_new_from_file(svg_path, &err);
        if (h) {
            double w = (double)target_size, height = (double)target_size;
            rsvg_handle_get_intrinsic_size_in_pixels(h, &w, &height);
            if (w <= 0.0 || height <= 0.0) {
                w = (double)target_size;
                height = (double)target_size;
            }
            int out_w = target_size;
            int out_h = target_size;
            double scale = (double)target_size / fmax(w, height);

            cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, out_w, out_h);
            cairo_t *cr = cairo_create(surf);
            cairo_scale(cr, scale, scale);
            RsvgRectangle vp = { 0, 0, w, height };
            rsvg_handle_render_document(h, cr, &vp, NULL);
            cairo_destroy(cr);

            cairo_surface_flush(surf);
            int stride = cairo_image_surface_get_stride(surf);
            guchar *data = cairo_image_surface_get_data(surf);
            GBytes *bytes = g_bytes_new(data, stride * out_h);
            GdkTexture *tex = gdk_memory_texture_new(out_w, out_h, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes, stride);
            g_bytes_unref(bytes);
            cairo_surface_destroy(surf);
            g_object_unref(h);
            g_free(svg_path);
            if (tex) return GDK_PAINTABLE(tex);
        } else {
            if (err) g_error_free(err);
        }
        g_free(svg_path);
    } else {
        g_free(svg_path);
    }

    // 3. Fallback: Draw vector star directly with Cairo
    return create_fallback_star_paintable(filled, target_size);
}

/* =========================================================================
 * Constructor & Destructor
 * ========================================================================= */

SvgViewer* svg_viewer_new(SvgSelectedCallback on_selected, AdwToastOverlay *toast_overlay, gpointer user_data) {
    SvgViewer *viewer = g_new0(SvgViewer, 1);
    viewer->on_svg_selected = on_selected;
    viewer->toast_overlay = toast_overlay;
    viewer->callback_user_data = user_data;

    viewer->svg_favs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    viewer->svg_json = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_tag_list);
    viewer->texture_cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)g_object_unref);

    // Star icons (PNG -> SVG in-memory render -> Cairo vector fallback)
    viewer->star_empty = svg_viewer_load_star_paintable("icons/star.png", "icons/star.svg", FALSE, 128);
    viewer->star_filled = svg_viewer_load_star_paintable("icons/star_filled.png", "icons/star_filled.svg", TRUE, 128);

    viewer->is_alive = g_rc_box_new0(gboolean);
    *viewer->is_alive = TRUE;

    viewer->thread_pool = g_thread_pool_new(load_thumbnail_worker, NULL, 4, FALSE, NULL);

    viewer->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Separator above emblem drawer
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_append(GTK_BOX(viewer->container), sep);

    // Controls Bar
    GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(controls, 12);
    gtk_widget_set_margin_end(controls, 12);
    gtk_widget_set_margin_top(controls, 6);
    gtk_widget_set_margin_bottom(controls, 6);
    gtk_box_append(GTK_BOX(viewer->container), controls);

    // Collapse / Expand toggle button
    GtkWidget *toggle_drawer_btn = gtk_button_new_from_icon_name("pan-down-symbolic");
    gtk_widget_set_tooltip_text(toggle_drawer_btn, "Toggle Emblem Shelf");
    gtk_widget_add_css_class(toggle_drawer_btn, "flat");
    gtk_widget_set_valign(toggle_drawer_btn, GTK_ALIGN_CENTER);
    g_signal_connect(toggle_drawer_btn, "clicked", G_CALLBACK(on_toggle_drawer_clicked), viewer);
    gtk_box_append(GTK_BOX(controls), toggle_drawer_btn);

    // Favorites Switch with Star Icon
    GtkWidget *fav_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(fav_box, GTK_ALIGN_CENTER);
    if (viewer->star_filled) {
        GtkWidget *fav_icon = gtk_image_new_from_paintable(viewer->star_filled);
        gtk_widget_set_size_request(fav_icon, 18, 18);
        gtk_box_append(GTK_BOX(fav_box), fav_icon);
    }
    viewer->toggle_favs = gtk_switch_new();
    gtk_widget_set_tooltip_text(viewer->toggle_favs, "Show Favorites Only");
    gtk_widget_set_valign(viewer->toggle_favs, GTK_ALIGN_CENTER);
    g_signal_connect(viewer->toggle_favs, "notify::active", G_CALLBACK(on_favs_toggled), viewer);
    gtk_box_append(GTK_BOX(fav_box), viewer->toggle_favs);
    gtk_box_append(GTK_BOX(controls), fav_box);

    // Search Entry
    viewer->search_entry = gtk_search_entry_new();
    gtk_widget_set_hexpand(viewer->search_entry, TRUE);
    gtk_widget_set_valign(viewer->search_entry, GTK_ALIGN_CENTER);
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(viewer->search_entry), "Search emblems (e.g. crown, star, eagle)...");
    g_signal_connect(viewer->search_entry, "search-changed", G_CALLBACK(on_search_changed), viewer);
    gtk_box_append(GTK_BOX(controls), viewer->search_entry);

    // Count Label
    viewer->count_label = gtk_label_new("");
    gtk_widget_add_css_class(viewer->count_label, "dim-label");
    gtk_widget_add_css_class(viewer->count_label, "caption");
    gtk_widget_set_valign(viewer->count_label, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(controls), viewer->count_label);

    // Add Custom SVG Button
    GtkWidget *add_btn = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_set_tooltip_text(add_btn, "Import Custom SVG Emblem(s)");
    gtk_widget_add_css_class(add_btn, "flat");
    gtk_widget_set_valign(add_btn, GTK_ALIGN_CENTER);
    g_signal_connect(add_btn, "clicked", G_CALLBACK(on_add_custom_svg_clicked), viewer);
    gtk_box_append(GTK_BOX(controls), add_btn);

    // List Model Pipeline: GListStore -> GtkFilterListModel -> GtkNoSelection
    viewer->store = g_list_store_new(TYPE_EMBLEM_ITEM);
    viewer->custom_filter = gtk_custom_filter_new(emblem_filter_func, viewer, NULL);
    viewer->filter_model = gtk_filter_list_model_new(G_LIST_MODEL(viewer->store), GTK_FILTER(viewer->custom_filter));
    viewer->selection_model = gtk_no_selection_new(G_LIST_MODEL(viewer->filter_model));

    // SignalListItemFactory
    GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
    g_signal_connect(factory, "setup", G_CALLBACK(on_factory_setup), viewer);
    g_signal_connect(factory, "bind", G_CALLBACK(on_factory_bind), viewer);
    g_signal_connect(factory, "unbind", G_CALLBACK(on_factory_unbind), viewer);

    // Virtualized GtkGridView
    viewer->grid_view = gtk_grid_view_new(GTK_SELECTION_MODEL(viewer->selection_model), factory);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(viewer->grid_view), GTK_ORIENTATION_HORIZONTAL);
    gtk_grid_view_set_min_columns(GTK_GRID_VIEW(viewer->grid_view), 2);
    gtk_grid_view_set_max_columns(GTK_GRID_VIEW(viewer->grid_view), 2);
    gtk_grid_view_set_enable_rubberband(GTK_GRID_VIEW(viewer->grid_view), FALSE);

    // Scrolled Window (2-row horizontal shelf)
    viewer->scrolled_window = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(viewer->scrolled_window), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(viewer->scrolled_window, -1, 168);
    gtk_widget_set_vexpand(viewer->scrolled_window, FALSE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(viewer->scrolled_window), viewer->grid_view);

    gtk_box_append(GTK_BOX(viewer->container), viewer->scrolled_window);

    svg_viewer_reload(viewer);

    return viewer;
}

void svg_viewer_free(SvgViewer *viewer) {
    if (!viewer) return;
    if (viewer->is_alive) {
        *viewer->is_alive = FALSE;
    }
    viewer->cancel_loading = TRUE;
    g_thread_pool_free(viewer->thread_pool, TRUE, FALSE);

    if (viewer->is_alive) {
        g_rc_box_release(viewer->is_alive);
        viewer->is_alive = NULL;
    }

    g_hash_table_destroy(viewer->texture_cache);
    g_hash_table_destroy(viewer->svg_favs);
    g_hash_table_destroy(viewer->svg_json);

    g_free(viewer->current_search);

    if (viewer->star_empty) g_object_unref(viewer->star_empty);
    if (viewer->star_filled) g_object_unref(viewer->star_filled);

    g_free(viewer);
}

GtkWidget* svg_viewer_get_widget(SvgViewer *viewer) {
    return viewer ? viewer->container : NULL;
}
