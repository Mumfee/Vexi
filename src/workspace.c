#include "workspace.h"
#include <cairo-svg.h>
#include <math.h>

#define CANVAS_PADDING 18.0
#define CENTER_SNAP_THRESHOLD 1.25

static void compute_viewport(Workspace *ws, double area_w, double area_h,
                             double *out_scale, double *out_x, double *out_y) {
    double pad = ws->is_exporting ? 0.0 : CANVAS_PADDING;
    double avail_w = fmax(1.0, area_w - 2.0 * pad);
    double avail_h = fmax(1.0, area_h - 2.0 * pad);

    double flag_aspect = ws->flag_width / ws->flag_height;
    double area_aspect = avail_w / avail_h;

    double scale, ox, oy;
    if (area_aspect > flag_aspect) {
        scale = avail_h / ws->flag_height;
        double draw_w = ws->flag_width * scale;
        ox = pad + (avail_w - draw_w) / 2.0;
        oy = pad;
    } else {
        scale = avail_w / ws->flag_width;
        double draw_h = ws->flag_height * scale;
        ox = pad;
        oy = pad + (avail_h - draw_h) / 2.0;
    }

    if (out_scale) *out_scale = scale;
    if (out_x) *out_x = ox;
    if (out_y) *out_y = oy;
}

static void process_flag_coords(Workspace *ws, double widget_x, double widget_y, double *flag_x, double *flag_y) {
    if (ws->drawing_area) {
        int w = gtk_widget_get_width(ws->drawing_area);
        int h = gtk_widget_get_height(ws->drawing_area);
        if (w > 0 && h > 0 && ws->flag_width > 0 && ws->flag_height > 0) {
            double scale, offset_x, offset_y;
            compute_viewport(ws, (double)w, (double)h, &scale, &offset_x, &offset_y);
            if (scale > 0.0) {
                ws->scale = scale;
                ws->x = offset_x;
                ws->y = offset_y;
                *flag_x = (widget_x - offset_x) / scale;
                *flag_y = (widget_y - offset_y) / scale;
                return;
            }
        }
    }

    if (ws->scale <= 0.0) {
        *flag_x = 0; *flag_y = 0;
        return;
    }
    *flag_x = (widget_x - ws->x) / ws->scale;
    *flag_y = (widget_y - ws->y) / ws->scale;
}

static void on_pointer_motion(GtkEventControllerMotion *ctrl, double x, double y, gpointer user_data) {
    (void)ctrl;
    Workspace *ws = (Workspace*)user_data;
    if (!ws->drawing_area) return;

    if (ws->drag_mode) return;

    double flag_x, flag_y;
    process_flag_coords(ws, x, y, &flag_x, &flag_y);

    const char *cursor_name = "default";

    if (ws->selected_object) {
        const char *hit_mode = render_object_hit_test_handle(ws->selected_object, flag_x, flag_y,
                                                             ws->flag_width, ws->flag_height, ws->scale);
        if (g_strcmp0(hit_mode, "rotate") == 0) {
            cursor_name = "grab";
        } else if (g_strcmp0(hit_mode, "scale") == 0) {
            cursor_name = "nwse-resize";
        } else if (g_strcmp0(hit_mode, "body") == 0) {
            cursor_name = "move";
        }
    }

    if (g_strcmp0(cursor_name, "default") == 0) {
        for (GList *l = g_list_last(ws->render_objects); l != NULL; l = l->prev) {
            RenderObject *obj = (RenderObject*)l->data;
            if (render_object_hit_test(obj, flag_x, flag_y, ws->flag_width, ws->flag_height)) {
                cursor_name = "pointer";
                break;
            }
        }
    }

    gtk_widget_set_cursor_from_name(ws->drawing_area, cursor_name);
}

