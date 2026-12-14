#include "object_row.h"
#include "color_utils.h"
#include <stdlib.h>
#include <math.h>

static void on_text_changed(GtkEditable *editable, gpointer user_data) {
    ObjectRow *row = (ObjectRow*)user_data;
    if (row->block_signals) return;

    RenderObject *obj = row->object;
    const char *w_str = gtk_editable_get_text(GTK_EDITABLE(row->width_entry));
    const char *h_str = gtk_editable_get_text(GTK_EDITABLE(row->height_entry));
    const char *x_str = gtk_editable_get_text(GTK_EDITABLE(row->x_entry));
    const char *y_str = gtk_editable_get_text(GTK_EDITABLE(row->y_entry));
    const char *r_str = gtk_editable_get_text(GTK_EDITABLE(row->rot_entry));

    if (w_str && *w_str) obj->width_perc = fmax(0.1, g_strtod(w_str, NULL));
    if (h_str && *h_str) obj->height_perc = fmax(0.1, g_strtod(h_str, NULL));
    if (x_str && *x_str) obj->x_perc = g_strtod(x_str, NULL);
    if (y_str && *y_str) obj->y_perc = g_strtod(y_str, NULL);
    if (r_str && *r_str) obj->rot_radians = g_strtod(r_str, NULL) * G_PI / 180.0;

    // Proportional lock using stored aspect ratio (no compounding rounding drift)
    gboolean locked = gtk_check_button_get_active(GTK_CHECK_BUTTON(row->lock_check));
    if (locked && row->locked_aspect_ratio > 0.0) {
        if (editable == GTK_EDITABLE(row->width_entry)) {
            obj->height_perc = fmax(0.1, round((obj->width_perc / row->locked_aspect_ratio) * 100.0) / 100.0);
            row->block_signals = TRUE;
            gchar *new_h_str = g_strdup_printf("%.4g", obj->height_perc);
            gtk_editable_set_text(GTK_EDITABLE(row->height_entry), new_h_str);
            g_free(new_h_str);
            row->block_signals = FALSE;
        } else if (editable == GTK_EDITABLE(row->height_entry)) {
            obj->width_perc = fmax(0.1, round((obj->height_perc * row->locked_aspect_ratio) * 100.0) / 100.0);
            row->block_signals = TRUE;
            gchar *new_w_str = g_strdup_printf("%.4g", obj->width_perc);
            gtk_editable_set_text(GTK_EDITABLE(row->width_entry), new_w_str);
            g_free(new_w_str);
            row->block_signals = FALSE;
        }
    } else if (!locked && obj->height_perc > 0.0) {
        row->locked_aspect_ratio = obj->width_perc / obj->height_perc;
    }

    if (row->on_update) {
        row->on_update(row, row->user_data);
    }
}

static void on_lock_toggled(GtkCheckButton *check, gpointer user_data) {
    ObjectRow *row = (ObjectRow*)user_data;
    if (gtk_check_button_get_active(check) && row->object && row->object->height_perc > 0.0) {
        row->locked_aspect_ratio = row->object->width_perc / row->object->height_perc;
    }
}

static void on_center_h_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (!row || !row->object) return;
    row->object->x_perc = 50.0;
    object_row_sync_from_object(row);
    if (row->on_update) row->on_update(row, row->user_data);
}

static void on_center_v_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (!row || !row->object) return;
    row->object->y_perc = 50.0;
    object_row_sync_from_object(row);
    if (row->on_update) row->on_update(row, row->user_data);
}

static void on_duplicate_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (row && row->on_duplicate) {
        row->on_duplicate(row, row->user_data);
    }
}

static void on_flip_toggled(GtkCheckButton *check, gpointer user_data) {
    ObjectRow *row = (ObjectRow*)user_data;
    if (row->block_signals) return;

    if (GTK_WIDGET(check) == row->flip_h_check) {
        row->object->hflip = gtk_check_button_get_active(check);
    } else if (GTK_WIDGET(check) == row->flip_v_check) {
        row->object->vflip = gtk_check_button_get_active(check);
    }

    if (row->preview_area) {
        gtk_widget_queue_draw(row->preview_area);
    }

    if (row->on_update) {
        row->on_update(row, row->user_data);
    }
}

static void on_row_click(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
    (void)n_press;
    ObjectRow *row = (ObjectRow*)user_data;
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    GtkWidget *picked = w ? gtk_widget_pick(w, x, y, GTK_PICK_DEFAULT) : NULL;
    if (picked && (GTK_IS_BUTTON(picked) || gtk_widget_get_ancestor(picked, GTK_TYPE_BUTTON) != NULL)) {
        return;
    }
    if (row && row->on_focus) {
        row->on_focus(row->object, row->user_data);
    }
}

static void on_move_up_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (row && row->on_move) {
        row->on_move(row, -1, row->user_data);
    }
}

