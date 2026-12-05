#pragma once

#include <adwaita.h>
#include "workspace.h"
#include "svg_viewer.h"
#include "object_row.h"
#include "square_color_button.h"

G_BEGIN_DECLS

#define FLAG_MAKER_TYPE_WINDOW (flag_maker_window_get_type())
G_DECLARE_FINAL_TYPE(FlagMakerWindow, flag_maker_window, FLAG_MAKER, WINDOW, AdwApplicationWindow)

FlagMakerWindow* flag_maker_window_new(GtkApplication *app);
FlagMakerWindow* flag_maker_window_new_with_file(GtkApplication *app, const char *file_path);
FlagMakerWindow* flag_maker_window_new_random(GtkApplication *app);
const char* flag_maker_window_get_file_path(FlagMakerWindow *win);
const char* flag_maker_window_get_flag_name(FlagMakerWindow *win);
void flag_maker_window_reset_file_path(FlagMakerWindow *win);
gboolean flag_maker_window_load_file(FlagMakerWindow *win, const char *file_path);
gboolean flag_maker_window_save_current(FlagMakerWindow *win);
void flag_maker_window_update_name_and_path(FlagMakerWindow *win, const char *new_name, const char *new_path);
void flag_maker_window_generate_random(FlagMakerWindow *win);

G_END_DECLS