static void on_drag_begin(GtkGestureDrag *gesture, double start_x, double start_y, gpointer user_data) {
    Workspace *ws = (Workspace*)user_data;
    double flag_x, flag_y;
    process_flag_coords(ws, start_x, start_y, &flag_x, &flag_y);

    ws->did_modify_during_drag = FALSE;
    ws->snap_center_x = FALSE;
    ws->snap_center_y = FALSE;

    // 1. Check if clicking handles on currently selected object
    if (ws->selected_object) {
        const char *hit_mode = render_object_hit_test_handle(ws->selected_object, flag_x, flag_y,
                                                             ws->flag_width, ws->flag_height, ws->scale);
        if (g_strcmp0(hit_mode, "rotate") == 0 || g_strcmp0(hit_mode, "scale") == 0) {
            ws->drag_mode = hit_mode;
            ws->active_object = ws->selected_object;
            ws->drag_start_x = flag_x;
            ws->drag_start_y = flag_y;
            ws->initial_x_perc = ws->selected_object->x_perc;
            ws->initial_y_perc = ws->selected_object->y_perc;
            ws->initial_w = ws->selected_object->width_perc;
            ws->initial_h = ws->selected_object->height_perc;
            ws->initial_rot = ws->selected_object->rot_radians * 180.0 / G_PI;

            double cx = (ws->selected_object->x_perc / 100.0) * ws->flag_width;
            double cy = (ws->selected_object->y_perc / 100.0) * ws->flag_height;
            ws->initial_dist_to_center = fmax(1.0, hypot(flag_x - cx, flag_y - cy));
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            return;
        }
    }

    // 2. Check if clicking body of any object (top-most first)
    gboolean hit_found = FALSE;
    for (GList *l = g_list_last(ws->render_objects); l != NULL; l = l->prev) {
        RenderObject *obj = (RenderObject*)l->data;
        if (render_object_hit_test(obj, flag_x, flag_y, ws->flag_width, ws->flag_height)) {
            ws->drag_mode = "body";
            ws->active_object = obj;
            ws->drag_start_x = flag_x;
            ws->drag_start_y = flag_y;
            ws->initial_x_perc = obj->x_perc;
            ws->initial_y_perc = obj->y_perc;
            hit_found = TRUE;

            if (ws->focus_cb) {
                ws->focus_cb(obj, ws->callback_user_data);
            }
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            break;
        }
    }

    // 3. Clear selection if clicking empty canvas
    if (!hit_found) {
        ws->drag_mode = NULL;
        ws->active_object = NULL;
        if (ws->focus_cb) {
            ws->focus_cb(NULL, ws->callback_user_data);
        }
    }
}

