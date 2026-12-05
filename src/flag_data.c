#include "flag_data.h"
#include "color_utils.h"
#include "cJSON.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

RenderObject* render_object_new_rect(const GdkRGBA *color) {
    RenderObject *obj = g_new0(RenderObject, 1);
    obj->type = OBJ_TYPE_RECT;
    obj->width_perc = 40.0;
    obj->height_perc = 40.0;
    obj->x_perc = 50.0;
    obj->y_perc = 50.0;
    obj->rot_radians = 0.0;
    if (color) obj->color = *color;
    else obj->color = (GdkRGBA){ 0.85, 0.15, 0.15, 1.0 };
    return obj;
}

RenderObject* render_object_new_circle(const GdkRGBA *color) {
    RenderObject *obj = g_new0(RenderObject, 1);
    obj->type = OBJ_TYPE_CIRCLE;
    obj->width_perc = 40.0;
    obj->height_perc = 40.0;
    obj->x_perc = 50.0;
    obj->y_perc = 50.0;
    obj->rot_radians = 0.0;
    if (color) obj->color = *color;
    else obj->color = (GdkRGBA){ 0.15, 0.45, 0.85, 1.0 };
    return obj;
}

RenderObject* render_object_new_svg(const gchar *svg_data, gsize svg_len, double a_ratio) {
    RenderObject *obj = g_new0(RenderObject, 1);
    obj->type = OBJ_TYPE_SVG;
    obj->width_perc = 40.0;
    obj->height_perc = 40.0;
    obj->x_perc = 50.0;
    obj->y_perc = 50.0;
    obj->rot_radians = 0.0;
    obj->color = (GdkRGBA){ 0, 0, 0, 1.0 };

    render_object_set_svg_data(obj, svg_data, svg_len);

    if (obj->rsvg_handle) {
        double base_w = (obj->intrinsic_w > 0.0) ? obj->intrinsic_w : 50.0;
        double base_h = ((obj->intrinsic_h > 0.0) ? obj->intrinsic_h : 50.0) * a_ratio;
        gboolean switch_w = (base_h >= base_w);
        double aspect = switch_w ? (base_w / base_h) : (base_h / base_w);
        double def_val = aspect * 40.0;
        if (switch_w) {
            obj->width_perc = def_val;
        } else {
            obj->height_perc = def_val;
        }
    }
    return obj;
}

void render_object_set_svg_data(RenderObject *obj, const gchar *svg_data, gsize svg_len) {
    if (!obj) return;
    if (obj->rsvg_handle) {
        g_object_unref(obj->rsvg_handle);
        obj->rsvg_handle = NULL;
    }
    g_free(obj->svg_bytes);
    obj->svg_bytes = NULL;
    obj->svg_len = 0;
    obj->intrinsic_w = 100.0;
    obj->intrinsic_h = 100.0;

    if (svg_data && svg_len > 0) {
        obj->svg_bytes = g_malloc(svg_len + 1);
        memcpy(obj->svg_bytes, svg_data, svg_len);
        obj->svg_bytes[svg_len] = '\0';
        obj->svg_len = svg_len;
        GError *error = NULL;
        obj->rsvg_handle = rsvg_handle_new_from_data((const guint8*)svg_data, svg_len, &error);
        if (error) {
            g_warning("Error parsing SVG data: %s", error->message);
            g_error_free(error);
        } else if (obj->rsvg_handle) {
            double w = 100.0, h = 100.0;
            gboolean has_size = rsvg_handle_get_intrinsic_size_in_pixels(obj->rsvg_handle, &w, &h);
            obj->intrinsic_w = (has_size && w > 0.0) ? w : 100.0;
            obj->intrinsic_h = (has_size && h > 0.0) ? h : 100.0;
        }
    }
}

void render_object_free(RenderObject *obj) {
    if (!obj) return;
    if (obj->rsvg_handle) {
        g_object_unref(obj->rsvg_handle);
        obj->rsvg_handle = NULL;
    }
    g_free(obj->svg_bytes);
    obj->svg_bytes = NULL;
    obj->row_widget = NULL;
    g_free(obj);
}

static void get_geometry(RenderObject *obj, double flag_w, double flag_h,
                         double *out_pw, double *out_ph, double *out_cx, double *out_cy) {
    *out_pw = (obj->width_perc / 100.0) * flag_w;
    *out_ph = (obj->height_perc / 100.0) * flag_h;
    *out_cx = (obj->x_perc / 100.0) * flag_w;
    *out_cy = (obj->y_perc / 100.0) * flag_h;
}

