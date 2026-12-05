#include "flag_generator.h"
#include "color_utils.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

typedef enum {
    HUE_FAMILY_NEUTRAL = 0,
    HUE_FAMILY_RED,
    HUE_FAMILY_ORANGE,
    HUE_FAMILY_YELLOW,
    HUE_FAMILY_GREEN,
    HUE_FAMILY_BLUE,
    HUE_FAMILY_PURPLE
} HueFamily;

typedef struct {
    GdkRGBA rgba;
    HueFamily family;
    gboolean is_metal;
    gboolean is_very_dark;
} Tincture;

// Curated vexillological metals (light high-contrast tinctures)
static const Tincture VEX_METALS[] = {
    { { 1.000, 1.000, 1.000, 1.0 }, HUE_FAMILY_NEUTRAL, TRUE,  FALSE }, // Pure White
    { { 1.000, 1.000, 1.000, 1.0 }, HUE_FAMILY_NEUTRAL, TRUE,  FALSE }, // Pure White (higher weight)
    { { 1.000, 0.804, 0.000, 1.0 }, HUE_FAMILY_YELLOW,  TRUE,  FALSE }, // Scandinavian Gold (#FFCD00)
    { { 0.957, 0.769, 0.188, 1.0 }, HUE_FAMILY_YELLOW,  TRUE,  FALSE }, // Heraldic Or (#F4C430)
};

// Curated vexillological colors (rich heraldic tinctures)
static const Tincture VEX_COLORS[] = {
    { { 0.000, 0.157, 0.408, 1.0 }, HUE_FAMILY_BLUE,    FALSE, TRUE  }, // Navy Blue (#002868)
    { { 0.000, 0.322, 0.706, 1.0 }, HUE_FAMILY_BLUE,    FALSE, FALSE }, // Royal Blue (#0052B4)
    { { 0.000, 0.447, 0.808, 1.0 }, HUE_FAMILY_BLUE,    FALSE, FALSE }, // Heraldic Azure (#0072CE)
    { { 0.227, 0.604, 0.851, 1.0 }, HUE_FAMILY_BLUE,    FALSE, FALSE }, // Sky Blue (#3A9AD9)
    { { 0.784, 0.063, 0.180, 1.0 }, HUE_FAMILY_RED,     FALSE, FALSE }, // Crimson Red (#C8102E)
    { { 0.835, 0.169, 0.118, 1.0 }, HUE_FAMILY_RED,     FALSE, FALSE }, // Scarlet Red (#D52B1E)
    { { 0.541, 0.082, 0.220, 1.0 }, HUE_FAMILY_RED,     FALSE, TRUE  }, // Maroon / Burgundy (#8A1538)
    { { 0.000, 0.420, 0.247, 1.0 }, HUE_FAMILY_GREEN,   FALSE, TRUE  }, // Forest Green (#006B3F)
    { { 0.000, 0.592, 0.224, 1.0 }, HUE_FAMILY_GREEN,   FALSE, FALSE }, // Emerald Green (#009739)
    { { 0.102, 0.102, 0.102, 1.0 }, HUE_FAMILY_NEUTRAL, FALSE, TRUE  }, // Charcoal Black (#1A1A1A)
    { { 0.910, 0.416, 0.090, 1.0 }, HUE_FAMILY_ORANGE,  FALSE, FALSE }, // Dutch Orange (#E86A17)
    { { 0.357, 0.173, 0.435, 1.0 }, HUE_FAMILY_PURPLE,  FALSE, TRUE  }, // Imperial Purple (#5B2C6F)
};

typedef struct {
    Tincture c1;     // Primary rich color
    Tincture c2;     // Secondary harmonious rich color
    Tincture metal;  // Primary metal (White or Gold)
    Tincture metal2; // Secondary metal (the other metal)
} FlagPalette;

static int rand_int(GRand *rng, int min_v, int max_v) {
    if (max_v <= min_v) return min_v;
    return g_rand_int_range(rng, min_v, max_v + 1);
}

static gboolean rand_chance(GRand *rng, double prob) {
    return g_rand_double(rng) < prob;
}

