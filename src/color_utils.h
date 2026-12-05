#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

void rgb_to_hls(double r, double g, double b, double *out_h, double *out_l, double *out_s);

const char* get_color_category(const GdkRGBA *rgba);

const char* get_color_category_from_str(const char *color_str, GdkRGBA *out_rgba);

char* rgba_to_hex(const GdkRGBA *rgba, gboolean include_alpha);

gboolean parse_color_string(const char *str, GdkRGBA *out_rgba);

const char* const* get_ordered_color_names(guint *out_count);

double color_distance(const GdkRGBA *c1, const GdkRGBA *c2);

G_END_DECLS