static void get_handles_coords(RenderObject *obj, double flag_w, double flag_h, double scale,
                               double *rot_x, double *rot_y, double corners[4][2]) {
    double pw, ph, cx, cy;
    get_geometry(obj, flag_w, flag_h, &pw, &ph, &cx, &cy);

    double cos_r = cos(obj->rot_radians);
    double sin_r = sin(obj->rot_radians);

    double stalk_dist = (ph / 2.0) + (24.0 / scale);
    *rot_x = cx + stalk_dist * sin_r;
    *rot_y = cy - stalk_dist * cos_r;

    double raw_corners[4][2] = {
        { -pw / 2.0, -ph / 2.0 },
        {  pw / 2.0, -ph / 2.0 },
        {  pw / 2.0,  ph / 2.0 },
        { -pw / 2.0,  ph / 2.0 }
    };

    for (int i = 0; i < 4; i++) {
        corners[i][0] = cx + (raw_corners[i][0] * cos_r - raw_corners[i][1] * sin_r);
        corners[i][1] = cy + (raw_corners[i][0] * sin_r + raw_corners[i][1] * cos_r);
    }
}

void render_object_draw(RenderObject *obj, cairo_t *cr, double flag_w, double flag_h, double scale, gboolean is_selected) {
    (void)scale; (void)is_selected;
    double pw, ph, cx, cy;
    get_geometry(obj, flag_w, flag_h, &pw, &ph, &cx, &cy);

    if (pw <= 0 || ph <= 0) return;

    cairo_save(cr);

    if (obj->type == OBJ_TYPE_RECT) {
        cairo_translate(cr, cx, cy);
        cairo_rotate(cr, obj->rot_radians);
        cairo_rectangle(cr, -pw / 2.0, -ph / 2.0, pw, ph);
        gdk_cairo_set_source_rgba(cr, &obj->color);
        cairo_fill(cr);
    } else if (obj->type == OBJ_TYPE_CIRCLE) {
        cairo_translate(cr, cx, cy);
        cairo_rotate(cr, obj->rot_radians);
        cairo_scale(cr, fmax(1e-6, pw / 2.0), fmax(1e-6, ph / 2.0));
        cairo_arc(cr, 0, 0, 1.0, 0, 2.0 * G_PI);
        gdk_cairo_set_source_rgba(cr, &obj->color);
        cairo_fill(cr);
    } else if (obj->type == OBJ_TYPE_SVG) {
        if (obj->rsvg_handle) {
            cairo_translate(cr, cx, cy);
            cairo_rotate(cr, obj->rot_radians);

            double hflip_scale = obj->hflip ? -1.0 : 1.0;
            double vflip_scale = obj->vflip ? -1.0 : 1.0;
            double flip_rot = (hflip_scale == vflip_scale) ? 1.0 : -1.0;

            double base_w = (obj->intrinsic_w > 0.0) ? obj->intrinsic_w : 100.0;
            double base_h = (obj->intrinsic_h > 0.0) ? obj->intrinsic_h : 100.0;

            cairo_scale(cr, (pw / base_w) * hflip_scale, (ph / base_h) * vflip_scale);
            cairo_rotate(cr, -obj->rot_radians);
            cairo_rotate(cr, obj->rot_radians * flip_rot);
            cairo_translate(cr, -base_w / 2.0, -base_h / 2.0);

            RsvgRectangle viewport = { 0, 0, base_w, base_h };
            rsvg_handle_render_document(obj->rsvg_handle, cr, &viewport, NULL);
        }
    }

    cairo_restore(cr);
}