static gboolean tinctures_harmonize(const Tincture *a, const Tincture *b) {
    // Avoid same hue family (e.g. two reds or two greens or two blues)
    if (a->family == b->family) return FALSE;

    // Avoid red + orange or red + purple (muddy/clashing)
    if ((a->family == HUE_FAMILY_RED && (b->family == HUE_FAMILY_ORANGE || b->family == HUE_FAMILY_PURPLE)) ||
        (b->family == HUE_FAMILY_RED && (a->family == HUE_FAMILY_ORANGE || a->family == HUE_FAMILY_PURPLE))) {
        return FALSE;
    }

    // Avoid orange + purple
    if ((a->family == HUE_FAMILY_ORANGE && b->family == HUE_FAMILY_PURPLE) ||
        (b->family == HUE_FAMILY_ORANGE && a->family == HUE_FAMILY_PURPLE)) {
        return FALSE;
    }

    // Avoid two very dark colors that lose contrast (e.g. navy + black, maroon + black, purple + black)
    if (a->is_very_dark && b->is_very_dark) {
        return FALSE;
    }

    // Require strong perceptual contrast
    if (color_distance(&a->rgba, &b->rgba) < 130.0) {
        return FALSE;
    }

    return TRUE;
}

static FlagPalette pick_harmonious_palette(GRand *rng) {
    FlagPalette pal;
    int n_colors = (int)G_N_ELEMENTS(VEX_COLORS);
    int n_metals = (int)G_N_ELEMENTS(VEX_METALS);

    // Pick primary color (slight bias away from purple/orange so classic flags dominate)
    int idx1 = rand_int(rng, 0, n_colors - 1);
    if ((VEX_COLORS[idx1].family == HUE_FAMILY_PURPLE || VEX_COLORS[idx1].family == HUE_FAMILY_ORANGE) && rand_chance(rng, 0.55)) {
        idx1 = rand_int(rng, 0, 9);
    }
    pal.c1 = VEX_COLORS[idx1];

    // Pick metal (White pairs with everything; avoid Yellow + Orange)
    int m_idx = rand_int(rng, 0, n_metals - 1);
    if (pal.c1.family == HUE_FAMILY_ORANGE) {
        m_idx = 0; // Pure white with orange
    }
    pal.metal = VEX_METALS[m_idx];
    pal.metal2 = (pal.metal.family == HUE_FAMILY_NEUTRAL) ? VEX_METALS[2] : VEX_METALS[0];

    // Pick harmonizing secondary color
    pal.c2 = VEX_COLORS[0];
    for (int attempt = 0; attempt < 40; attempt++) {
        int idx2 = rand_int(rng, 0, n_colors - 1);
        if (idx2 == idx1) continue;
        const Tincture *cand = &VEX_COLORS[idx2];
        // Avoid yellow metal + orange color in same palette
        if (pal.metal.family == HUE_FAMILY_YELLOW && cand->family == HUE_FAMILY_ORANGE) continue;
        if (tinctures_harmonize(&pal.c1, cand)) {
            pal.c2 = *cand;
            break;
        }
    }

    return pal;
}

/* =========================================================================
 * Crisp Vector SVG Charge Builders (100x100 viewBox, data-cg-fill tagged)
 * ========================================================================= */

static void append_svg_point(GString *svg, double x, double y, gboolean need_space) {
    char bx[G_ASCII_DTOSTR_BUF_SIZE];
    char by[G_ASCII_DTOSTR_BUF_SIZE];
    g_ascii_formatd(bx, sizeof(bx), "%.2f", x);
    g_ascii_formatd(by, sizeof(by), "%.2f", y);
    if (need_space) g_string_append_c(svg, ' ');
    g_string_append_printf(svg, "%s,%s", bx, by);
}

static gchar* make_star_svg(int points, double inner_ratio, const GdkRGBA *color) {
    char *hex = rgba_to_hex(color, FALSE);
    GString *svg = g_string_new(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
        "<polygon data-cg-fill=\"0\" fill=\""
    );
    g_string_append(svg, hex);
    g_string_append(svg, "\" points=\"");

    double cx = 50.0, cy = 50.0;
    double r_out = 48.0;
    double r_in = r_out * inner_ratio;
    for (int i = 0; i < points * 2; i++) {
        double angle = -G_PI / 2.0 + i * (G_PI / (double)points);
        double r = (i % 2 == 0) ? r_out : r_in;
        append_svg_point(svg, cx + r * cos(angle), cy + r * sin(angle), i > 0);
    }
    g_string_append(svg, "\"/></svg>");
    g_free(hex);
    return g_string_free(svg, FALSE);
}

static gchar* make_sun_svg(int rays, const GdkRGBA *color) {
    char *hex = rgba_to_hex(color, FALSE);
    GString *svg = g_string_new(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
    );

    // Outer radiant points
    g_string_append_printf(svg, "<polygon data-cg-fill=\"0\" fill=\"%s\" points=\"", hex);
    double cx = 50.0, cy = 50.0;
    double r_out = 48.0;
    double r_in = 28.0;
    for (int i = 0; i < rays * 2; i++) {
        double angle = -G_PI / 2.0 + i * (G_PI / (double)rays);
        double r = (i % 2 == 0) ? r_out : r_in;
        append_svg_point(svg, cx + r * cos(angle), cy + r * sin(angle), i > 0);
    }
    g_string_append(svg, "\"/>");

    // Solid inner sun disc
    g_string_append_printf(svg, "<circle data-cg-fill=\"0\" fill=\"%s\" cx=\"50\" cy=\"50\" r=\"24\"/></svg>", hex);
    g_free(hex);
    return g_string_free(svg, FALSE);
}

