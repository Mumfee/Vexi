#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <gtk/gtk.h>
#include "flag_generator.h"
#include "flag_data.h"
#include "workspace.h"
#include "cJSON.h"

int main(int argc, char *argv[]) {
    printf("==> Running random flag generator tests...\n");

    const char *contact_sheet_path = (argc > 1) ? argv[1] : NULL;
    cairo_surface_t *sheet = NULL;
    cairo_t *sheet_cr = NULL;

    int cols = 4, rows = 3;
    int cell_w = 300, cell_h = 200, pad = 16;
    if (contact_sheet_path) {
        int sw = cols * cell_w + (cols + 1) * pad;
        int sh = rows * cell_h + (rows + 1) * pad;
        sheet = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
        sheet_cr = cairo_create(sheet);
        cairo_set_source_rgb(sheet_cr, 0.92, 0.93, 0.95);
        cairo_paint(sheet_cr);
    }

    int total = 24;
    for (int i = 0; i < total; i++) {
        guint32 seed = 1001 + (guint32)i * 7919;
        GeneratedFlag *gf = flag_generator_generate(seed);
        assert(gf != NULL);
        assert(gf->ratio_x > 0.0 && gf->ratio_y > 0.0);
        assert(gf->style_name != NULL && strlen(gf->style_name) > 0);

        // Verify all generated SVG objects parsed cleanly
        for (GList *l = gf->objects; l != NULL; l = l->next) {
            RenderObject *obj = (RenderObject*)l->data;
            assert(obj->width_perc > 0.0 && obj->height_perc > 0.0);
            if (obj->type == OBJ_TYPE_SVG) {
                assert(obj->svg_bytes != NULL && obj->svg_len > 0);
                assert(obj->rsvg_handle != NULL);
            }
        }

        // Verify round-trip JSON serialization & deserialization
        char *json = flag_project_to_json_string(gf->ratio_x, gf->ratio_y, &gf->base_color,
                                                 gf->orientation, gf->stripes, gf->objects);
        assert(json != NULL);

        double rx = 0, ry = 0;
        GdkRGBA base_col;
        FlagOrientation ori = FLAG_ORIENTATION_HORIZONTAL;
        GList *stripes = NULL;
        GList *objects = NULL;
        gboolean ok = flag_project_from_json_string(json, &rx, &ry, &base_col, &ori, &stripes, &objects);
        assert(ok == TRUE);
        assert(fabs(rx - gf->ratio_x) < 0.01);
        assert(fabs(ry - gf->ratio_y) < 0.01);
        assert(ori == gf->orientation);
        assert(g_list_length(stripes) == g_list_length(gf->stripes));
        assert(g_list_length(objects) == g_list_length(gf->objects));
        cJSON_free(json);

        // Render first 12 to contact sheet if requested
        if (sheet_cr && i < cols * rows) {
            double w = (ry > rx) ? 1000.0 : 1000.0 * (rx / ry);
            double h = (rx > ry) ? 1000.0 : 1000.0 * (ry / rx);

            Workspace *ws = g_new0(Workspace, 1);
            ws->flag_width = w;
            ws->flag_height = h;
            ws->base_color = base_col;
            ws->orientation = ori;
            ws->stripes = stripes;
            ws->render_objects = objects;
            ws->is_exporting = TRUE;

            int col = i % cols;
            int row = i / cols;
            double ox = pad + col * (cell_w + pad);
            double oy = pad + row * (cell_h + pad);

            cairo_save(sheet_cr);
            cairo_translate(sheet_cr, ox, oy);
            workspace_draw_content(ws, sheet_cr, (double)cell_w, (double)cell_h);
            // Draw thin outline around each flag preview
            cairo_rectangle(sheet_cr, ws->x, ws->y, ws->flag_width * ws->scale, ws->flag_height * ws->scale);
            cairo_set_source_rgba(sheet_cr, 0.0, 0.0, 0.0, 0.25);
            cairo_set_line_width(sheet_cr, 1.0);
            cairo_stroke(sheet_cr);
            cairo_restore(sheet_cr);

            g_free(ws);
        }

        g_list_free_full(stripes, g_free);
        for (GList *l = objects; l != NULL; l = l->next) {
            render_object_free((RenderObject*)l->data);
        }
        g_list_free(objects);

        if (i < 12) {
            printf("  [%2d] Style: %-20s Ratio: %.0f:%.0f  Stripes: %u  Objects: %u\n",
                   i + 1, gf->style_name, gf->ratio_x, gf->ratio_y,
                   g_list_length(gf->stripes), g_list_length(gf->objects));
        }

        generated_flag_free(gf);
    }

    if (sheet && contact_sheet_path) {
        cairo_surface_write_to_png(sheet, contact_sheet_path);
        cairo_destroy(sheet_cr);
        cairo_surface_destroy(sheet);
        printf("Contact sheet written to %s\n", contact_sheet_path);
    }

    printf("===> ALL RANDOM FLAG GENERATOR TESTS PASSED SUCCESSFULLY! <===\n");
    return 0;
}