void render_object_draw_handles(RenderObject *obj, cairo_t *cr, double flag_w, double flag_h, double scale) {
    double rot_x, rot_y;
    double corners[4][2];
    get_handles_coords(obj, flag_w, flag_h, scale, &rot_x, &rot_y, corners);

    cairo_save(cr);
    double handle_radius = 5.0 / scale;
    double line_w = 1.5 / scale;

    // 1. Accent blue bounding box
    cairo_set_source_rgba(cr, 0.22, 0.52, 0.95, 0.9);
    cairo_set_line_width(cr, line_w);

    cairo_move_to(cr, corners[0][0], corners[0][1]);
    for (int i = 1; i < 4; i++) {
        cairo_line_to(cr, corners[i][0], corners[i][1]);
    }
    cairo_close_path(cr);
    cairo_stroke(cr);

    // 2. Rotation Stalk Line & Circle Handle
    double top_mid_x = (corners[0][0] + corners[1][0]) / 2.0;
    double top_mid_y = (corners[0][1] + corners[1][1]) / 2.0;

    cairo_move_to(cr, top_mid_x, top_mid_y);
    cairo_line_to(cr, rot_x, rot_y);
    cairo_stroke(cr);

    cairo_arc(cr, rot_x, rot_y, handle_radius * 1.2, 0, 2.0 * G_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.22, 0.52, 0.95, 1.0);
    cairo_set_line_width(cr, 2.0 / scale);
    cairo_stroke(cr);

    // 3. Corner Scale Handles
    for (int i = 0; i < 4; i++) {
        cairo_rectangle(cr, corners[i][0] - handle_radius, corners[i][1] - handle_radius,
                        handle_radius * 2.0, handle_radius * 2.0);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.22, 0.52, 0.95, 1.0);
        cairo_set_line_width(cr, 1.5 / scale);
        cairo_stroke(cr);
    }

    cairo_restore(cr);
}

gboolean render_object_hit_test(RenderObject *obj, double px, double py, double flag_w, double flag_h) {
    double pw, ph, cx, cy;
    get_geometry(obj, flag_w, flag_h, &pw, &ph, &cx, &cy);

    double local_x = px - cx;
    double local_y = py - cy;

    double cos_r = cos(-obj->rot_radians);
    double sin_r = sin(-obj->rot_radians);

    double x_rot = local_x * cos_r - local_y * sin_r;
    double y_rot = local_x * sin_r + local_y * cos_r;

    if (obj->type == OBJ_TYPE_SVG) {
        if (obj->hflip) x_rot *= -1.0;
        if (obj->vflip) y_rot *= -1.0;
    }

    return (fabs(x_rot) <= pw / 2.0 && fabs(y_rot) <= ph / 2.0);
}

const char* render_object_hit_test_handle(RenderObject *obj, double px, double py, double flag_w, double flag_h, double scale) {
    double rot_x, rot_y;
    double corners[4][2];
    get_handles_coords(obj, flag_w, flag_h, scale, &rot_x, &rot_y, corners);

    double hit_threshold = 12.0 / scale;

    if (hypot(px - rot_x, py - rot_y) <= hit_threshold) {
        return "rotate";
    }

    for (int i = 0; i < 4; i++) {
        if (hypot(px - corners[i][0], py - corners[i][1]) <= hit_threshold) {
            return "scale";
        }
    }

    if (render_object_hit_test(obj, px, py, flag_w, flag_h)) {
        return "body";
    }

    return NULL;
}

static cJSON* rgba_to_cjson(const GdkRGBA *c) {
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(obj, "r", c->red);
    cJSON_AddNumberToObject(obj, "g", c->green);
    cJSON_AddNumberToObject(obj, "b", c->blue);
    cJSON_AddNumberToObject(obj, "a", c->alpha);
    return obj;
}