static gchar* make_crescent_svg(const GdkRGBA *color, gboolean with_star) {
    char *hex = rgba_to_hex(color, FALSE);
    GString *svg = g_string_new(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
    );

    // Classic waxing crescent facing right (fly) via exact two-arc intersection
    g_string_append_printf(
        svg,
        "<path data-cg-fill=\"0\" fill=\"%s\" d=\"M 73.88 20.49 A 42 42 0 1 0 73.88 79.51 A 34 34 0 1 1 73.88 20.49 Z\"/>",
        hex
    );

    if (with_star) {
        // Add crisp 5-pointed star nestled in the open curve of the crescent
        g_string_append_printf(svg, "<polygon data-cg-fill=\"0\" fill=\"%s\" points=\"", hex);
        double scx = 76.0, scy = 50.0;
        double sr_out = 17.0, sr_in = sr_out * 0.382;
        for (int i = 0; i < 10; i++) {
            double angle = -G_PI / 2.0 + i * (G_PI / 5.0);
            double r = (i % 2 == 0) ? sr_out : sr_in;
            append_svg_point(svg, scx + r * cos(angle), scy + r * sin(angle), i > 0);
        }
        g_string_append(svg, "\"/>");
    }

    g_string_append(svg, "</svg>");
    g_free(hex);
    return g_string_free(svg, FALSE);
}

static gchar* make_hoist_triangle_svg(const GdkRGBA *color) {
    char *hex = rgba_to_hex(color, FALSE);
    gchar *svg = g_strdup_printf(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
        "<polygon data-cg-fill=\"0\" fill=\"%s\" points=\"0,0 100,50 0,100\"/></svg>",
        hex
    );
    g_free(hex);
    return svg;
}

static gchar* make_diamond_svg(const GdkRGBA *color) {
    char *hex = rgba_to_hex(color, FALSE);
    gchar *svg = g_strdup_printf(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
        "<polygon data-cg-fill=\"0\" fill=\"%s\" points=\"50,0 100,50 50,100 0,50\"/></svg>",
        hex
    );
    g_free(hex);
    return svg;
}

static gchar* make_shield_svg(const GdkRGBA *fill_color, const GdkRGBA *accent_color) {
    char *hex0 = rgba_to_hex(fill_color, FALSE);
    char *hex1 = rgba_to_hex(accent_color, FALSE);
    GString *svg = g_string_new(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
    );
    // Outer heraldic heater shield border
    g_string_append_printf(
        svg,
        "<path data-cg-fill=\"1\" fill=\"%s\" d=\"M 12 6 H 88 V 44 C 88 73 66 89 50 96 C 34 89 12 73 12 44 Z\"/>",
        hex1
    );
    // Inner shield field
    g_string_append_printf(
        svg,
        "<path data-cg-fill=\"0\" fill=\"%s\" d=\"M 19 13 H 81 V 44 C 81 68 62 82 50 88 C 38 82 19 68 19 44 Z\"/>",
        hex0
    );
    // Subtle inner star accent
    g_string_append_printf(svg, "<polygon data-cg-fill=\"1\" fill=\"%s\" points=\"", hex1);
    double cx = 50.0, cy = 46.0, r_out = 20.0, r_in = r_out * 0.382;
    for (int i = 0; i < 10; i++) {
        double angle = -G_PI / 2.0 + i * (G_PI / 5.0);
        double r = (i % 2 == 0) ? r_out : r_in;
        append_svg_point(svg, cx + r * cos(angle), cy + r * sin(angle), i > 0);
    }
    g_string_append(svg, "\"/></svg>");
    g_free(hex0);
    g_free(hex1);
    return g_string_free(svg, FALSE);
}

