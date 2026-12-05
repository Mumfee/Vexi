#include <adwaita.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "flag_maker_window.h"
#include "startup_window.h"
#include "flag_data.h"
#include "workspace.h"
#include "path_utils.h"

static int run_headless_export(const char *input_path, const char *output_path) {
    GError *error = NULL;
    gchar *content = NULL;

    if (!g_file_get_contents(input_path, &content, NULL, &error)) {
        g_printerr("Error reading project file '%s': %s\n", input_path, error ? error->message : "unknown error");
        if (error) g_error_free(error);
        return 1;
    }

    double rx = 2.0;
    double ry = 1.0;
    GdkRGBA base_col;
    FlagOrientation ori = FLAG_ORIENTATION_HORIZONTAL;
    GList *stripes = NULL;
    GList *objects = NULL;

    if (!flag_project_from_json_string(content, &rx, &ry, &base_col, &ori, &stripes, &objects)) {
        g_printerr("Error: Failed to parse project JSON in '%s'\n", input_path);
        g_free(content);
        return 1;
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

    gboolean success = workspace_export_svg(ws, output_path, &error);
    if (!success) {
        g_printerr("Error exporting SVG to '%s': %s\n", output_path, error ? error->message : "unknown error");
        if (error) g_error_free(error);
    } else {
        g_print("Successfully exported flag SVG to '%s' (dimensions: %.1fx%.1f)\n", output_path, w, h);
    }

    // Clean up
    for (GList *l = stripes; l != NULL; l = l->next) {
        g_free(l->data);
    }
    g_list_free(stripes);

    for (GList *l = objects; l != NULL; l = l->next) {
        render_object_free((RenderObject*)l->data);
    }
    g_list_free(objects);
    g_free(ws);

    return success ? 0 : 1;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    const char *initial_file = (const char*)user_data;
    if (initial_file && g_file_test(initial_file, G_FILE_TEST_EXISTS)) {
        FlagMakerWindow *window = flag_maker_window_new_with_file(app, initial_file);
        gtk_window_present(GTK_WINDOW(window));
    } else {
        startup_window_present_hub(app);
    }
}

static void on_benchmark_activate(GtkApplication *app, gpointer user_data) {
    gint64 *t0 = (gint64*)user_data;
    StartupWindow *window = startup_window_new(app);
    gtk_window_present(GTK_WINDOW(window));
    gint64 t1 = g_get_monotonic_time();
    g_print("BENCHMARK: Window initialized and presented in %.2f ms\n", (t1 - *t0) / 1000.0);
    g_application_quit(G_APPLICATION(app));
}

int main(int argc, char *argv[]) {
    path_utils_init(argv[0]);
    gboolean benchmark_mode = FALSE;
    const char *initial_file = NULL;

    // Check for CLI options
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            g_print("Vexi - Modern Native Flag Design Studio\n\n");
            g_print("Usage:\n");
            g_print("  vexi                                  Launch Projects Hub / Startup Page\n");
            g_print("  vexi <file.flag>                      Open flag project file directly\n");
            g_print("  vexi --export <input.flag> <out.svg>  Headless export to SVG\n");
            g_print("  vexi --benchmark                      Measure startup latency and exit\n");
            g_print("  vexi --help                           Show this help message\n");
            return 0;
        }
        if (strcmp(argv[i], "--benchmark") == 0) {
            benchmark_mode = TRUE;
        } else if (strcmp(argv[i], "--export") == 0) {
            if (i + 2 >= argc) {
                g_printerr("Error: --export requires <input.flag> and <output.svg>\n");
                return 1;
            }
            return run_headless_export(argv[i + 1], argv[i + 2]);
        } else if (argv[i][0] != '-' && initial_file == NULL) {
            initial_file = argv[i];
        }
    }

    g_autoptr(AdwApplication) app = adw_application_new("io.github.mumfee.Vexi", G_APPLICATION_NON_UNIQUE);
    gtk_window_set_default_icon_name("io.github.mumfee.Vexi");
    gint64 t0 = g_get_monotonic_time();
    if (benchmark_mode) {
        g_signal_connect(app, "activate", G_CALLBACK(on_benchmark_activate), &t0);
    } else {
        g_signal_connect(app, "activate", G_CALLBACK(on_activate), (gpointer)initial_file);
    }
    int run_argc = benchmark_mode ? 1 : (initial_file ? 1 : argc);
    return g_application_run(G_APPLICATION(app), run_argc, argv);
}