char* flag_project_to_json_string(double ratio_x, double ratio_y, const GdkRGBA *base_color,
                                 FlagOrientation ori, GList *stripes_list, GList *objects_list) {
    cJSON *root = cJSON_CreateObject();

    cJSON *settings = cJSON_CreateObject();
    gchar *rx_str = g_strdup_printf("%.4g", ratio_x);
    gchar *ry_str = g_strdup_printf("%.4g", ratio_y);
    cJSON_AddStringToObject(settings, "width_ratio", rx_str);
    cJSON_AddStringToObject(settings, "height_ratio", ry_str);
    g_free(rx_str); g_free(ry_str);

    cJSON_AddItemToObject(settings, "base_color", rgba_to_cjson(base_color));

    const char *ori_str = "horizontal";
    if (ori == FLAG_ORIENTATION_VERTICAL) ori_str = "vertical";
    else if (ori == FLAG_ORIENTATION_DIAGONAL_T) ori_str = "diagonalt";
    else if (ori == FLAG_ORIENTATION_DIAGONAL_B) ori_str = "diagonalb";
    cJSON_AddStringToObject(settings, "orientation", ori_str);
    cJSON_AddItemToObject(root, "settings", settings);

    cJSON *stripes_arr = cJSON_CreateArray();
    for (GList *l = stripes_list; l != NULL; l = l->next) {
        GdkRGBA *rgba = (GdkRGBA*)l->data;
        cJSON_AddItemToArray(stripes_arr, rgba_to_cjson(rgba));
    }
    cJSON_AddItemToObject(root, "stripes", stripes_arr);

    cJSON *objs_arr = cJSON_CreateArray();
    for (GList *l = objects_list; l != NULL; l = l->next) {
        RenderObject *obj = (RenderObject*)l->data;
        cJSON *jobj = cJSON_CreateObject();

        gchar *w_s = g_strdup_printf("%.4g", obj->width_perc);
        gchar *h_s = g_strdup_printf("%.4g", obj->height_perc);
        gchar *x_s = g_strdup_printf("%.4g", obj->x_perc);
        gchar *y_s = g_strdup_printf("%.4g", obj->y_perc);
        gchar *r_s = g_strdup_printf("%.4g", obj->rot_radians * 180.0 / G_PI);

        cJSON_AddStringToObject(jobj, "width", w_s);
        cJSON_AddStringToObject(jobj, "height", h_s);
        cJSON_AddStringToObject(jobj, "x", x_s);
        cJSON_AddStringToObject(jobj, "y", y_s);
        cJSON_AddStringToObject(jobj, "rot", r_s);

        g_free(w_s); g_free(h_s); g_free(x_s); g_free(y_s); g_free(r_s);

        cJSON_AddItemToObject(jobj, "color", rgba_to_cjson(&obj->color));

        if (obj->type == OBJ_TYPE_RECT) {
            cJSON_AddStringToObject(jobj, "type", "rect");
        } else if (obj->type == OBJ_TYPE_CIRCLE) {
            cJSON_AddStringToObject(jobj, "type", "circle");
        } else if (obj->type == OBJ_TYPE_SVG) {
            cJSON_AddStringToObject(jobj, "type", "svg");
            cJSON_AddBoolToObject(jobj, "hflip", obj->hflip);
            cJSON_AddBoolToObject(jobj, "vflip", obj->vflip);
            if (obj->svg_bytes && obj->svg_len > 0) {
                gchar *b64 = g_base64_encode((const guchar*)obj->svg_bytes, obj->svg_len);
                cJSON_AddStringToObject(jobj, "svg_content", b64);
                g_free(b64);
            }
        }
        cJSON_AddItemToArray(objs_arr, jobj);
    }
    cJSON_AddItemToObject(root, "objects", objs_arr);

    char *out = cJSON_Print(root);
    cJSON_Delete(root);
    return out;
}

static double json_get_number_or_str(cJSON *item, double default_val) {
    if (!item) return default_val;
    if (cJSON_IsNumber(item)) return item->valuedouble;
    if (cJSON_IsString(item) && item->valuestring) return g_strtod(item->valuestring, NULL);
    return default_val;
}