static gchar* make_ring_star_svg(const GdkRGBA *color) {
    char *hex = rgba_to_hex(color, FALSE);
    GString *svg = g_string_new(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
    );
    g_string_append_printf(
        svg,
        "<path data-cg-fill=\"0\" fill=\"%s\" fill-rule=\"evenodd\" "
        "d=\"M 50 4 A 46 46 0 1 0 50 96 A 46 46 0 1 0 50 4 Z M 50 13 A 37 37 0 1 1 50 87 A 37 37 0 1 1 50 13 Z\"/>",
        hex
    );
    g_string_append_printf(svg, "<polygon data-cg-fill=\"0\" fill=\"%s\" points=\"", hex);
    double cx = 50.0, cy = 50.0, r_out = 30.0, r_in = r_out * 0.382;
    for (int i = 0; i < 10; i++) {
        double angle = -G_PI / 2.0 + i * (G_PI / 5.0);
        double r = (i % 2 == 0) ? r_out : r_in;
        append_svg_point(svg, cx + r * cos(angle), cy + r * sin(angle), i > 0);
    }
    g_string_append(svg, "\"/></svg>");
    g_free(hex);
    return g_string_free(svg, FALSE);
}

/* =========================================================================
 * Object Placement Helpers
 * ========================================================================= */

static void add_stripe(GeneratedFlag *flag, const GdkRGBA *color) {
    flag->stripes = g_list_append(flag->stripes, g_memdup2(color, sizeof(GdkRGBA)));
}

static RenderObject* add_rect_obj(GeneratedFlag *flag, const GdkRGBA *color,
                                  double x, double y, double w, double h, double rot_rad) {
    RenderObject *obj = render_object_new_rect(color);
    obj->x_perc = x;
    obj->y_perc = y;
    obj->width_perc = w;
    obj->height_perc = h;
    obj->rot_radians = rot_rad;
    flag->objects = g_list_append(flag->objects, obj);
    return obj;
}

static RenderObject* add_circle_obj(GeneratedFlag *flag, const GdkRGBA *color,
                                    double x, double y, double diameter_h_perc, double a_ratio) {
    RenderObject *obj = render_object_new_circle(color);
    obj->x_perc = x;
    obj->y_perc = y;
    obj->height_perc = diameter_h_perc;
    obj->width_perc = diameter_h_perc / a_ratio;
    obj->rot_radians = 0.0;
    flag->objects = g_list_append(flag->objects, obj);
    return obj;
}

static RenderObject* add_svg_obj(GeneratedFlag *flag, const gchar *svg_str,
                                 double x, double y, double w_perc, double h_perc) {
    if (!svg_str) return NULL;
    RenderObject *obj = render_object_new_svg(svg_str, strlen(svg_str), 1.0);
    obj->x_perc = x;
    obj->y_perc = y;
    obj->width_perc = w_perc;
    obj->height_perc = h_perc;
    obj->rot_radians = 0.0;
    flag->objects = g_list_append(flag->objects, obj);
    return obj;
}

// Adds a random tasteful vexillological charge at (x, y) with height h_perc (maintaining true 1:1 aspect ratio)
static void add_random_charge(GeneratedFlag *flag, GRand *rng,
                              const GdkRGBA *primary_col, const GdkRGBA *accent_col,
                              double x, double y, double h_perc, double a_ratio,
                              gboolean allow_shield) {
    int max_kind = allow_shield ? 7 : 5;
    int kind = rand_int(rng, 0, max_kind);
    gchar *svg = NULL;

    switch (kind) {
        case 0: // Classic 5-pointed star (most iconic)
        case 1:
            svg = make_star_svg(5, 0.382, primary_col);
            break;
        case 2: // 8-pointed or 6-pointed star
            svg = make_star_svg(rand_chance(rng, 0.6) ? 8 : 6, 0.42, primary_col);
            break;
        case 3: // 12-ray Sun
            svg = make_sun_svg(12, primary_col);
            break;
        case 4: // Crescent & Star (or plain Crescent)
            svg = make_crescent_svg(primary_col, rand_chance(rng, 0.75));
            break;
        case 5: // 4-pointed compass star
            svg = make_star_svg(4, 0.30, primary_col);
            break;
        case 6: // Ring & Star emblem
            svg = make_ring_star_svg(primary_col);
            break;
        default: // Heraldic Heater Shield
            svg = make_shield_svg(primary_col, accent_col ? accent_col : primary_col);
            break;
    }

    if (svg) {
        add_svg_obj(flag, svg, x, y, h_perc / a_ratio, h_perc);
        g_free(svg);
    }
}

/* =========================================================================
 * Classic Vexillological Layout Generators
 * ========================================================================= */

