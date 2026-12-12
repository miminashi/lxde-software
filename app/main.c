/* lxde-software: LXDE 向けの軽量なソフトウェアセンター */
#include <gtk/gtk.h>
#include <locale.h>

#include "ls-window.h"

static void
activate_cb (GtkApplication *app, gpointer user_data)
{
  GtkWindow *window = gtk_application_get_active_window (app);

  if (window == NULL)
    window = GTK_WINDOW (ls_window_new (app));
  gtk_window_present (window);
}

int
main (int argc, char **argv)
{
  g_autoptr(GtkApplication) app = NULL;

  setlocale (LC_ALL, "");
  g_set_prgname ("lxde-software");
  g_set_application_name ("ソフトウェア");

  app = gtk_application_new ("io.github.miminashi.LxdeSoftware", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect (app, "activate", G_CALLBACK (activate_cb), NULL);
  return g_application_run (G_APPLICATION (app), argc, argv);
}