static void on_drag_update(GtkGestureDrag *gesture, double offset_x, double offset_y, gpointer user_data) {
    Workspace *ws = (Workspace*)user_data;
    if (!ws->drag_mode || !ws->selected_object || !ws->active_object) return;

    double start_x, start_y;
    if (!gtk_gesture_drag_get_start_point(gesture, &start_x, &start_y)) return;

    double curr_x, curr_y;
    process_flag_coords(ws, start_x + offset_x, start_y + offset_y, &curr_x, &curr_y);

    if (g_strcmp0(ws->drag_mode, "body") == 0) {
        double dx_perc = ((curr_x - ws->drag_start_x) / ws->flag_width) * 100.0;
        double dy_perc = ((curr_y - ws->drag_start_y) / ws->flag_height) * 100.0;

        double target_x = ws->initial_x_perc + dx_perc;
        double target_y = ws->initial_y_perc + dy_perc;

        // Gentle center alignment snapping
        ws->snap_center_x = (fabs(target_x - 50.0) <= CENTER_SNAP_THRESHOLD);
        ws->snap_center_y = (fabs(target_y - 50.0) <= CENTER_SNAP_THRESHOLD);
        if (ws->snap_center_x) target_x = 50.0;
        if (ws->snap_center_y) target_y = 50.0;

        ws->active_object->x_perc = round(target_x * 100.0) / 100.0;
        ws->active_object->y_perc = round(target_y * 100.0) / 100.0;
        ws->did_modify_during_drag = TRUE;

        if (ws->transform_cb) {
            ws->transform_cb(ws->active_object, ws->callback_user_data);
        }
        gtk_widget_queue_draw(ws->drawing_area);
    } else if (g_strcmp0(ws->drag_mode, "scale") == 0) {
        double cx = (ws->active_object->x_perc / 100.0) * ws->flag_width;
        double cy = (ws->active_object->y_perc / 100.0) * ws->flag_height;
        double curr_dist = hypot(curr_x - cx, curr_y - cy);
        double scale_ratio = curr_dist / ws->initial_dist_to_center;

        double new_w = fmax(1.0, round(ws->initial_w * scale_ratio * 100.0) / 100.0);
        double new_h = fmax(1.0, round(ws->initial_h * scale_ratio * 100.0) / 100.0);

        ws->active_object->width_perc = new_w;
        ws->active_object->height_perc = new_h;
        ws->did_modify_during_drag = TRUE;

        if (ws->transform_cb) {
            ws->transform_cb(ws->active_object, ws->callback_user_data);
        }
        gtk_widget_queue_draw(ws->drawing_area);
    } else if (g_strcmp0(ws->drag_mode, "rotate") == 0) {
        double cx = (ws->active_object->x_perc / 100.0) * ws->flag_width;
        double cy = (ws->active_object->y_perc / 100.0) * ws->flag_height;
        double dx = curr_x - cx;
        double dy = curr_y - cy;
        double angle_rad = atan2(dy, dx) + (G_PI / 2.0);

        // Snap rotation gently to 15-degree increments when within 2 degrees
        double deg = fmod(angle_rad * 180.0 / G_PI, 360.0);
        if (deg < 0) deg += 360.0;
        double nearest_15 = round(deg / 15.0) * 15.0;
        if (fabs(deg - nearest_15) < 2.0) {
            angle_rad = nearest_15 * G_PI / 180.0;
        }

        ws->active_object->rot_radians = angle_rad;
        ws->did_modify_during_drag = TRUE;

        if (ws->transform_cb) {
            ws->transform_cb(ws->active_object, ws->callback_user_data);
        }
        gtk_widget_queue_draw(ws->drawing_area);
    }
}

static void on_drag_end(GtkGestureDrag *gesture, double offset_x, double offset_y, gpointer user_data) {
    (void)gesture; (void)offset_x; (void)offset_y;
    Workspace *ws = (Workspace*)user_data;
    gboolean modified = ws->did_modify_during_drag;
    ws->drag_mode = NULL;
    ws->active_object = NULL;
    ws->did_modify_during_drag = FALSE;
    ws->snap_center_x = FALSE;
    ws->snap_center_y = FALSE;

    if (ws->drawing_area) {
        gtk_widget_queue_draw(ws->drawing_area);
    }
    if (modified && ws->commit_cb) {
        ws->commit_cb(ws->callback_user_data);
    }
}