static void gen_horizontal_tricolor(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Horizontal Tricolor");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->metal.rgba;

    gboolean symmetric = rand_chance(rng, 0.25); // e.g. Austria/Lebanon style (C1 / M / C1)
    add_stripe(flag, &pal->c1.rgba);
    add_stripe(flag, &pal->metal.rgba);
    add_stripe(flag, symmetric ? &pal->c1.rgba : &pal->c2.rgba);

    // 55% chance of a clean centered emblem on the middle metal band
    if (rand_chance(rng, 0.55)) {
        const GdkRGBA *charge_col = rand_chance(rng, 0.6) ? &pal->c1.rgba : &pal->c2.rgba;
        add_random_charge(flag, rng, charge_col, &pal->metal.rgba, 50.0, 50.0, 25.0, a_ratio, TRUE);
    }
}

static void gen_vertical_tricolor(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Vertical Tricolor");
    flag->orientation = FLAG_ORIENTATION_VERTICAL;
    flag->base_color = pal->metal.rgba;

    gboolean symmetric = rand_chance(rng, 0.25);
    add_stripe(flag, &pal->c1.rgba);
    add_stripe(flag, &pal->metal.rgba);
    add_stripe(flag, symmetric ? &pal->c1.rgba : &pal->c2.rgba);

    if (rand_chance(rng, 0.50)) {
        const GdkRGBA *charge_col = rand_chance(rng, 0.6) ? &pal->c1.rgba : &pal->c2.rgba;
        add_random_charge(flag, rng, charge_col, &pal->metal.rgba, 50.0, 50.0, 32.0, a_ratio, TRUE);
    }
}

static void gen_canadian_pale(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Canadian Pale");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->metal.rgba;

    const GdkRGBA *right_col = rand_chance(rng, 0.75) ? &pal->c1.rgba : &pal->c2.rgba;
    add_rect_obj(flag, &pal->c1.rgba, 12.5, 50.0, 25.0, 100.0, 0.0);
    add_rect_obj(flag, right_col,     87.5, 50.0, 25.0, 100.0, 0.0);

    add_random_charge(flag, rng, &pal->c1.rgba, &pal->metal.rgba, 50.0, 50.0, 46.0, a_ratio, TRUE);
}

static void gen_spanish_fess(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Spanish Fess");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->metal.rgba;

    const GdkRGBA *bot_col = rand_chance(rng, 0.75) ? &pal->c1.rgba : &pal->c2.rgba;
    add_rect_obj(flag, &pal->c1.rgba, 50.0, 12.5, 100.0, 25.0, 0.0);
    add_rect_obj(flag, bot_col,       50.0, 87.5, 100.0, 25.0, 0.0);

    double cx = rand_chance(rng, 0.4) ? 38.0 : 50.0;
    add_random_charge(flag, rng, &pal->c1.rgba, &pal->metal.rgba, cx, 50.0, 36.0, a_ratio, TRUE);
}

static void gen_bicolor(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    gboolean vertical = rand_chance(rng, 0.35);
    flag->style_name = g_strdup(vertical ? "Vertical Bicolor" : "Horizontal Bicolor");
    flag->orientation = vertical ? FLAG_ORIENTATION_VERTICAL : FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    gboolean top_is_metal = rand_chance(rng, 0.45);
    const GdkRGBA *first = top_is_metal ? &pal->metal.rgba : &pal->c1.rgba;
    const GdkRGBA *second = top_is_metal ? &pal->c1.rgba : &pal->metal.rgba;

    add_stripe(flag, first);
    add_stripe(flag, second);

    // 75% chance to add a clean emblem (either upper hoist or centered in a contrasting disc)
    if (rand_chance(rng, 0.75)) {
        if (!vertical && rand_chance(rng, 0.55)) {
            // Upper hoist charge (contrasts with top band)
            const GdkRGBA *ch_col = top_is_metal ? &pal->c1.rgba : &pal->metal.rgba;
            add_random_charge(flag, rng, ch_col, first, 18.0, 25.0, 26.0, a_ratio, FALSE);
        } else {
            // Centered contrasting disc + charge
            add_circle_obj(flag, &pal->c2.rgba, 50.0, 50.0, 44.0, a_ratio);
            add_random_charge(flag, rng, &pal->metal.rgba, &pal->c2.rgba, 50.0, 50.0, 26.0, a_ratio, FALSE);
        }
    }
}

static void gen_nordic_cross(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Nordic Cross");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    double cross_x = 34.0;
    double bar_h = 16.0;
    double bar_w = bar_h / a_ratio;

    gboolean fimbriated = rand_chance(rng, 0.65);
    if (fimbriated) {
        double fim_h = bar_h + 9.0;
        double fim_w = fim_h / a_ratio;
        // Metal fimbriation underneath
        add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 100.0, fim_h, 0.0);
        add_rect_obj(flag, &pal->metal.rgba, cross_x, 50.0, fim_w, 100.0, 0.0);
        // Inner contrasting color cross on top
        add_rect_obj(flag, &pal->c2.rgba, 50.0, 50.0, 100.0, bar_h, 0.0);
        add_rect_obj(flag, &pal->c2.rgba, cross_x, 50.0, bar_w, 100.0, 0.0);
    } else {
        // Classic Sweden / Denmark / Finland style
        add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 100.0, bar_h, 0.0);
        add_rect_obj(flag, &pal->metal.rgba, cross_x, 50.0, bar_w, 100.0, 0.0);
    }
}

