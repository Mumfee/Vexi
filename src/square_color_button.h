#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define SQUARE_COLOR_BUTTON_SIZE 32

typedef struct _SquareColorButton SquareColorButton;

typedef void (*SquareColorCallback)(SquareColorButton *btn, gpointer user_data);

struct _SquareColorButton {
    GtkWidget *button;
    GtkWidget *drawing_area;
    GdkRGBA rgba;
    SquareColorCallback callback;
    gpointer user_data;
    GCancellable *cancellable;
    gboolean *is_alive;
};

SquareColorButton* square_color_button_new(const GdkRGBA *initial_color, SquareColorCallback callback, gpointer user_data);

GtkWidget* square_color_button_get_widget(SquareColorButton *btn);

void square_color_button_set_rgba(SquareColorButton *btn, const GdkRGBA *rgba);

void square_color_button_get_rgba(SquareColorButton *btn, GdkRGBA *out_rgba);

void square_color_button_free(SquareColorButton *btn);

G_END_DECLS