gboolean flag_project_from_json_string(const char *json_str,
                                       double *out_ratio_x, double *out_ratio_y,
                                       GdkRGBA *out_base_color,
                                       FlagOrientation *out_orientation,
                                       GList **out_stripes,
                                       GList **out_objects) {
    if (!json_str) return FALSE;

    cJSON *root = cJSON_Parse(json_str);
    if (!root) return FALSE;

    double rx = 2.0;
    double ry = 1.0;
    GdkRGBA base_col = { 1.0, 1.0, 1.0, 1.0 };
    FlagOrientation ori = FLAG_ORIENTATION_HORIZONTAL;
    GList *stripes = NULL;
    GList *objects = NULL;

    cJSON *settings = cJSON_GetObjectItem(root, "settings");
    if (settings) {
        cJSON *jrx = cJSON_GetObjectItem(settings, "width_ratio");
        rx = json_get_number_or_str(jrx, 2.0);

        cJSON *jry = cJSON_GetObjectItem(settings, "height_ratio");
        ry = json_get_number_or_str(jry, 1.0);

        cJSON *jbase = cJSON_GetObjectItem(settings, "base_color");
        if (jbase) {
            cJSON *jr = cJSON_GetObjectItem(jbase, "r");
            cJSON *jg = cJSON_GetObjectItem(jbase, "g");
            cJSON *jb = cJSON_GetObjectItem(jbase, "b");
            cJSON *ja = cJSON_GetObjectItem(jbase, "a");
            base_col.red = jr ? jr->valuedouble : 1.0;
            base_col.green = jg ? jg->valuedouble : 1.0;
            base_col.blue = jb ? jb->valuedouble : 1.0;
            base_col.alpha = ja ? ja->valuedouble : 1.0;
        }

        cJSON *jori = cJSON_GetObjectItem(settings, "orientation");
        if (jori && cJSON_IsString(jori)) {
            const char *os = jori->valuestring;
            if (g_strcmp0(os, "vertical") == 0) ori = FLAG_ORIENTATION_VERTICAL;
            else if (g_strcmp0(os, "diagonalt") == 0) ori = FLAG_ORIENTATION_DIAGONAL_T;
            else if (g_strcmp0(os, "diagonalb") == 0) ori = FLAG_ORIENTATION_DIAGONAL_B;
            else ori = FLAG_ORIENTATION_HORIZONTAL;
        }
    }

    cJSON *jstripes = cJSON_GetObjectItem(root, "stripes");
    if (jstripes && cJSON_IsArray(jstripes)) {
        int n = cJSON_GetArraySize(jstripes);
        for (int i = 0; i < n; i++) {
            cJSON *c = cJSON_GetArrayItem(jstripes, i);
            cJSON *jr = cJSON_GetObjectItem(c, "r");
            cJSON *jg = cJSON_GetObjectItem(c, "g");
            cJSON *jb = cJSON_GetObjectItem(c, "b");
            cJSON *ja = cJSON_GetObjectItem(c, "a");
            GdkRGBA *col = g_new(GdkRGBA, 1);
            col->red = jr ? jr->valuedouble : 0.8;
            col->green = jg ? jg->valuedouble : 0.8;
            col->blue = jb ? jb->valuedouble : 0.8;
            col->alpha = ja ? ja->valuedouble : 1.0;
            stripes = g_list_append(stripes, col);
        }
    }

    cJSON *jobjs = cJSON_GetObjectItem(root, "objects");
    if (jobjs && cJSON_IsArray(jobjs)) {
        int n = cJSON_GetArraySize(jobjs);
        for (int i = 0; i < n; i++) {
            cJSON *item = cJSON_GetArrayItem(jobjs, i);
            cJSON *jtype = cJSON_GetObjectItem(item, "type");
            const char *stype = (jtype && cJSON_IsString(jtype)) ? jtype->valuestring : "rect";

            cJSON *jcol = cJSON_GetObjectItem(item, "color");
            GdkRGBA col = { 1, 0, 0, 1 };
            if (jcol) {
                cJSON *jr = cJSON_GetObjectItem(jcol, "r");
                cJSON *jg = cJSON_GetObjectItem(jcol, "g");
                cJSON *jb = cJSON_GetObjectItem(jcol, "b");
                cJSON *ja = cJSON_GetObjectItem(jcol, "a");
                col.red = jr ? jr->valuedouble : 1.0;
                col.green = jg ? jg->valuedouble : 0.0;
                col.blue = jb ? jb->valuedouble : 0.0;
                col.alpha = ja ? ja->valuedouble : 1.0;
            }

            RenderObject *obj = NULL;
            if (g_strcmp0(stype, "circle") == 0) {
                obj = render_object_new_circle(&col);
            } else if (g_strcmp0(stype, "svg") == 0) {
                cJSON *jcont = cJSON_GetObjectItem(item, "svg_content");
                gsize declen = 0;
                guchar *bytes = (jcont && cJSON_IsString(jcont)) ? g_base64_decode(jcont->valuestring, &declen) : NULL;
                obj = render_object_new_svg((const char*)bytes, declen, 1.0);
                g_free(bytes);

                cJSON *jhf = cJSON_GetObjectItem(item, "hflip");
                cJSON *jvf = cJSON_GetObjectItem(item, "vflip");
                if (jhf) obj->hflip = cJSON_IsTrue(jhf);
                if (jvf) obj->vflip = cJSON_IsTrue(jvf);
            } else {
                obj = render_object_new_rect(&col);
            }

            obj->width_perc = json_get_number_or_str(cJSON_GetObjectItem(item, "width"), 40.0);
            obj->height_perc = json_get_number_or_str(cJSON_GetObjectItem(item, "height"), 40.0);
            obj->x_perc = json_get_number_or_str(cJSON_GetObjectItem(item, "x"), 50.0);
            obj->y_perc = json_get_number_or_str(cJSON_GetObjectItem(item, "y"), 50.0);
            obj->rot_radians = json_get_number_or_str(cJSON_GetObjectItem(item, "rot"), 0.0) * G_PI / 180.0;

            objects = g_list_append(objects, obj);
        }
    }

    cJSON_Delete(root);

    if (out_ratio_x) *out_ratio_x = rx;
    if (out_ratio_y) *out_ratio_y = ry;
    if (out_base_color) *out_base_color = base_col;
    if (out_orientation) *out_orientation = ori;
    if (out_stripes) *out_stripes = stripes;
    if (out_objects) *out_objects = objects;

    return TRUE;
}