static void gen_symmetric_cross(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    gboolean greek = rand_chance(rng, 0.35);
    flag->style_name = g_strdup(greek ? "Greek Cross" : "Symmetric Cross");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    if (greek) {
        // Swiss-style centered Greek cross
        double arm_len_h = 60.0;
        double arm_thick_h = 19.0;
        add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, arm_len_h / a_ratio, arm_thick_h, 0.0);
        add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, arm_thick_h / a_ratio, arm_len_h, 0.0);
    } else {
        double bar_h = 18.0;
        double bar_w = bar_h / a_ratio;
        if (rand_chance(rng, 0.55)) {
            double fim_h = bar_h + 9.0;
            double fim_w = fim_h / a_ratio;
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 100.0, fim_h, 0.0);
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, fim_w, 100.0, 0.0);
            add_rect_obj(flag, &pal->c2.rgba, 50.0, 50.0, 100.0, bar_h, 0.0);
            add_rect_obj(flag, &pal->c2.rgba, 50.0, 50.0, bar_w, 100.0, 0.0);
        } else {
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 100.0, bar_h, 0.0);
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, bar_w, 100.0, 0.0);
        }
    }
}

static void gen_canton_flag(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Canton Flag");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    int stripe_choices[] = { 2, 5, 7, 9 };
    int n_stripes = stripe_choices[rand_int(rng, 0, 3)];
    for (int i = 0; i < n_stripes; i++) {
        add_stripe(flag, (i % 2 == 0) ? &pal->c1.rgba : &pal->metal.rgba);
    }

    // Align canton height nicely with stripes
    double canton_h = (n_stripes == 2) ? 50.0 : (((n_stripes + 1) / 2) * (100.0 / (double)n_stripes));
    double canton_w = (n_stripes == 2) ? (50.0 / a_ratio * 1.15) : 40.0;
    if (canton_w < 34.0) canton_w = 34.0;
    if (canton_w > 46.0) canton_w = 46.0;

    add_rect_obj(flag, &pal->c2.rgba, canton_w / 2.0, canton_h / 2.0, canton_w, canton_h, 0.0);

    // Place a single bold charge or 3 neat stars inside the canton
    if (rand_chance(rng, 0.30)) {
        gchar *star = make_star_svg(5, 0.382, &pal->metal.rgba);
        double sh = canton_h * 0.28;
        double sw = sh / a_ratio;
        double cx = canton_w / 2.0;
        double cy = canton_h / 2.0;
        add_svg_obj(flag, star, cx - canton_w * 0.26, cy, sw, sh);
        add_svg_obj(flag, star, cx,                   cy, sw, sh);
        add_svg_obj(flag, star, cx + canton_w * 0.26, cy, sw, sh);
        g_free(star);
    } else {
        add_random_charge(flag, rng, &pal->metal.rgba, &pal->c2.rgba,
                          canton_w / 2.0, canton_h / 2.0, canton_h * 0.56, a_ratio, FALSE);
    }
}

static void gen_hoist_band(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Hoist Band");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    if (rand_chance(rng, 0.55)) {
        // Texas / Madagascar style: 2 horizontal bands + hoist band
        add_stripe(flag, &pal->metal.rgba);
        add_stripe(flag, &pal->c1.rgba);
    } else {
        // 3 horizontal bands + hoist band
        add_stripe(flag, &pal->c1.rgba);
        add_stripe(flag, &pal->metal.rgba);
        add_stripe(flag, &pal->c1.rgba);
    }

    double hoist_w = 33.33;
    add_rect_obj(flag, &pal->c2.rgba, hoist_w / 2.0, 50.0, hoist_w, 100.0, 0.0);

    if (rand_chance(rng, 0.80)) {
        add_random_charge(flag, rng, &pal->metal.rgba, &pal->c2.rgba,
                          hoist_w / 2.0, 50.0, 32.0, a_ratio, FALSE);
    }
}

