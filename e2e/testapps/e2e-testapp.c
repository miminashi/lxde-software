/* E2E 環境の動作確認用 GTK3 アプリ
 *   - Entry に名前を入れて "Say hello" → ラベルが "Hello, <name>!" になる
 *   - "Crash" ボタン、または --crash 起動で NULL 参照による SIGSEGV
 */
#include <gtk/gtk.h>
#include <string.h>

static GtkWidget *entry, *label;

static void __attribute__((noinline)) do_crash(const char *reason)
{
    volatile int *p = NULL;
    g_printerr("crashing on purpose: %s\n", reason);
    *p = 42;
}

static void on_hello(GtkButton *b, gpointer d)
{
    gchar *msg = g_strdup_printf("Hello, %s!", gtk_entry_get_text(GTK_ENTRY(entry)));
    gtk_label_set_text(GTK_LABEL(label), msg);
    g_print("%s\n", msg);
    g_free(msg);
}

static void on_crash(GtkButton *b, gpointer d) { do_crash("crash button clicked"); }

static gboolean crash_idle(gpointer d) { do_crash("--crash option"); return G_SOURCE_REMOVE; }

int main(int argc, char **argv)
{
    gboolean crash = argc > 1 && strcmp(argv[1], "--crash") == 0;
    gtk_init(&argc, &argv);
    g_set_prgname("e2e-testapp");

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "E2E Test App");
    gtk_window_set_default_size(GTK_WINDOW(win), 400, 200);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_container_add(GTK_CONTAINER(win), box);

    entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Your name");
    atk_object_set_name(gtk_widget_get_accessible(entry), "Name");
    label = gtk_label_new("(no greeting yet)");
    GtkWidget *hello = gtk_button_new_with_label("Say hello");
    GtkWidget *crashb = gtk_button_new_with_label("Crash");
    g_signal_connect(hello, "clicked", G_CALLBACK(on_hello), NULL);
    g_signal_connect(crashb, "clicked", G_CALLBACK(on_crash), NULL);

    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), hello, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), crashb, FALSE, FALSE, 0);

    gtk_widget_show_all(win);
    if (crash)
        g_timeout_add(500, crash_idle, NULL);
    gtk_main();
    return 0;
}