static void on_move_down_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (row && row->on_move) {
        row->on_move(row, 1, row->user_data);
    }
}

static void on_delete_btn_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ObjectRow *row = (ObjectRow*)user_data;
    if (row && row->on_delete) {
        row->on_delete(row, row->user_data);
    }
}

static void on_color_set(SquareColorButton *btn, gpointer user_data) {
    ObjectRow *row = (ObjectRow*)user_data;
    square_color_button_get_rgba(btn, &row->object->color);
    if (row->preview_area) {
        gtk_widget_queue_draw(row->preview_area);
    }
    if (row->on_update) {
        row->on_update(row, row->user_data);
    }
}

static void on_preview_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    ObjectRow *row = (ObjectRow*)user_data;
    if (!row || !row->object) return;

    RenderObject *obj = row->object;

    if (obj->type == OBJ_TYPE_SVG) {
        // Draw rounded background tile so dark/light emblems pop cleanly
        double r = 4.0;
        cairo_new_sub_path(cr);
        cairo_arc(cr, (double)width - r, r, r, -G_PI / 2.0, 0);
        cairo_arc(cr, (double)width - r, (double)height - r, r, 0, G_PI / 2.0);
        cairo_arc(cr, r, (double)height - r, r, G_PI / 2.0, G_PI);
        cairo_arc(cr, r, r, r, G_PI, 3.0 * G_PI / 2.0);
        cairo_close_path(cr);

        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.08);
        cairo_fill_preserve(cr);

        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.25);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);

        if (obj->rsvg_handle) {
            double w = (obj->intrinsic_w > 0.0) ? obj->intrinsic_w : 32.0;
            double h = (obj->intrinsic_h > 0.0) ? obj->intrinsic_h : 32.0;

            double pad = 3.0;
            double avail_w = fmax(1.0, (double)width - pad * 2.0);
            double avail_h = fmax(1.0, (double)height - pad * 2.0);

            double scale = fmin(avail_w / w, avail_h / h);

            cairo_save(cr);
            cairo_translate(cr, (double)width / 2.0, (double)height / 2.0);
            cairo_scale(cr, (obj->hflip ? -1.0 : 1.0) * scale, (obj->vflip ? -1.0 : 1.0) * scale);
            cairo_translate(cr, -w / 2.0, -h / 2.0);

            RsvgRectangle viewport = { 0.0, 0.0, w, h };
            rsvg_handle_render_document(obj->rsvg_handle, cr, &viewport, NULL);
            cairo_restore(cr);
        }
    } else if (obj->type == OBJ_TYPE_RECT) {
        double pad = 3.0;
        double size = fmax(1.0, fmin((double)width, (double)height) - (pad * 2.0));
        double x = ((double)width - size) / 2.0;
        double y = ((double)height - size) / 2.0;
        double r = 4.0;

        cairo_save(cr);
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + size - r, y + r, r, -G_PI / 2.0, 0);
        cairo_arc(cr, x + size - r, y + size - r, r, 0, G_PI / 2.0);
        cairo_arc(cr, x + r, y + size - r, r, G_PI / 2.0, G_PI);
        cairo_arc(cr, x + r, y + r, r, G_PI, 3.0 * G_PI / 2.0);
        cairo_close_path(cr);

        gdk_cairo_set_source_rgba(cr, &obj->color);
        cairo_fill_preserve(cr);

        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.3);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        cairo_restore(cr);
    } else if (obj->type == OBJ_TYPE_CIRCLE) {
        double pad = 3.0;
        double size = fmax(1.0, fmin((double)width, (double)height) - (pad * 2.0));
        double radius = size / 2.0;
        double cx = (double)width / 2.0;
        double cy = (double)height / 2.0;

        cairo_save(cr);
        cairo_arc(cr, cx, cy, radius, 0, 2.0 * G_PI);
        gdk_cairo_set_source_rgba(cr, &obj->color);
        cairo_fill_preserve(cr);

        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.3);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
}

typedef struct {
    ObjectRow *row;
    int group_id;
    char *category_name;
    GdkRGBA initial_rgba;
} SvgColorMeta;

static void free_svg_color_meta(gpointer data) {
    SvgColorMeta *meta = (SvgColorMeta*)data;
    if (!meta) return;
    g_free(meta->category_name);
    g_free(meta);
}

static SvgColorMeta* find_best_cluster(GList *clusters, const GdkRGBA *rgba) {
    SvgColorMeta *best = NULL;
    double min_dist = 100000.0;
    for (GList *l = clusters; l != NULL; l = l->next) {
        SvgColorMeta *m = (SvgColorMeta*)l->data;
        double d = color_distance(rgba, &m->initial_rgba);
        if (d < min_dist) {
            min_dist = d;
            best = m;
        }
    }
    return best;
}

static SvgColorMeta* find_cluster_by_id(GList *clusters, int group_id) {
    for (GList *l = clusters; l != NULL; l = l->next) {
        SvgColorMeta *m = (SvgColorMeta*)l->data;
        if (m->group_id == group_id) return m;
    }
    return NULL;
}