static void gen_hoist_chevron(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Hoist Chevron");
    flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
    flag->base_color = pal->c1.rgba;

    int pattern = rand_int(rng, 0, 2);
    if (pattern == 0) {
        // Czechia / Philippines style: 2 horizontal bands
        add_stripe(flag, &pal->metal.rgba);
        add_stripe(flag, &pal->c1.rgba);
    } else if (pattern == 1) {
        // Jordan / Palestine / Bahamas style: 3 horizontal bands
        add_stripe(flag, &pal->c1.rgba);
        add_stripe(flag, &pal->metal.rgba);
        add_stripe(flag, &pal->c1.rgba);
    } else {
        // Cuba / Puerto Rico style: 5 alternating bands
        for (int i = 0; i < 5; i++) {
            add_stripe(flag, (i % 2 == 0) ? &pal->c1.rgba : &pal->metal.rgba);
        }
    }

    double tri_w = 44.0;
    gchar *tri_svg = make_hoist_triangle_svg(&pal->c2.rgba);
    add_svg_obj(flag, tri_svg, tri_w / 2.0, 50.0, tri_w, 100.0);
    g_free(tri_svg);

    if (rand_chance(rng, 0.78)) {
        add_random_charge(flag, rng, &pal->metal.rgba, &pal->c2.rgba,
                          tri_w * 0.34, 50.0, 27.0, a_ratio, FALSE);
    }
}

static void gen_diagonal_bend(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    flag->style_name = g_strdup("Diagonal Bend");
    gboolean slash = rand_chance(rng, 0.65); // '/' (bottom-left to top-right) is the classic heraldic bend sinister
    flag->orientation = slash ? FLAG_ORIENTATION_DIAGONAL_B : FLAG_ORIENTATION_DIAGONAL_T;
    flag->base_color = pal->c1.rgba;

    if (rand_chance(rng, 0.70)) {
        // Fimbriated diagonal bend (Trinidad & Tobago / Tanzania / DRC style)
        gboolean tanzania_style = rand_chance(rng, 0.50) && pal->c1.family != HUE_FAMILY_NEUTRAL && pal->c2.family != HUE_FAMILY_NEUTRAL;
        GdkRGBA charcoal = { 0.102, 0.102, 0.102, 1.0 };
        const GdkRGBA *corner_a = &pal->c1.rgba;
        const GdkRGBA *bend_col = tanzania_style ? &charcoal : &pal->c2.rgba;
        const GdkRGBA *corner_b = tanzania_style ? &pal->c2.rgba : &pal->c1.rgba;

        if (tanzania_style) {
            add_stripe(flag, corner_a);
            add_stripe(flag, corner_b);
        }
        double angle = slash ? -atan2(1.0, a_ratio) : atan2(1.0, a_ratio);
        add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 145.0, 29.0, angle);
        add_rect_obj(flag, bend_col,         50.0, 50.0, 145.0, 19.0, angle);

        if (!tanzania_style && rand_chance(rng, 0.40)) {
            // Optional star in upper-left or lower-right corner
            add_random_charge(flag, rng, &pal->metal.rgba, corner_a, 18.0, slash ? 24.0 : 76.0, 24.0, a_ratio, FALSE);
        }
    } else {
        // Clean 3-band diagonal tricolor
        add_stripe(flag, &pal->c1.rgba);
        add_stripe(flag, &pal->metal.rgba);
        add_stripe(flag, &pal->c2.rgba);

        if (rand_chance(rng, 0.50)) {
            add_random_charge(flag, rng, &pal->c1.rgba, &pal->metal.rgba, 50.0, 50.0, 26.0, a_ratio, FALSE);
        }
    }
}

