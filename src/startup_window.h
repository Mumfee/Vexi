#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

#define STARTUP_TYPE_WINDOW (startup_window_get_type())
G_DECLARE_FINAL_TYPE(StartupWindow, startup_window, STARTUP, WINDOW, AdwApplicationWindow)

StartupWindow* startup_window_new(GtkApplication *app);
StartupWindow* startup_window_get_instance(void);
void startup_window_present_hub(GtkApplication *app);
void startup_window_refresh(StartupWindow *self);

G_END_DECLS