static gint compare_clusters_by_id(gconstpointer a, gconstpointer b) {
    const SvgColorMeta *m1 = (const SvgColorMeta*)a;
    const SvgColorMeta *m2 = (const SvgColorMeta*)b;
    return m1->group_id - m2->group_id;
}

static gint compare_clusters_luminance(gconstpointer a, gconstpointer b) {
    const SvgColorMeta *m1 = (const SvgColorMeta*)a;
    const SvgColorMeta *m2 = (const SvgColorMeta*)b;
    double lum1 = 0.299 * m1->initial_rgba.red + 0.587 * m1->initial_rgba.green + 0.114 * m1->initial_rgba.blue;
    double lum2 = 0.299 * m2->initial_rgba.red + 0.587 * m2->initial_rgba.green + 0.114 * m2->initial_rgba.blue;
    if (lum1 < lum2) return -1;
    if (lum1 > lum2) return 1;
    return 0;
}

static gboolean tag_attr_cb(const GMatchInfo *match_info, GString *res, gpointer user_data) {
    GList *clusters = (GList*)user_data;
    char *attr = g_match_info_fetch(match_info, 1);
    char *val = g_match_info_fetch(match_info, 2);

    GdkRGBA rgba;
    if (val && parse_color_string(val, &rgba) && rgba.alpha > 0.01) {
        SvgColorMeta *best = find_best_cluster(clusters, &rgba);
        if (best) {
            g_string_append_printf(res, "data-cg-%s=\"%d\" %s=\"%s\"", attr, best->group_id, attr, val);
        } else {
            char *full = g_match_info_fetch(match_info, 0);
            g_string_append(res, full);
            g_free(full);
        }
    } else {
        char *full = g_match_info_fetch(match_info, 0);
        g_string_append(res, full);
        g_free(full);
    }

    g_free(attr);
    g_free(val);
    return FALSE;
}

static gboolean tag_style_cb(const GMatchInfo *match_info, GString *res, gpointer user_data) {
    GList *clusters = (GList*)user_data;
    char *prop = g_match_info_fetch(match_info, 1);
    char *val = g_match_info_fetch(match_info, 2);

    GdkRGBA rgba;
    if (val && parse_color_string(val, &rgba) && rgba.alpha > 0.01) {
        SvgColorMeta *best = find_best_cluster(clusters, &rgba);
        if (best) {
            g_string_append_printf(res, "/*cg%d*/%s:%s", best->group_id, prop, val);
        } else {
            char *full = g_match_info_fetch(match_info, 0);
            g_string_append(res, full);
            g_free(full);
        }
    } else {
        char *full = g_match_info_fetch(match_info, 0);
        g_string_append(res, full);
        g_free(full);
    }

    g_free(prop);
    g_free(val);
    return FALSE;
}