void workspace_draw_content(Workspace *ws, cairo_t *cr, double width, double height) {
    if (ws->flag_width <= 0 || ws->flag_height <= 0 || width <= 0 || height <= 0) return;

    compute_viewport(ws, width, height, &ws->scale, &ws->x, &ws->y);
    if (ws->scale <= 0) return;

    double draw_w = ws->flag_width * ws->scale;
    double draw_h = ws->flag_height * ws->scale;

    // Soft drop shadow behind flag when editing on screen (not exporting)
    if (!ws->is_exporting) {
        cairo_save(cr);
        for (int s = 6; s >= 1; s--) {
            double alpha = 0.025 * (7 - s);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, alpha);
            cairo_rectangle(cr, ws->x - s * 0.6, ws->y + s * 0.9, draw_w + s * 1.2, draw_h + s * 1.2);
            cairo_fill(cr);
        }
        cairo_restore(cr);
    }

    cairo_save(cr);
    cairo_translate(cr, ws->x, ws->y);
    cairo_scale(cr, ws->scale, ws->scale);

    // Clip to flag boundary
    cairo_rectangle(cr, 0, 0, ws->flag_width, ws->flag_height);
    cairo_clip(cr);

    // Base background color
    gdk_cairo_set_source_rgba(cr, &ws->base_color);
    cairo_paint(cr);

    // Stripes
    guint strip_count = g_list_length(ws->stripes);
    if (strip_count > 0) {
        if (ws->orientation == FLAG_ORIENTATION_HORIZONTAL) {
            double strip_size = ws->flag_height / (double)strip_count;
            guint idx = 0;
            for (GList *l = ws->stripes; l != NULL; l = l->next, idx++) {
                GdkRGBA *color = (GdkRGBA*)l->data;
                gdk_cairo_set_source_rgba(cr, color);
                cairo_rectangle(cr, 0, idx * strip_size, ws->flag_width, strip_size + 1.0);
                cairo_fill(cr);
            }
        } else if (ws->orientation == FLAG_ORIENTATION_VERTICAL) {
            double strip_size = ws->flag_width / (double)strip_count;
            guint idx = 0;
            for (GList *l = ws->stripes; l != NULL; l = l->next, idx++) {
                GdkRGBA *color = (GdkRGBA*)l->data;
                gdk_cairo_set_source_rgba(cr, color);
                cairo_rectangle(cr, idx * strip_size, 0, strip_size + 1.0, ws->flag_height);
                cairo_fill(cr);
            }
        } else if (ws->orientation == FLAG_ORIENTATION_DIAGONAL_T || ws->orientation == FLAG_ORIENTATION_DIAGONAL_B) {
            double w = ws->flag_width, h = ws->flag_height;
            double diag_len = hypot(w, h);
            double angle_rad = atan2(h, w);

            if (ws->orientation == FLAG_ORIENTATION_DIAGONAL_T) {
                cairo_save(cr);
                cairo_translate(cr, w, 0);
                cairo_rotate(cr, angle_rad);
                double eff_h = h * cos(angle_rad) + w * sin(angle_rad);
                double stripe_h = eff_h / (double)strip_count;

                guint idx = 0;
                for (GList *l = g_list_last(ws->stripes); l != NULL; l = l->prev, idx++) {
                    GdkRGBA *color = (GdkRGBA*)l->data;
                    gdk_cairo_set_source_rgba(cr, color);
                    cairo_rectangle(cr, -diag_len, idx * stripe_h, diag_len * 2.0, stripe_h + 1.0);
                    cairo_fill(cr);
                }
                cairo_restore(cr);
            } else if (ws->orientation == FLAG_ORIENTATION_DIAGONAL_B) {
                cairo_save(cr);
                cairo_rotate(cr, -angle_rad);
                double eff_h = h * cos(angle_rad) + w * sin(angle_rad);
                double stripe_h = eff_h / (double)strip_count;

                guint idx = 0;
                for (GList *l = ws->stripes; l != NULL; l = l->next, idx++) {
                    GdkRGBA *color = (GdkRGBA*)l->data;
                    gdk_cairo_set_source_rgba(cr, color);
                    cairo_rectangle(cr, -diag_len, idx * stripe_h, diag_len * 2.0, stripe_h + 1.0);
                    cairo_fill(cr);
                }
                cairo_restore(cr);
            }
        }
    }

    // Render Objects
    for (GList *l = ws->render_objects; l != NULL; l = l->next) {
        RenderObject *obj = (RenderObject*)l->data;
        gboolean is_selected = (obj == ws->selected_object) && !ws->is_exporting;
        render_object_draw(obj, cr, ws->flag_width, ws->flag_height, ws->scale, is_selected);
    }

    // Render Center Alignment Snap Guides during drag
    if (!ws->is_exporting && (ws->snap_center_x || ws->snap_center_y)) {
        cairo_save(cr);
        double dashes[] = { 6.0 / ws->scale, 4.0 / ws->scale };
        cairo_set_dash(cr, dashes, 2, 0.0);
        cairo_set_line_width(cr, 1.5 / ws->scale);
        cairo_set_source_rgba(cr, 0.22, 0.52, 0.95, 0.85);
        if (ws->snap_center_x) {
            cairo_move_to(cr, ws->flag_width / 2.0, 0);
            cairo_line_to(cr, ws->flag_width / 2.0, ws->flag_height);
            cairo_stroke(cr);
        }
        if (ws->snap_center_y) {
            cairo_move_to(cr, 0, ws->flag_height / 2.0);
            cairo_line_to(cr, ws->flag_width, ws->flag_height / 2.0);
            cairo_stroke(cr);
        }
        cairo_restore(cr);
    }

    // Render Transform Handles on top of selected object
    if (ws->selected_object && !ws->is_exporting) {
        render_object_draw_handles(ws->selected_object, cr, ws->flag_width, ws->flag_height, ws->scale);
    }

    cairo_restore(cr);

    // Crisp 1px boundary frame when editing so white flags are clearly defined
    if (!ws->is_exporting) {
        cairo_save(cr);
        cairo_rectangle(cr, ws->x + 0.5, ws->y + 0.5, draw_w - 1.0, draw_h - 1.0);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.22);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
}

