#include "path_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib/gstdio.h>

#ifdef _WIN32
#include <windows.h>
#endif

static gchar *s_exe_dir = NULL;

void path_utils_init(const char *argv0) {
    if (s_exe_dir) {
        g_free(s_exe_dir);
        s_exe_dir = NULL;
    }

#ifdef _WIN32
    wchar_t wpath[MAX_PATH];
    if (GetModuleFileNameW(NULL, wpath, MAX_PATH) > 0) {
        char *utf8_path = g_utf16_to_utf8((const guint16*)wpath, -1, NULL, NULL, NULL);
        if (utf8_path) {
            s_exe_dir = g_path_get_dirname(utf8_path);
            g_free(utf8_path);
        }
    }
#elif defined(__linux__)
    gchar *target = g_file_read_link("/proc/self/exe", NULL);
    if (target) {
        s_exe_dir = g_path_get_dirname(target);
        g_free(target);
    }
#endif

    if (!s_exe_dir && argv0 && *argv0) {
        if (g_path_is_absolute(argv0)) {
            s_exe_dir = g_path_get_dirname(argv0);
        } else {
            gchar *cwd = g_get_current_dir();
            gchar *full = g_build_filename(cwd, argv0, NULL);
            s_exe_dir = g_path_get_dirname(full);
            g_free(full);
            g_free(cwd);
        }
    }
}

gchar* path_get_asset_path(const char *subpath) {
    if (!subpath || !*subpath) return g_strdup("");

    // 1. Current working directory
    if (g_file_test(subpath, G_FILE_TEST_EXISTS)) {
        return g_strdup(subpath);
    }

    // 2. Relative to executable directory: <exe_dir>/<subpath>
    if (s_exe_dir) {
        gchar *candidate = g_build_filename(s_exe_dir, subpath, NULL);
        if (g_file_test(candidate, G_FILE_TEST_EXISTS)) {
            return candidate;
        }
        g_free(candidate);

        // 3. Relative to executable share: <exe_dir>/../share/vexi/<subpath>
        candidate = g_build_filename(s_exe_dir, "..", "share", "vexi", subpath, NULL);
        if (g_file_test(candidate, G_FILE_TEST_EXISTS)) {
            return candidate;
        }
        g_free(candidate);
    }

    // 4. Flatpak standard location: /app/share/vexi/<subpath>
    gchar *flatpak_loc = g_build_filename("/app", "share", "vexi", subpath, NULL);
    if (g_file_test(flatpak_loc, G_FILE_TEST_EXISTS)) {
        return flatpak_loc;
    }
    g_free(flatpak_loc);

#ifdef DATADIR
    gchar *datadir_loc = g_build_filename(DATADIR, "vexi", subpath, NULL);
    if (g_file_test(datadir_loc, G_FILE_TEST_EXISTS)) {
        return datadir_loc;
    }
    g_free(datadir_loc);
#endif

    // Fallback: return subpath as is
    return g_strdup(subpath);
}

gchar* path_get_user_data_root(void) {
    // If inside Flatpak sandbox, always use XDG user data dir (~/.var/app/io.github.mumfee.Vexi/data/vexi)
    if (g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS)) {
        return g_build_filename(g_get_user_data_dir(), "vexi", NULL);
    }

    // If running in development or portable mode (e.g. ./saved_flags or .portable exists in cwd)
    if (g_file_test("saved_flags", G_FILE_TEST_IS_DIR) || g_file_test(".portable", G_FILE_TEST_EXISTS)) {
        return g_strdup(".");
    }

    // If on Windows and portable marker exists near exe
    if (s_exe_dir) {
        gchar *portable_file = g_build_filename(s_exe_dir, ".portable", NULL);
        gchar *local_saved = g_build_filename(s_exe_dir, "saved_flags", NULL);
        if (g_file_test(portable_file, G_FILE_TEST_EXISTS) || g_file_test(local_saved, G_FILE_TEST_IS_DIR)) {
            g_free(portable_file);
            g_free(local_saved);
            return g_strdup(s_exe_dir);
        }
        g_free(portable_file);
        g_free(local_saved);
    }

    // Standard desktop installation: use XDG user data dir
    return g_build_filename(g_get_user_data_dir(), "vexi", NULL);
}

gchar* path_get_saved_flags_dir(void) {
    gchar *root = path_get_user_data_root();
    gchar *dir = g_build_filename(root, "saved_flags", NULL);
    g_mkdir_with_parents(dir, 0755);
    g_free(root);
    return dir;
}

gchar* path_get_custom_svgs_dir(void) {
    gchar *root = path_get_user_data_root();
    gchar *dir = g_build_filename(root, "custom_svgs", NULL);
    g_mkdir_with_parents(dir, 0755);
    g_free(root);
    return dir;
}

gchar* path_get_custom_svgs_pngs_dir(void) {
    gchar *root = path_get_user_data_root();
    gchar *dir = g_build_filename(root, "custom_svgs_pngs", NULL);
    g_mkdir_with_parents(dir, 0755);
    g_free(root);
    return dir;
}

gchar* path_get_custom_svgs_json_path(void) {
    gchar *dir = path_get_custom_svgs_dir();
    gchar *path = g_build_filename(dir, "custom_svg_data.json", NULL);
    g_free(dir);
    return path;
}

gchar* path_get_favorites_json_path(void) {
    gchar *root = path_get_user_data_root();
    g_mkdir_with_parents(root, 0755);
    gchar *path = g_build_filename(root, "favorites.json", NULL);
    g_free(root);
    return path;
}