gchar* tag_svg_colors(const gchar *svg_bytes, gsize svg_len, double cluster_threshold) {
    if (!svg_bytes || svg_len == 0) return NULL;

    // If already tagged, return a duplicate
    if (strstr(svg_bytes, "data-cg-") != NULL || strstr(svg_bytes, "/*cg") != NULL) {
        return g_strndup(svg_bytes, svg_len);
    }

    GList *clusters = NULL;

    GRegex *re = g_regex_new("\\b(?:fill|stroke|stop-color|flood-color)\\b\\s*=\\s*[\"']([^\"']+)[\"']|\\b(?:fill|stroke|stop-color|flood-color)\\b\\s*:\\s*([^;\"'}\\r\\n]+)", G_REGEX_CASELESS, 0, NULL);
    GMatchInfo *match = NULL;

    if (re && g_regex_match_full(re, svg_bytes, svg_len, 0, 0, &match, NULL)) {
        while (g_match_info_matches(match)) {
            char *col_str = g_match_info_fetch(match, 1);
            if (!col_str || !*col_str) {
                g_free(col_str);
                col_str = g_match_info_fetch(match, 2);
            }
            if (col_str) g_strstrip(col_str);

            if (col_str && *col_str) {
                GdkRGBA rgba;
                if (parse_color_string(col_str, &rgba) && rgba.alpha > 0.01) {
                    SvgColorMeta *best_cluster = NULL;
                    double min_dist = 100000.0;
                    for (GList *l = clusters; l != NULL; l = l->next) {
                        SvgColorMeta *m = (SvgColorMeta*)l->data;
                        double d = color_distance(&rgba, &m->initial_rgba);
                        if (d < cluster_threshold && d < min_dist) {
                            min_dist = d;
                            best_cluster = m;
                        }
                    }

                    if (!best_cluster) {
                        SvgColorMeta *meta = g_new0(SvgColorMeta, 1);
                        meta->initial_rgba = rgba;
                        meta->category_name = g_strdup(get_color_category(&rgba));
                        clusters = g_list_append(clusters, meta);
                    }
                }
            }
            g_free(col_str);
            g_match_info_next(match, NULL);
        }
    }
    if (match) g_match_info_free(match);
    if (re) g_regex_unref(re);

    gchar *content = NULL;

    if (clusters == NULL) {
        // Fallback untagged SVG: inject data-cg-root="0" style="fill:#000000;"
        content = g_strndup(svg_bytes, svg_len);
        GRegex *svg_tag_re = g_regex_new("<svg\\b([^>]*)>", G_REGEX_CASELESS, 0, NULL);
        GMatchInfo *s_match = NULL;
        if (svg_tag_re && g_regex_match(svg_tag_re, content, 0, &s_match)) {
            char *attrs = g_match_info_fetch(s_match, 1);
            char *new_svg_tag = g_strdup_printf("<svg data-cg-root=\"0\" style=\"fill:#000000;\"%s>", attrs ? attrs : "");
            g_free(attrs);
            char *replaced = g_regex_replace_literal(svg_tag_re, content, -1, 0, new_svg_tag, 0, NULL);
            if (replaced) {
                g_free(content);
                content = replaced;
            }
            g_free(new_svg_tag);
        }
        if (s_match) g_match_info_free(s_match);
        if (svg_tag_re) g_regex_unref(svg_tag_re);
    } else {
        // Sort clusters dark to light by luminance
        clusters = g_list_sort(clusters, compare_clusters_luminance);

        // Assign group IDs: 0, 1, 2, ...
        int gid = 0;
        for (GList *l = clusters; l != NULL; l = l->next) {
            SvgColorMeta *m = (SvgColorMeta*)l->data;
            m->group_id = gid++;
        }

        content = g_strndup(svg_bytes, svg_len);

        // Tag attributes (negative lookbehind ensures we never match data-cg-*)
        GRegex *tag_attr_re = g_regex_new("(?<![a-zA-Z0-9_-])(fill|stroke|stop-color|flood-color)\\s*=\\s*[\"']([^\"']+)[\"']", G_REGEX_CASELESS, 0, NULL);
        if (tag_attr_re) {
            char *tagged1 = g_regex_replace_eval(tag_attr_re, content, -1, 0, 0, tag_attr_cb, clusters, NULL);
            if (tagged1) {
                g_free(content);
                content = tagged1;
            }
            g_regex_unref(tag_attr_re);
        }

        // Tag styles (negative lookbehind ensures we never match already tagged /*cg...*/)
        GRegex *tag_style_re = g_regex_new("(?<![a-zA-Z0-9_/-])(fill|stroke|stop-color|flood-color)\\s*:\\s*([^;\"'}\\r\\n]+)", G_REGEX_CASELESS, 0, NULL);
        if (tag_style_re) {
            char *tagged2 = g_regex_replace_eval(tag_style_re, content, -1, 0, 0, tag_style_cb, clusters, NULL);
            if (tagged2) {
                g_free(content);
                content = tagged2;
            }
            g_regex_unref(tag_style_re);
        }

        g_list_free_full(clusters, free_svg_color_meta);
    }

    return content;
}

