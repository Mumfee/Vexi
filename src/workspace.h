#pragma once

#include <gtk/gtk.h>
#include "flag_data.h"

G_BEGIN_DECLS

typedef struct _Workspace Workspace;

typedef void (*WorkspaceMoveCallback)(double x_amount, double y_amount, gpointer user_data);
typedef void (*WorkspaceFocusCallback)(RenderObject *obj, gpointer user_data);
typedef void (*WorkspaceTransformCallback)(RenderObject *obj, gpointer user_data);
typedef void (*WorkspaceCommitCallback)(gpointer user_data);

struct _Workspace {
    GtkWidget *drawing_area;

    double flag_width;
    double flag_height;
    GdkRGBA base_color;
    GList *stripes; // List of GdkRGBA*
    GList *render_objects; // List of RenderObject*
    FlagOrientation orientation;

    double scale;
    double x;
    double y;

    RenderObject *selected_object;
    gboolean is_exporting;

    // Interaction State Machine
    const char *drag_mode; // NULL, "body", "scale", "rotate"
    RenderObject *active_object;
    double drag_start_x;
    double drag_start_y;
    double initial_x_perc;
    double initial_y_perc;
    double initial_w;
    double initial_h;
    double initial_rot;
    double initial_dist_to_center;
    gboolean did_modify_during_drag;

    // Visual alignment snap guides during drag
    gboolean snap_center_x;
    gboolean snap_center_y;

    // Callbacks
    WorkspaceMoveCallback move_cb;
    WorkspaceFocusCallback focus_cb;
    WorkspaceTransformCallback transform_cb;
    WorkspaceCommitCallback commit_cb;
    gpointer callback_user_data;
};

Workspace* workspace_new(void);
void workspace_free(Workspace *ws);

GtkWidget* workspace_get_widget(Workspace *ws);

void workspace_set_properties(Workspace *ws, double width, double height,
                              const GdkRGBA *base_color, GList *stripes,
                              GList *objects, FlagOrientation orientation);

void workspace_set_selected_object(Workspace *ws, RenderObject *obj);

void workspace_draw_content(Workspace *ws, cairo_t *cr, double width, double height);

gboolean workspace_export_svg(Workspace *ws, const char *filename, GError **error);
gboolean workspace_render_to_png(Workspace *ws, const char *out_png_path, int target_w, int target_h);
gboolean workspace_render_flag_file_preview(const char *flag_path, const char *out_png_path, int target_w, int target_h);

G_END_DECLS