static void on_drawing_area_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    Workspace *ws = (Workspace*)user_data;
    workspace_draw_content(ws, cr, width, height);
}

Workspace* workspace_new(void) {
    Workspace *ws = g_new0(Workspace, 1);
    ws->base_color = (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
    ws->orientation = FLAG_ORIENTATION_HORIZONTAL;
    ws->scale = 1.0;

    ws->drawing_area = gtk_drawing_area_new();
    gtk_widget_set_vexpand(ws->drawing_area, TRUE);
    gtk_widget_set_hexpand(ws->drawing_area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(ws->drawing_area), on_drawing_area_draw, ws, NULL);

    // Dynamic hover cursor controller
    GtkEventController *motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", G_CALLBACK(on_pointer_motion), ws);
    gtk_widget_add_controller(ws->drawing_area, motion);

    // Gesture drag handles click, handle dragging, body dragging, and release
    GtkGesture *drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), ws);
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), ws);
    g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), ws);
    g_signal_connect(drag, "cancel", G_CALLBACK(on_drag_end), ws);
    gtk_widget_add_controller(ws->drawing_area, GTK_EVENT_CONTROLLER(drag));

    return ws;
}

void workspace_free(Workspace *ws) {
    if (!ws) return;
    if (ws->stripes) {
        g_list_free_full(ws->stripes, g_free);
        ws->stripes = NULL;
    }
    if (ws->render_objects) {
        g_list_free(ws->render_objects);
        ws->render_objects = NULL;
    }
    g_free(ws);
}

GtkWidget* workspace_get_widget(Workspace *ws) {
    return ws ? ws->drawing_area : NULL;
}

void workspace_set_properties(Workspace *ws, double width, double height,
                              const GdkRGBA *base_color, GList *stripes,
                              GList *objects, FlagOrientation orientation) {
    if (!ws) return;
    ws->flag_width = fmax(1.0, width);
    ws->flag_height = fmax(1.0, height);
    if (base_color) ws->base_color = *base_color;

    if (ws->stripes) {
        g_list_free_full(ws->stripes, g_free);
        ws->stripes = NULL;
    }
    for (GList *l = stripes; l != NULL; l = l->next) {
        ws->stripes = g_list_append(ws->stripes, g_memdup2(l->data, sizeof(GdkRGBA)));
    }

    if (ws->render_objects) {
        g_list_free(ws->render_objects);
        ws->render_objects = NULL;
    }
    ws->render_objects = g_list_copy(objects);
    ws->orientation = orientation;

    if (ws->drawing_area) {
        gtk_widget_queue_draw(ws->drawing_area);
    }
}