void on_svg_color_set(SquareColorButton *btn, gpointer user_data) {
    SvgColorMeta *meta = (SvgColorMeta*)user_data;
    if (!meta || !meta->row) return;

    ObjectRow *row = meta->row;
    RenderObject *obj = row->object;
    if (!obj || !obj->svg_bytes || obj->svg_len == 0) return;

    GdkRGBA new_col;
    square_color_button_get_rgba(btn, &new_col);
    char *new_hex = rgba_to_hex(&new_col, FALSE);

    gchar *content = g_strndup(obj->svg_bytes, obj->svg_len);

    // 1. Fallback untagged root SVG:
    if (meta->group_id == 0 && strstr(content, "data-cg-root=\"0\"")) {
        GRegex *svg_root_re = g_regex_new("<svg\\b([^>]*)>", G_REGEX_CASELESS, 0, NULL);
        GMatchInfo *s_match = NULL;
        if (svg_root_re && g_regex_match(svg_root_re, content, 0, &s_match)) {
            char *attrs = g_match_info_fetch(s_match, 1);
            GRegex *style_re = g_regex_new("fill:[^;\"]+", G_REGEX_CASELESS, 0, NULL);
            char *repl_style = g_strdup_printf("fill:%s", new_hex);
            char *new_attrs = g_regex_replace_literal(style_re, attrs, -1, 0, repl_style, 0, NULL);
            char *new_tag = g_strdup_printf("<svg%s>", new_attrs ? new_attrs : attrs);
            char *tmp = g_regex_replace_literal(svg_root_re, content, -1, 0, new_tag, 0, NULL);
            if (tmp) {
                g_free(content);
                content = tmp;
            }
            g_free(new_tag);
            g_free(new_attrs);
            g_free(repl_style);
            g_regex_unref(style_re);
            g_free(attrs);
        }
        if (s_match) g_match_info_free(s_match);
        if (svg_root_re) g_regex_unref(svg_root_re);
    }

    // 2. Replace all tagged attributes for this specific group:
    char *pat_attr = g_strdup_printf("\\bdata-cg-([a-zA-Z0-9_-]+)=\"%d\"\\s+([a-zA-Z0-9_-]+)=[\"'][^\"']*[\"']", meta->group_id);
    char *repl_attr = g_strdup_printf("data-cg-\\1=\"%d\" \\2=\"%s\"", meta->group_id, new_hex);
    GRegex *re_attr = g_regex_new(pat_attr, G_REGEX_CASELESS, 0, NULL);
    if (re_attr) {
        char *tmp = g_regex_replace(re_attr, content, -1, 0, repl_attr, 0, NULL);
        if (tmp) {
            g_free(content);
            content = tmp;
        }
        g_regex_unref(re_attr);
    }
    g_free(pat_attr);
    g_free(repl_attr);

    // 3. Replace all tagged style properties for this specific group:
    char *pat_style = g_strdup_printf("/\\*cg%d\\*/([a-zA-Z0-9_-]+):\\s*[^;\"'}\\r\\n]+", meta->group_id);
    char *repl_style = g_strdup_printf("/*cg%d*/\\1:%s", meta->group_id, new_hex);
    GRegex *re_style = g_regex_new(pat_style, G_REGEX_CASELESS, 0, NULL);
    if (re_style) {
        char *tmp = g_regex_replace(re_style, content, -1, 0, repl_style, 0, NULL);
        if (tmp) {
            g_free(content);
            content = tmp;
        }
        g_regex_unref(re_style);
    }
    g_free(pat_style);
    g_free(repl_style);

    meta->initial_rgba = new_col;

    // Update tooltip
    char *tip = g_strdup_printf("%s (%s)", meta->category_name ? meta->category_name : "Color", new_hex);
    gtk_widget_set_tooltip_text(square_color_button_get_widget(btn), tip);
    g_free(tip);

    render_object_set_svg_data(obj, content, strlen(content));
    g_free(content);
    g_free(new_hex);

    if (row->preview_area) {
        gtk_widget_queue_draw(row->preview_area);
    }

    if (row->on_update) {
        row->on_update(row, row->user_data);
    }
}

