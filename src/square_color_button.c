#include "square_color_button.h"
#include <math.h>

static void on_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    SquareColorButton *btn = (SquareColorButton*)user_data;
    double size = fmin(width, height);
    double x = (width - size) / 2.0;
    double y = (height - size) / 2.0;
    double r = fmin(4.0, size / 2.0);

    cairo_new_sub_path(cr);
    cairo_arc(cr, x + size - r, y + r, r, -G_PI / 2.0, 0);
    cairo_arc(cr, x + size - r, y + size - r, r, 0, G_PI / 2.0);
    cairo_arc(cr, x + r, y + size - r, r, G_PI / 2.0, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3.0 * G_PI / 2.0);
    cairo_close_path(cr);

    gdk_cairo_set_source_rgba(cr, &btn->rgba);
    cairo_fill_preserve(cr);

    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.3);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
}

typedef struct {
    SquareColorButton *btn;
    gboolean *is_alive;
} ColorChooseTask;

static void on_color_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    ColorChooseTask *task = (ColorChooseTask*)user_data;
    gboolean alive = task->is_alive ? *task->is_alive : FALSE;

    GError *error = NULL;
    GdkRGBA *color = gtk_color_dialog_choose_rgba_finish(GTK_COLOR_DIALOG(source), res, &error);

    if (alive && color) {
        SquareColorButton *btn = task->btn;
        btn->rgba = *color;
        if (btn->drawing_area) {
            gtk_widget_queue_draw(btn->drawing_area);
        }
        if (btn->callback) {
            btn->callback(btn, btn->user_data);
        }
    }

    if (color) gdk_rgba_free(color);
    if (error) {
        if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            // User simply cancelled dialog or dismissed it, normal flow
        }
        g_error_free(error);
    }

    if (task->is_alive) g_rc_box_release(task->is_alive);
    g_free(task);
}

static void on_clicked(GtkButton *button, gpointer user_data) {
    SquareColorButton *btn = (SquareColorButton*)user_data;
    GtkColorDialog *dialog = gtk_color_dialog_new();
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(button));
    GtkWindow *window = GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL;

    ColorChooseTask *task = g_new0(ColorChooseTask, 1);
    task->btn = btn;
    task->is_alive = btn->is_alive ? g_rc_box_acquire(btn->is_alive) : NULL;

    gtk_color_dialog_choose_rgba(dialog, window, &btn->rgba, btn->cancellable, on_color_chosen, task);
    g_object_unref(dialog);
}

SquareColorButton* square_color_button_new(const GdkRGBA *initial_color, SquareColorCallback callback, gpointer user_data) {
    SquareColorButton *btn = g_new0(SquareColorButton, 1);
    if (initial_color) {
        btn->rgba = *initial_color;
    } else {
        btn->rgba = (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
    }
    btn->callback = callback;
    btn->user_data = user_data;
    btn->cancellable = g_cancellable_new();
    btn->is_alive = g_rc_box_new0(gboolean);
    *btn->is_alive = TRUE;

    btn->button = gtk_button_new();
    gtk_widget_add_css_class(btn->button, "flat");
    gtk_widget_set_size_request(btn->button, SQUARE_COLOR_BUTTON_SIZE, SQUARE_COLOR_BUTTON_SIZE);
    gtk_widget_set_halign(btn->button, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(btn->button, GTK_ALIGN_CENTER);

    btn->drawing_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(btn->drawing_area, SQUARE_COLOR_BUTTON_SIZE, SQUARE_COLOR_BUTTON_SIZE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(btn->drawing_area), on_draw, btn, NULL);
    gtk_button_set_child(GTK_BUTTON(btn->button), btn->drawing_area);

    g_signal_connect(btn->button, "clicked", G_CALLBACK(on_clicked), btn);

    // Free wrapper when button is destroyed
    g_object_set_data_full(G_OBJECT(btn->button), "square-color-btn", btn, (GDestroyNotify)square_color_button_free);

    return btn;
}

GtkWidget* square_color_button_get_widget(SquareColorButton *btn) {
    return btn ? btn->button : NULL;
}

void square_color_button_set_rgba(SquareColorButton *btn, const GdkRGBA *rgba) {
    if (!btn || !rgba) return;
    btn->rgba = *rgba;
    if (btn->drawing_area) {
        gtk_widget_queue_draw(btn->drawing_area);
    }
}

void square_color_button_get_rgba(SquareColorButton *btn, GdkRGBA *out_rgba) {
    if (btn && out_rgba) {
        *out_rgba = btn->rgba;
    }
}

void square_color_button_free(SquareColorButton *btn) {
    if (btn) {
        if (btn->is_alive) {
            *btn->is_alive = FALSE;
            g_rc_box_release(btn->is_alive);
            btn->is_alive = NULL;
        }
        if (btn->cancellable) {
            g_cancellable_cancel(btn->cancellable);
            g_object_unref(btn->cancellable);
            btn->cancellable = NULL;
        }
        g_free(btn);
    }
}
