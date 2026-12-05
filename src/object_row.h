#pragma once

#include <gtk/gtk.h>
#include <adwaita.h>
#include "flag_data.h"
#include "square_color_button.h"

G_BEGIN_DECLS

#define COLOR_CLUSTER_THRESHOLD 85.0

typedef struct _ObjectRow ObjectRow;

typedef void (*ObjectRowDeleteCallback)(ObjectRow *row, gpointer user_data);
typedef void (*ObjectRowUpdateCallback)(ObjectRow *row, gpointer user_data);
typedef void (*ObjectRowFocusCallback)(RenderObject *obj, gpointer user_data);
typedef void (*ObjectRowMoveCallback)(ObjectRow *row, int direction, gpointer user_data);
typedef void (*ObjectRowDuplicateCallback)(ObjectRow *row, gpointer user_data);

struct _ObjectRow {
    AdwExpanderRow *expander_row;
    RenderObject *object;

    GtkWidget *width_entry;
    GtkWidget *height_entry;
    GtkWidget *lock_check;
    GtkWidget *x_entry;
    GtkWidget *y_entry;
    GtkWidget *rot_entry;

    GtkWidget *flip_h_check;
    GtkWidget *flip_v_check;

    GtkWidget *move_up_btn;
    GtkWidget *move_down_btn;
    GtkWidget *duplicate_btn;
    GtkWidget *delete_btn;

    GtkWidget *preview_area;
    GtkWidget *colors_box;

    ObjectRowDeleteCallback on_delete;
    ObjectRowUpdateCallback on_update;
    ObjectRowFocusCallback on_focus;
    ObjectRowMoveCallback on_move;
    ObjectRowDuplicateCallback on_duplicate;
    gpointer user_data;

    gboolean block_signals;
    double locked_aspect_ratio;
    GList *svg_color_metas; // List of SvgColorMeta*
};

ObjectRow* object_row_new(RenderObject *obj,
                          ObjectRowDeleteCallback on_delete,
                          ObjectRowUpdateCallback on_update,
                          ObjectRowFocusCallback on_focus,
                          ObjectRowMoveCallback on_move,
                          ObjectRowDuplicateCallback on_duplicate,
                          gpointer user_data);

void object_row_free(ObjectRow *row);

GtkWidget* object_row_get_widget(ObjectRow *row);

void object_row_sync_from_object(ObjectRow *row);

void object_row_set_move_sensitivity(ObjectRow *row, gboolean can_move_up, gboolean can_move_down);
void on_svg_color_set(SquareColorButton *btn, gpointer user_data);
gchar* tag_svg_colors(const gchar *svg_bytes, gsize svg_len, double cluster_threshold);

G_END_DECLS