static void populate_svg_color_buttons(ObjectRow *row) {
    RenderObject *obj = row->object;
    if (!obj->svg_bytes || obj->svg_len == 0) return;

    gboolean is_already_tagged = (strstr(obj->svg_bytes, "data-cg-") != NULL ||
                                  strstr(obj->svg_bytes, "/*cg") != NULL);

    if (!is_already_tagged) {
        gchar *tagged = tag_svg_colors(obj->svg_bytes, obj->svg_len, COLOR_CLUSTER_THRESHOLD);
        if (tagged) {
            render_object_set_svg_data(obj, tagged, strlen(tagged));
            g_free(tagged);
        }
    }

    GList *clusters = NULL;

    // SVG is now guaranteed tagged: extract existing groups directly from tags!
    GRegex *re_attr = g_regex_new("\\bdata-cg-[a-zA-Z0-9_-]+=\"(\\d+)\"\\s+[a-zA-Z0-9_-]+=[\"']([^\"']+)[\"']", 0, 0, NULL);
    GMatchInfo *match = NULL;
    if (re_attr && g_regex_match_full(re_attr, obj->svg_bytes, obj->svg_len, 0, 0, &match, NULL)) {
        while (g_match_info_matches(match)) {
            char *gid_str = g_match_info_fetch(match, 1);
            char *col_str = g_match_info_fetch(match, 2);
            int gid = atoi(gid_str);
            if (!find_cluster_by_id(clusters, gid)) {
                GdkRGBA rgba;
                if (parse_color_string(col_str, &rgba)) {
                    SvgColorMeta *m = g_new0(SvgColorMeta, 1);
                    m->row = row;
                    m->group_id = gid;
                    m->initial_rgba = rgba;
                    m->category_name = g_strdup(get_color_category(&rgba));
                    clusters = g_list_append(clusters, m);
                }
            }
            g_free(gid_str);
            g_free(col_str);
            g_match_info_next(match, NULL);
        }
    }
    if (match) g_match_info_free(match);
    if (re_attr) g_regex_unref(re_attr);

    GRegex *re_style = g_regex_new("/\\*cg(\\d+)\\*/[a-zA-Z0-9_-]+:\\s*([^;\"'}\\r\\n]+)", 0, 0, NULL);
    match = NULL;
    if (re_style && g_regex_match_full(re_style, obj->svg_bytes, obj->svg_len, 0, 0, &match, NULL)) {
        while (g_match_info_matches(match)) {
            char *gid_str = g_match_info_fetch(match, 1);
            char *col_str = g_match_info_fetch(match, 2);
            int gid = atoi(gid_str);
            if (!find_cluster_by_id(clusters, gid)) {
                GdkRGBA rgba;
                if (parse_color_string(col_str, &rgba)) {
                    SvgColorMeta *m = g_new0(SvgColorMeta, 1);
                    m->row = row;
                    m->group_id = gid;
                    m->initial_rgba = rgba;
                    m->category_name = g_strdup(get_color_category(&rgba));
                    clusters = g_list_append(clusters, m);
                }
            }
            g_free(gid_str);
            g_free(col_str);
            g_match_info_next(match, NULL);
        }
    }
    if (match) g_match_info_free(match);
    if (re_style) g_regex_unref(re_style);

    // Check fallback root tag
    if (strstr(obj->svg_bytes, "data-cg-root=\"0\"") && !find_cluster_by_id(clusters, 0)) {
        GRegex *re_root = g_regex_new("<svg[^>]*data-cg-root=\"0\"[^>]*style=\"[^\"]*fill:([^;\"]+)", 0, 0, NULL);
        match = NULL;
        if (re_root && g_regex_match_full(re_root, obj->svg_bytes, obj->svg_len, 0, 0, &match, NULL)) {
            if (g_match_info_matches(match)) {
                char *col_str = g_match_info_fetch(match, 1);
                GdkRGBA rgba;
                if (parse_color_string(col_str, &rgba)) {
                    SvgColorMeta *m = g_new0(SvgColorMeta, 1);
                    m->row = row;
                    m->group_id = 0;
                    m->initial_rgba = rgba;
                    m->category_name = g_strdup(get_color_category(&rgba));
                    clusters = g_list_append(clusters, m);
                }
                g_free(col_str);
            }
        }
        if (match) g_match_info_free(match);
        if (re_root) g_regex_unref(re_root);
    }

    clusters = g_list_sort(clusters, compare_clusters_by_id);

    // Now populate the color buttons from clusters
    guint n_colors = g_list_length(clusters);
    int max_cols = 4;
    if (n_colors <= 4) {
        max_cols = n_colors > 0 ? n_colors : 1;
    } else if (n_colors <= 6) {
        max_cols = (n_colors + 1) / 2;
    } else {
        max_cols = 4;
    }

    int col = 0;
    int row_idx = 0;
    for (GList *l = clusters; l != NULL; l = l->next) {
        SvgColorMeta *meta = (SvgColorMeta*)l->data;
        SquareColorButton *btn = square_color_button_new(&meta->initial_rgba, on_svg_color_set, meta);
        char *hex = rgba_to_hex(&meta->initial_rgba, FALSE);
        char *tip = g_strdup_printf("%s (%s)", meta->category_name ? meta->category_name : "Color", hex);
        gtk_widget_set_tooltip_text(square_color_button_get_widget(btn), tip);
        g_free(hex);
        g_free(tip);

        gtk_grid_attach(GTK_GRID(row->colors_box), square_color_button_get_widget(btn), col, row_idx, 1, 1);
        col++;
        if (col >= max_cols) {
            col = 0;
            row_idx++;
        }

        row->svg_color_metas = g_list_append(row->svg_color_metas, meta);
    }
    g_list_free(clusters);
}

