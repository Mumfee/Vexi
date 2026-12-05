#pragma once

#include <gtk/gtk.h>
#include <librsvg/rsvg.h>
#include <cairo.h>

G_BEGIN_DECLS

typedef enum {
    FLAG_ORIENTATION_HORIZONTAL = 0,
    FLAG_ORIENTATION_VERTICAL = 1,
    FLAG_ORIENTATION_DIAGONAL_T = 2, // \ (top-left to bottom-right)
    FLAG_ORIENTATION_DIAGONAL_B = 3  // / (bottom-left to top-right)
} FlagOrientation;

typedef enum {
    OBJ_TYPE_RECT = 0,
    OBJ_TYPE_CIRCLE = 1,
    OBJ_TYPE_SVG = 2
} ObjectType;

typedef struct _RenderObject RenderObject;

struct _RenderObject {
    ObjectType type;
    double width_perc;
    double height_perc;
    double x_perc;
    double y_perc;
    double rot_radians;
    GdkRGBA color;

    // SVG specific
    gboolean hflip;
    gboolean vflip;
    gchar *svg_bytes;
    gsize svg_len;
    RsvgHandle *rsvg_handle;
    double intrinsic_w;
    double intrinsic_h;

    gpointer row_widget; // Associated AdwExpanderRow
};

RenderObject* render_object_new_rect(const GdkRGBA *color);
RenderObject* render_object_new_circle(const GdkRGBA *color);
RenderObject* render_object_new_svg(const gchar *svg_data, gsize svg_len, double a_ratio);
void render_object_free(RenderObject *obj);

void render_object_set_svg_data(RenderObject *obj, const gchar *svg_data, gsize svg_len);

void render_object_draw(RenderObject *obj, cairo_t *cr, double flag_w, double flag_h, double scale, gboolean is_selected);
void render_object_draw_handles(RenderObject *obj, cairo_t *cr, double flag_w, double flag_h, double scale);
const char* render_object_hit_test_handle(RenderObject *obj, double px, double py, double flag_w, double flag_h, double scale);
gboolean render_object_hit_test(RenderObject *obj, double px, double py, double flag_w, double flag_h);

// JSON project save and load
char* flag_project_to_json_string(double ratio_x, double ratio_y, const GdkRGBA *base_color,
                                 FlagOrientation ori, GList *stripes_list, GList *objects_list);
gboolean flag_project_from_json_string(const char *json_str,
                                       double *out_ratio_x, double *out_ratio_y,
                                       GdkRGBA *out_base_color,
                                       FlagOrientation *out_orientation,
                                       GList **out_stripes,
                                       GList **out_objects);

G_END_DECLS
