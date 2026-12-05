#pragma once

#include <gtk/gtk.h>
#include <adwaita.h>

G_BEGIN_DECLS

typedef struct _SvgViewer SvgViewer;

typedef void (*SvgSelectedCallback)(const char *svg_file_path, gpointer user_data);

struct _SvgViewer {
    GtkWidget *container;
    GtkWidget *search_entry;
    GtkWidget *toggle_favs;
    GtkWidget *count_label;
    GtkWidget *grid_view;
    GtkWidget *scrolled_window;
    AdwToastOverlay *toast_overlay;

    GListStore *store;
    GtkCustomFilter *custom_filter;
    GtkFilterListModel *filter_model;
    GtkNoSelection *selection_model;

    GHashTable *svg_favs;       // key: gchar* (path), value: gboolean
    GHashTable *svg_json;       // key: gchar* (stem), value: GList* of tags
    GHashTable *texture_cache;  // key: gchar* (png_path), value: GdkTexture*

    GdkPaintable *star_empty;
    GdkPaintable *star_filled;

    GThreadPool *thread_pool;
    gboolean cancel_loading;
    gboolean *is_alive;
    gchar *current_search;

    SvgSelectedCallback on_svg_selected;
    gpointer callback_user_data;
};

SvgViewer* svg_viewer_new(SvgSelectedCallback on_selected, AdwToastOverlay *toast_overlay, gpointer user_data);
void svg_viewer_free(SvgViewer *viewer);

GtkWidget* svg_viewer_get_widget(SvgViewer *viewer);

void svg_viewer_reload(SvgViewer *viewer);

GdkPaintable* svg_viewer_load_star_paintable(const char *png_rel_path, const char *svg_rel_path, gboolean filled, int target_size);

G_END_DECLS