ObjectRow* object_row_new(RenderObject *obj,
                          ObjectRowDeleteCallback on_delete,
                          ObjectRowUpdateCallback on_update,
                          ObjectRowFocusCallback on_focus,
                          ObjectRowMoveCallback on_move,
                          ObjectRowDuplicateCallback on_duplicate,
                          gpointer user_data) {
    ObjectRow *row = g_new0(ObjectRow, 1);
    row->object = obj;
    row->on_delete = on_delete;
    row->on_update = on_update;
    row->on_focus = on_focus;
    row->on_move = on_move;
    row->on_duplicate = on_duplicate;
    row->user_data = user_data;
    row->locked_aspect_ratio = (obj->height_perc > 0.0) ? (obj->width_perc / obj->height_perc) : 1.0;
    obj->row_widget = row;

    row->expander_row = ADW_EXPANDER_ROW(adw_expander_row_new());
    adw_expander_row_set_show_enable_switch(row->expander_row, FALSE);

    // Title
    const char *title = (obj->type == OBJ_TYPE_RECT) ? "Rectangle" :
                        ((obj->type == OBJ_TYPE_CIRCLE) ? "Circle" : "");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->expander_row), title);

    // 1. Prefix: Container with Preview Icon + Colors Grid
    GtkWidget *prefix_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_valign(prefix_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(prefix_box, 4);
    gtk_widget_set_margin_bottom(prefix_box, 4);

    row->preview_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(row->preview_area, 32, 32);
    gtk_widget_set_valign(row->preview_area, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(row->preview_area, GTK_ALIGN_CENTER);
    const char *tip = (obj->type == OBJ_TYPE_RECT) ? "Rectangle" :
                      ((obj->type == OBJ_TYPE_CIRCLE) ? "Circle" : "Emblem");
    gtk_widget_set_tooltip_text(row->preview_area, tip);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(row->preview_area), on_preview_draw, row, NULL);
    gtk_box_append(GTK_BOX(prefix_box), row->preview_area);

    row->colors_box = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(row->colors_box), 4);
    gtk_grid_set_column_spacing(GTK_GRID(row->colors_box), 4);
    gtk_widget_set_valign(row->colors_box, GTK_ALIGN_CENTER);

    if (obj->type == OBJ_TYPE_RECT || obj->type == OBJ_TYPE_CIRCLE) {
        SquareColorButton *col_btn = square_color_button_new(&obj->color, on_color_set, row);
        gtk_grid_attach(GTK_GRID(row->colors_box), square_color_button_get_widget(col_btn), 0, 0, 1, 1);
    } else if (obj->type == OBJ_TYPE_SVG) {
        populate_svg_color_buttons(row);
    }
    gtk_box_append(GTK_BOX(prefix_box), row->colors_box);

    adw_expander_row_add_prefix(row->expander_row, prefix_box);

    // 2. Suffix: Move Up, Move Down, Duplicate, Delete buttons
    GtkWidget *suffix_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_valign(suffix_box, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(suffix_box, "linked");

    row->move_up_btn = gtk_button_new_from_icon_name("go-up-symbolic");
    gtk_widget_set_tooltip_text(row->move_up_btn, "Move Layer Up");
    gtk_widget_set_size_request(row->move_up_btn, 30, 30);
    if (row->on_move) g_signal_connect(row->move_up_btn, "clicked", G_CALLBACK(on_move_up_btn_clicked), row);
    gtk_box_append(GTK_BOX(suffix_box), row->move_up_btn);

    row->move_down_btn = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_set_tooltip_text(row->move_down_btn, "Move Layer Down");
    gtk_widget_set_size_request(row->move_down_btn, 30, 30);
    if (row->on_move) g_signal_connect(row->move_down_btn, "clicked", G_CALLBACK(on_move_down_btn_clicked), row);
    gtk_box_append(GTK_BOX(suffix_box), row->move_down_btn);

    row->duplicate_btn = gtk_button_new_from_icon_name("edit-copy-symbolic");
    gtk_widget_set_tooltip_text(row->duplicate_btn, "Duplicate Object (Ctrl+D)");
    gtk_widget_set_size_request(row->duplicate_btn, 30, 30);
    if (row->on_duplicate) g_signal_connect(row->duplicate_btn, "clicked", G_CALLBACK(on_duplicate_btn_clicked), row);
    gtk_box_append(GTK_BOX(suffix_box), row->duplicate_btn);

    row->delete_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_set_tooltip_text(row->delete_btn, "Delete Object");
    gtk_widget_set_size_request(row->delete_btn, 30, 30);
    if (row->on_delete) g_signal_connect(row->delete_btn, "clicked", G_CALLBACK(on_delete_btn_clicked), row);
    gtk_box_append(GTK_BOX(suffix_box), row->delete_btn);

    adw_expander_row_add_suffix(row->expander_row, suffix_box);

    // 3. Size % row (Width, Height, Lock)
    AdwActionRow *size_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(size_row), "Size %");

    row->width_entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->width_entry), "Width");
    adw_expander_row_add_row(row->expander_row, row->width_entry);

    row->height_entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->height_entry), "Height");
    adw_expander_row_add_row(row->expander_row, row->height_entry);

    row->lock_check = gtk_check_button_new_with_label("Lock Size");
    if (obj->type == OBJ_TYPE_SVG) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(row->lock_check), TRUE);
    }
    g_signal_connect(row->lock_check, "toggled", G_CALLBACK(on_lock_toggled), row);
    adw_action_row_add_suffix(size_row, row->lock_check);
    adw_expander_row_add_row(row->expander_row, GTK_WIDGET(size_row));

    // 4. Position % (Center X, Center Y, Quick Align)
    row->x_entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->x_entry), "Center X %");
    adw_expander_row_add_row(row->expander_row, row->x_entry);

    row->y_entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->y_entry), "Center Y %");
    adw_expander_row_add_row(row->expander_row, row->y_entry);

    AdwActionRow *align_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(align_row), "Align");
    GtkWidget *align_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(align_box, GTK_ALIGN_CENTER);

    GtkWidget *center_h_btn = gtk_button_new_with_label("Center H");
    gtk_widget_set_tooltip_text(center_h_btn, "Center Horizontally (X = 50%)");
    g_signal_connect(center_h_btn, "clicked", G_CALLBACK(on_center_h_clicked), row);
    gtk_box_append(GTK_BOX(align_box), center_h_btn);

    GtkWidget *center_v_btn = gtk_button_new_with_label("Center V");
    gtk_widget_set_tooltip_text(center_v_btn, "Center Vertically (Y = 50%)");
    g_signal_connect(center_v_btn, "clicked", G_CALLBACK(on_center_v_clicked), row);
    gtk_box_append(GTK_BOX(align_box), center_v_btn);

    adw_action_row_add_suffix(align_row, align_box);
    adw_expander_row_add_row(row->expander_row, GTK_WIDGET(align_row));

    // 5. Rotation row
    row->rot_entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row->rot_entry), "Rotate (deg)");
    adw_expander_row_add_row(row->expander_row, row->rot_entry);

    // 6. For SVG: Flip controls
    if (obj->type == OBJ_TYPE_SVG) {
        AdwActionRow *flip_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(flip_row), "Flip");

        GtkWidget *flip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        row->flip_h_check = gtk_check_button_new_with_label("Horizontal");
        row->flip_v_check = gtk_check_button_new_with_label("Vertical");

        g_signal_connect(row->flip_h_check, "toggled", G_CALLBACK(on_flip_toggled), row);
        g_signal_connect(row->flip_v_check, "toggled", G_CALLBACK(on_flip_toggled), row);

        gtk_box_append(GTK_BOX(flip_box), row->flip_h_check);
        gtk_box_append(GTK_BOX(flip_box), row->flip_v_check);
        adw_action_row_add_suffix(flip_row, flip_box);
        adw_expander_row_add_row(row->expander_row, GTK_WIDGET(flip_row));
    }

    // Connect text entry handlers
    g_signal_connect(row->width_entry, "changed", G_CALLBACK(on_text_changed), row);
    g_signal_connect(row->height_entry, "changed", G_CALLBACK(on_text_changed), row);
    g_signal_connect(row->x_entry, "changed", G_CALLBACK(on_text_changed), row);
    g_signal_connect(row->y_entry, "changed", G_CALLBACK(on_text_changed), row);
    g_signal_connect(row->rot_entry, "changed", G_CALLBACK(on_text_changed), row);

    // Focus gesture
    GtkGesture *gesture = gtk_gesture_click_new();
    g_signal_connect(gesture, "pressed", G_CALLBACK(on_row_click), row);
    gtk_widget_add_controller(GTK_WIDGET(row->expander_row), GTK_EVENT_CONTROLLER(gesture));

    object_row_sync_from_object(row);

    return row;
}

