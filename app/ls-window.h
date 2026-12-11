/* ls-window: メインウィンドウ */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define LS_TYPE_WINDOW (ls_window_get_type ())
G_DECLARE_FINAL_TYPE (LsWindow, ls_window, LS, WINDOW, GtkApplicationWindow)

GtkWidget *ls_window_new (GtkApplication *app);

G_END_DECLS