void workspace_set_selected_object(Workspace *ws, RenderObject *obj) {
    if (!ws) return;
    ws->selected_object = obj;
    if (obj == NULL) {
        ws->active_object = NULL;
        ws->drag_mode = NULL;
    }
    if (ws->drawing_area) {
        gtk_widget_queue_draw(ws->drawing_area);
    }
}

gboolean workspace_export_svg(Workspace *ws, const char *filename, GError **error) {
    if (!ws || !filename || ws->flag_width <= 0 || ws->flag_height <= 0) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid flag dimensions for SVG export");
        return FALSE;
    }

    cairo_surface_t *surface = cairo_svg_surface_create(filename, ws->flag_width, ws->flag_height);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Failed to create Cairo SVG surface: %s",
                    cairo_status_to_string(cairo_surface_status(surface)));
        cairo_surface_destroy(surface);
        return FALSE;
    }

    cairo_t *cr = cairo_create(surface);
    double saved_scale = ws->scale;
    double saved_x = ws->x;
    double saved_y = ws->y;

    ws->is_exporting = TRUE;
    workspace_draw_content(ws, cr, ws->flag_width, ws->flag_height);
    ws->is_exporting = FALSE;

    ws->scale = saved_scale;
    ws->x = saved_x;
    ws->y = saved_y;

    cairo_destroy(cr);
    cairo_surface_finish(surface);
    cairo_surface_destroy(surface);
    return TRUE;
}

gboolean workspace_render_to_png(Workspace *ws, const char *out_png_path, int target_w, int target_h) {
    if (!ws || !out_png_path || target_w <= 0 || target_h <= 0 || ws->flag_width <= 0 || ws->flag_height <= 0) {
        return FALSE;
    }

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, target_w, target_h);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return FALSE;
    }

    cairo_t *cr = cairo_create(surface);
    double saved_scale = ws->scale;
    double saved_x = ws->x;
    double saved_y = ws->y;

    ws->is_exporting = TRUE;
    workspace_draw_content(ws, cr, target_w, target_h);
    ws->is_exporting = FALSE;

    ws->scale = saved_scale;
    ws->x = saved_x;
    ws->y = saved_y;

    cairo_destroy(cr);
    cairo_status_t status = cairo_surface_write_to_png(surface, out_png_path);
    cairo_surface_destroy(surface);

    return (status == CAIRO_STATUS_SUCCESS);
}

gboolean workspace_render_flag_file_preview(const char *flag_path, const char *out_png_path, int target_w, int target_h) {
    if (!flag_path || !out_png_path || target_w <= 0 || target_h <= 0) return FALSE;

    gchar *content = NULL;
    if (!g_file_get_contents(flag_path, &content, NULL, NULL)) {
        return FALSE;
    }

    double rx = 2.0, ry = 1.0;
    GdkRGBA base_col;
    FlagOrientation ori = FLAG_ORIENTATION_HORIZONTAL;
    GList *stripes = NULL;
    GList *objects = NULL;

    if (!flag_project_from_json_string(content, &rx, &ry, &base_col, &ori, &stripes, &objects)) {
        g_free(content);
        return FALSE;
    }
    g_free(content);

    double w = (ry > rx) ? 1000.0 : 1000.0 * (rx / ry);
    double h = (rx > ry) ? 1000.0 : 1000.0 * (ry / rx);

    Workspace *ws = g_new0(Workspace, 1);
    ws->flag_width = w;
    ws->flag_height = h;
    ws->base_color = base_col;
    ws->orientation = ori;
    ws->stripes = stripes;
    ws->render_objects = objects;

    gboolean ret = workspace_render_to_png(ws, out_png_path, target_w, target_h);

    for (GList *l = stripes; l != NULL; l = l->next) {
        g_free(l->data);
    }
    g_list_free(stripes);

    for (GList *l = objects; l != NULL; l = l->next) {
        render_object_free((RenderObject*)l->data);
    }
    g_list_free(objects);
    g_free(ws);

    return ret;
}
