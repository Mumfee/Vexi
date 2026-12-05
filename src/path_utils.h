#ifndef PATH_UTILS_H
#define PATH_UTILS_H

#include <glib.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initializes the path resolver with argv[0] if needed.
 */
void path_utils_init(const char *argv0);

/**
 * Resolves the path to a read-only asset file or directory (e.g. "SVGs", "icons/star.svg", "logo.png").
 * The returned string must be freed with g_free().
 */
gchar* path_get_asset_path(const char *subpath);

/**
 * Returns the directory used for storing user data (e.g. saved flags, custom svgs, favorites).
 * The returned string must be freed with g_free().
 */
gchar* path_get_user_data_root(void);

/**
 * Returns the directory for saved flag files (ensures it exists).
 * The returned string must be freed with g_free().
 */
gchar* path_get_saved_flags_dir(void);

/**
 * Returns the directory for custom SVG files (ensures it exists).
 * The returned string must be freed with g_free().
 */
gchar* path_get_custom_svgs_dir(void);

/**
 * Returns the directory for custom SVG PNG previews (ensures it exists).
 * The returned string must be freed with g_free().
 */
gchar* path_get_custom_svgs_pngs_dir(void);

/**
 * Returns the path to the custom SVG tags JSON file.
 * The returned string must be freed with g_free().
 */
gchar* path_get_custom_svgs_json_path(void);

/**
 * Returns the path to the favorites JSON file.
 * The returned string must be freed with g_free().
 */
gchar* path_get_favorites_json_path(void);

#ifdef __cplusplus
}
#endif

#endif /* PATH_UTILS_H */
