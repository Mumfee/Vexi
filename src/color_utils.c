#include "color_utils.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

static const char *ordered_color_names[] = {
    "Black", "White", "Grey", "Red", "Pink", "Brown", "Orange", "Yellow", "Green", "Blue", "Purple"
};

const char* const* get_ordered_color_names(guint *out_count) {
    if (out_count) *out_count = G_N_ELEMENTS(ordered_color_names);
    return ordered_color_names;
}

void rgb_to_hls(double r, double g, double b, double *out_h, double *out_l, double *out_s) {
    double maxc = fmax(r, fmax(g, b));
    double minc = fmin(r, fmin(g, b));
    double l = (minc + maxc) / 2.0;

    if (fabs(minc - maxc) < 1e-6) {
        if (out_h) *out_h = 0.0;
        if (out_l) *out_l = l;
        if (out_s) *out_s = 0.0;
        return;
    }

    double s;
    if (l <= 0.5) {
        s = (maxc - minc) / (maxc + minc);
    } else {
        s = (maxc - minc) / (2.0 - maxc - minc);
    }

    double rc = (maxc - r) / (maxc - minc);
    double gc = (maxc - g) / (maxc - minc);
    double bc = (maxc - b) / (maxc - minc);

    double h;
    if (r == maxc) {
        h = bc - gc;
    } else if (g == maxc) {
        h = 2.0 + rc - bc;
    } else {
        h = 4.0 + gc - rc;
    }

    h = fmod(h / 6.0, 1.0);
    if (h < 0.0) h += 1.0;

    if (out_h) *out_h = h * 360.0;
    if (out_l) *out_l = l;
    if (out_s) *out_s = s;
}

const char* get_color_category(const GdkRGBA *rgba) {
    if (!rgba) return "Unknown";

    double h, l, s;
    rgb_to_hls(rgba->red, rgba->green, rgba->blue, &h, &l, &s);

    if (l > 0.92 && s < 0.25) return "White";
    if (l < 0.10) return "Black";
    if (s < 0.20 && l >= 0.10 && l <= 0.92) return "Grey";

    gboolean is_red = ((h <= 15.0 || h >= 345.0) && s > 0.20 && l > 0.10 && l < 0.92);
    if (is_red) return "Red";
    if (h > 15.0 && h <= 45.0 && s > 0.30 && l > 0.20 && l < 0.92) return "Orange";
    if (h > 45.0 && h <= 70.0 && s > 0.30 && l > 0.30 && l < 0.92) return "Yellow";
    if (h > 70.0 && h <= 160.0 && s > 0.20 && l > 0.15 && l < 0.92) return "Green";
    if (h > 190.0 && h <= 250.0 && s > 0.20 && l > 0.15 && l < 0.92) return "Blue";
    if (h > 250.0 && h <= 300.0 && s > 0.20 && l > 0.15 && l < 0.92) return "Purple";
    if (((h > 300.0 && h < 345.0) || h <= 10.0) && s > 0.20 && l >= 0.50 && l < 0.92 && !is_red) return "Pink";
    if (h > 15.0 && h <= 40.0 && s > 0.20 && l >= 0.10 && l <= 0.50) return "Brown";

    return "Other";
}

char* rgba_to_hex(const GdkRGBA *rgba, gboolean include_alpha) {
    int r = (int)round(rgba->red * 255.0);
    int g = (int)round(rgba->green * 255.0);
    int b = (int)round(rgba->blue * 255.0);
    int a = (int)round(rgba->alpha * 255.0);

    if (include_alpha) {
        return g_strdup_printf("#%02x%02x%02x%02x", r, g, b, a);
    } else {
        return g_strdup_printf("#%02x%02x%02x", r, g, b);
    }
}

static gboolean parse_hex_color(const char *hex_str, GdkRGBA *out_rgba) {
    if (!hex_str || hex_str[0] != '#') return FALSE;
    const char *p = hex_str + 1;
    int len = 0;
    while (p[len]) {
        if (!g_ascii_isxdigit(p[len])) return FALSE;
        len++;
    }

    unsigned int r = 0, g = 0, b = 0, a = 255;
    if (len == 3) {
        int hr = g_ascii_xdigit_value(p[0]);
        int hg = g_ascii_xdigit_value(p[1]);
        int hb = g_ascii_xdigit_value(p[2]);
        r = hr * 17;
        g = hg * 17;
        b = hb * 17;
        a = 255;
    } else if (len == 4) {
        int hr = g_ascii_xdigit_value(p[0]);
        int hg = g_ascii_xdigit_value(p[1]);
        int hb = g_ascii_xdigit_value(p[2]);
        int ha = g_ascii_xdigit_value(p[3]);
        r = hr * 17;
        g = hg * 17;
        b = hb * 17;
        a = ha * 17;
    } else if (len == 6) {
        r = (g_ascii_xdigit_value(p[0]) << 4) | g_ascii_xdigit_value(p[1]);
        g = (g_ascii_xdigit_value(p[2]) << 4) | g_ascii_xdigit_value(p[3]);
        b = (g_ascii_xdigit_value(p[4]) << 4) | g_ascii_xdigit_value(p[5]);
        a = 255;
    } else if (len == 8) {
        r = (g_ascii_xdigit_value(p[0]) << 4) | g_ascii_xdigit_value(p[1]);
        g = (g_ascii_xdigit_value(p[2]) << 4) | g_ascii_xdigit_value(p[3]);
        b = (g_ascii_xdigit_value(p[4]) << 4) | g_ascii_xdigit_value(p[5]);
        a = (g_ascii_xdigit_value(p[6]) << 4) | g_ascii_xdigit_value(p[7]);
    } else {
        return FALSE;
    }

    if (out_rgba) {
        out_rgba->red = r / 255.0;
        out_rgba->green = g / 255.0;
        out_rgba->blue = b / 255.0;
        out_rgba->alpha = a / 255.0;
    }
    return TRUE;
}

gboolean parse_color_string(const char *str, GdkRGBA *out_rgba) {
    if (!str || !*str) return FALSE;

    gchar *lower = g_ascii_strdown(str, -1);
    g_strstrip(lower);

    if (g_strcmp0(lower, "none") == 0 ||
        g_strcmp0(lower, "transparent") == 0 ||
        g_strcmp0(lower, "currentcolor") == 0) {
        g_free(lower);
        return FALSE;
    }

    gboolean ok = FALSE;
    if (lower[0] == '#') {
        ok = parse_hex_color(lower, out_rgba);
    }
    if (!ok) {
        ok = gdk_rgba_parse(out_rgba, lower);
    }

    g_free(lower);
    return ok;
}

const char* get_color_category_from_str(const char *color_str, GdkRGBA *out_rgba) {
    GdkRGBA rgba;
    if (!parse_color_string(color_str, &rgba)) {
        return NULL;
    }
    if (out_rgba) *out_rgba = rgba;
    return get_color_category(&rgba);
}

double color_distance(const GdkRGBA *c1, const GdkRGBA *c2) {
    if (!c1 || !c2) return 1000.0;
    double r_mean = (c1->red + c2->red) * 255.0 / 2.0;
    double dr = (c1->red - c2->red) * 255.0;
    double dg = (c1->green - c2->green) * 255.0;
    double db = (c1->blue - c2->blue) * 255.0;
    double weight_r = 2.0 + r_mean / 256.0;
    double weight_g = 4.0;
    double weight_b = 2.0 + (255.0 - r_mean) / 256.0;
    return sqrt(weight_r * dr * dr + weight_g * dg * dg + weight_b * db * db);
}

