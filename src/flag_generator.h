#pragma once

#include <gtk/gtk.h>
#include "flag_data.h"

G_BEGIN_DECLS

typedef struct {
    double ratio_x;
    double ratio_y;
    GdkRGBA base_color;
    FlagOrientation orientation;
    GList *stripes;        // GList of GdkRGBA* (owned by struct)
    GList *objects;        // GList of RenderObject* (owned by struct)
    char *style_name;      // Human-readable name of the generated style (e.g. "Nordic Cross")
} GeneratedFlag;

/**
 * Generates a tasteful, vexillologically sound random flag following the
 * Rule of Tincture and classic flag layouts.
 * Pass seed == 0 for non-deterministic randomness, or a non-zero seed for reproducibility.
 */
GeneratedFlag* flag_generator_generate(guint32 seed);

/**
 * Frees a GeneratedFlag and all of its owned stripes, objects, and strings.
 */
void generated_flag_free(GeneratedFlag *flag);

G_END_DECLS