static void gen_geometric_centerpiece(GeneratedFlag *flag, GRand *rng, const FlagPalette *pal, double a_ratio) {
    int sub = rand_int(rng, 0, 2);

    if (sub == 0) {
        // Rising Sun / Palau / Bangladesh style disc
        flag->style_name = g_strdup("Central Disc");
        flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
        gboolean light_field = rand_chance(rng, 0.30);
        flag->base_color = light_field ? pal->metal.rgba : pal->c1.rgba;

        const GdkRGBA *disc_col = light_field ? &pal->c1.rgba : &pal->metal.rgba;
        double cx = rand_chance(rng, 0.35) ? 45.0 : 50.0;
        add_circle_obj(flag, disc_col, cx, 50.0, 56.0, a_ratio);

        if (rand_chance(rng, 0.60)) {
            const GdkRGBA *inner_col = light_field ? &pal->metal.rgba : &pal->c1.rgba;
            add_random_charge(flag, rng, inner_col, disc_col, cx, 50.0, 32.0, a_ratio, FALSE);
        }
    } else if (sub == 1) {
        // Brazilian-inspired Heraldic Lozenge (Diamond)
        flag->style_name = g_strdup("Heraldic Lozenge");
        flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
        flag->base_color = pal->c1.rgba;

        gchar *dia_svg = make_diamond_svg(&pal->metal.rgba);
        add_svg_obj(flag, dia_svg, 50.0, 50.0, 68.0, 76.0);
        g_free(dia_svg);

        if (rand_chance(rng, 0.55)) {
            add_circle_obj(flag, &pal->c2.rgba, 50.0, 50.0, 40.0, a_ratio);
            add_random_charge(flag, rng, &pal->metal.rgba, &pal->c2.rgba, 50.0, 50.0, 22.0, a_ratio, FALSE);
        } else {
            add_random_charge(flag, rng, &pal->c2.rgba, &pal->metal.rgba, 50.0, 50.0, 34.0, a_ratio, FALSE);
        }
    } else {
        // Saltire (Scotland / Jamaica / Alabama style)
        flag->style_name = g_strdup("Saltire");
        flag->orientation = FLAG_ORIENTATION_HORIZONTAL;
        flag->base_color = pal->c1.rgba;

        double angle = atan2(1.0, a_ratio);
        gboolean fimbriated = rand_chance(rng, 0.55);
        if (fimbriated) {
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 145.0, 22.0,  angle);
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 145.0, 22.0, -angle);
            add_rect_obj(flag, &pal->c2.rgba,    50.0, 50.0, 145.0, 13.0,  angle);
            add_rect_obj(flag, &pal->c2.rgba,    50.0, 50.0, 145.0, 13.0, -angle);
        } else {
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 145.0, 16.0,  angle);
            add_rect_obj(flag, &pal->metal.rgba, 50.0, 50.0, 145.0, 16.0, -angle);
        }

        if (rand_chance(rng, 0.35)) {
            add_circle_obj(flag, &pal->c1.rgba, 50.0, 50.0, 36.0, a_ratio);
            add_random_charge(flag, rng, &pal->metal.rgba, &pal->c1.rgba, 50.0, 50.0, 22.0, a_ratio, FALSE);
        }
    }
}

GeneratedFlag* flag_generator_generate(guint32 seed) {
    GRand *rng = (seed != 0) ? g_rand_new_with_seed(seed) : g_rand_new();
    GeneratedFlag *flag = g_new0(GeneratedFlag, 1);

    // Choose classic national flag aspect ratio
    static const double ratios[][2] = {
        { 3.0, 2.0 },
        { 3.0, 2.0 },
        { 3.0, 2.0 },
        { 2.0, 1.0 },
        { 2.0, 1.0 },
        { 5.0, 3.0 },
        { 8.0, 5.0 }
    };
    int r_idx = rand_int(rng, 0, (int)G_N_ELEMENTS(ratios) - 1);
    flag->ratio_x = ratios[r_idx][0];
    flag->ratio_y = ratios[r_idx][1];
    double a_ratio = flag->ratio_x / flag->ratio_y;

    FlagPalette pal = pick_harmonious_palette(rng);

    int layout = rand_int(rng, 0, 11);
    switch (layout) {
        case 0:  gen_horizontal_tricolor(flag, rng, &pal, a_ratio); break;
        case 1:  gen_vertical_tricolor(flag, rng, &pal, a_ratio);   break;
        case 2:  gen_canadian_pale(flag, rng, &pal, a_ratio);       break;
        case 3:  gen_spanish_fess(flag, rng, &pal, a_ratio);        break;
        case 4:  gen_bicolor(flag, rng, &pal, a_ratio);             break;
        case 5:  gen_nordic_cross(flag, rng, &pal, a_ratio);        break;
        case 6:  gen_symmetric_cross(flag, rng, &pal, a_ratio);     break;
        case 7:  gen_canton_flag(flag, rng, &pal, a_ratio);         break;
        case 8:  gen_hoist_band(flag, rng, &pal, a_ratio);          break;
        case 9:  gen_hoist_chevron(flag, rng, &pal, a_ratio);       break;
        case 10: gen_diagonal_bend(flag, rng, &pal, a_ratio);       break;
        default: gen_geometric_centerpiece(flag, rng, &pal, a_ratio); break;
    }

    g_rand_free(rng);
    return flag;
}

void generated_flag_free(GeneratedFlag *flag) {
    if (!flag) return;
    if (flag->stripes) {
        g_list_free_full(flag->stripes, g_free);
        flag->stripes = NULL;
    }
    if (flag->objects) {
        for (GList *l = flag->objects; l != NULL; l = l->next) {
            render_object_free((RenderObject*)l->data);
        }
        g_list_free(flag->objects);
        flag->objects = NULL;
    }
    g_free(flag->style_name);
    g_free(flag);
}