void object_row_free(ObjectRow *row) {
    if (!row) return;

    if (row->object && row->object->row_widget == row) {
        row->object->row_widget = NULL;
    }

    if (row->preview_area) {
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(row->preview_area), NULL, NULL, NULL);
    }

    if (row->svg_color_metas) {
        g_list_free_full(row->svg_color_metas, free_svg_color_meta);
        row->svg_color_metas = NULL;
    }

    g_free(row);
}

GtkWidget* object_row_get_widget(ObjectRow *row) {
    return row ? GTK_WIDGET(row->expander_row) : NULL;
}

void object_row_sync_from_object(ObjectRow *row) {
    if (!row || !row->object) return;
    row->block_signals = TRUE;

    RenderObject *obj = row->object;
    if (obj->height_perc > 0.0) {
        row->locked_aspect_ratio = obj->width_perc / obj->height_perc;
    }
    gchar *w_str = g_strdup_printf("%.4g", obj->width_perc);
    gchar *h_str = g_strdup_printf("%.4g", obj->height_perc);
    gchar *x_str = g_strdup_printf("%.4g", obj->x_perc);
    gchar *y_str = g_strdup_printf("%.4g", obj->y_perc);
    gchar *r_str = g_strdup_printf("%.4g", obj->rot_radians * 180.0 / G_PI);

    gtk_editable_set_text(GTK_EDITABLE(row->width_entry), w_str);
    gtk_editable_set_text(GTK_EDITABLE(row->height_entry), h_str);
    gtk_editable_set_text(GTK_EDITABLE(row->x_entry), x_str);
    gtk_editable_set_text(GTK_EDITABLE(row->y_entry), y_str);
    gtk_editable_set_text(GTK_EDITABLE(row->rot_entry), r_str);

    if (row->flip_h_check) gtk_check_button_set_active(GTK_CHECK_BUTTON(row->flip_h_check), obj->hflip);
    if (row->flip_v_check) gtk_check_button_set_active(GTK_CHECK_BUTTON(row->flip_v_check), obj->vflip);

    if (row->preview_area) {
        gtk_widget_queue_draw(row->preview_area);
    }

    g_free(w_str); g_free(h_str); g_free(x_str); g_free(y_str); g_free(r_str);
    row->block_signals = FALSE;
}

void object_row_set_move_sensitivity(ObjectRow *row, gboolean can_move_up, gboolean can_move_down) {
    if (!row) return;
    gtk_widget_set_sensitive(row->move_up_btn, can_move_up);
    gtk_widget_set_sensitive(row->move_down_btn, can_move_down);
}
