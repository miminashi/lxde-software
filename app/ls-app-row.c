/* ls-app-row: アプリ一覧の行とアイコンの作成 */
#include "ls-app-row.h"

#include <string.h>

/* AppStream の cached アイコンの置き場所 (DEP-11 / ローカル metainfo) */
static const gchar *icon_roots[] = {
  "/var/lib/swcatalog/icons",
  "/var/lib/app-info/icons",
  "/var/cache/app-info/icons",
  "/usr/share/swcatalog/icons",
  "/usr/share/app-info/icons",
  NULL
};

/* <root>/<origin>/<W>x<H>[@<scale>]/<name> を探す */
static gchar *
find_cached_icon (const gchar *name, guint width, guint height, guint scale)
{
  g_autofree gchar *size_dir = scale > 1 ? g_strdup_printf ("%ux%u@%u", width, height, scale)
                                         : g_strdup_printf ("%ux%u", width, height);

  for (guint i = 0; icon_roots[i] != NULL; i++) {
    g_autoptr(GDir) dir = g_dir_open (icon_roots[i], 0, NULL);
    const gchar *origin;

    if (dir == NULL)
      continue;
    while ((origin = g_dir_read_name (dir)) != NULL) {
      g_autofree gchar *path = g_build_filename (icon_roots[i], origin, size_dir, name, NULL);
      if (g_file_test (path, G_FILE_TEST_EXISTS))
        return g_steal_pointer (&path);
    }
  }
  return NULL;
}

static GdkPixbuf *
load_icon_file (const gchar *path, gint size)
{
  if (path == NULL || !g_file_test (path, G_FILE_TEST_EXISTS))
    return NULL;
  return gdk_pixbuf_new_from_file_at_size (path, size, size, NULL);
}

/* アイコンの実ピクセルサイズ (width × scale) */
static guint
icon_pixels (AsIcon *icon)
{
  return as_icon_get_width (icon) * MAX (as_icon_get_scale (icon), 1u);
}

/* 要求サイズ以上で最小のものを先に、足りないものは大きい順に並べる */
static gint
compare_icon_fit (gconstpointer a, gconstpointer b, gpointer user_data)
{
  guint want = GPOINTER_TO_UINT (user_data);
  guint pa = icon_pixels (*(AsIcon **) a);
  guint pb = icon_pixels (*(AsIcon **) b);
  gboolean ok_a = pa >= want, ok_b = pb >= want;

  if (ok_a != ok_b)
    return ok_a ? -1 : 1;
  if (ok_a)
    return (gint) pa - (gint) pb;
  return (gint) pb - (gint) pa;
}

static GtkWidget *
image_with_source (GtkWidget *image, gint size, const gchar *source)
{
  gtk_image_set_pixel_size (GTK_IMAGE (image), size);
  /* 取得元 (cached / local / stock / theme / generic) を支援技術・E2E テスト向けに公開する */
  atk_object_set_name (gtk_widget_get_accessible (image), "アイコン");
  atk_object_set_description (gtk_widget_get_accessible (image), source);
  return image;
}

/* テーマのアイコン名として使える形 (拡張子やディレクトリを除く) */
static gchar *
theme_name_from (const gchar *name)
{
  gchar *base = g_path_get_basename (name);
  gchar *dot = strrchr (base, '.');

  if (dot != NULL && (g_str_equal (dot, ".png") || g_str_equal (dot, ".svg") ||
                      g_str_equal (dot, ".xpm")))
    *dot = '\0';
  return base;
}

GtkWidget *
ls_app_icon_new (AsComponent *cpt, gint size)
{
  GtkIconTheme *theme = gtk_icon_theme_get_default ();
  GPtrArray *icons = as_component_get_icons (cpt);
  g_autoptr(GPtrArray) files = g_ptr_array_new ();

  if (icons == NULL)
    return image_with_source (gtk_image_new_from_icon_name ("application-x-executable",
                                                            GTK_ICON_SIZE_DIALOG), size, "generic");

  /* 1. ファイルのあるアイコン (cached / local) を、サイズの合う順に試す */
  for (guint i = 0; i < icons->len; i++) {
    AsIcon *icon = g_ptr_array_index (icons, i);
    AsIconKind kind = as_icon_get_kind (icon);
    if (kind == AS_ICON_KIND_CACHED || kind == AS_ICON_KIND_LOCAL)
      g_ptr_array_add (files, icon);
  }
  g_ptr_array_sort_with_data (files, compare_icon_fit, GUINT_TO_POINTER ((guint) size));

  for (guint i = 0; i < files->len; i++) {
    AsIcon *icon = g_ptr_array_index (files, i);
    const gchar *name = as_icon_get_name (icon);
    const gchar *filename = as_icon_get_filename (icon);
    g_autofree gchar *path = NULL;
    g_autoptr(GdkPixbuf) pixbuf = NULL;

    if (filename != NULL && g_path_is_absolute (filename))
      path = g_strdup (filename);
    else if (as_icon_get_kind (icon) == AS_ICON_KIND_CACHED && name != NULL)
      path = find_cached_icon (name, as_icon_get_width (icon), as_icon_get_height (icon),
                               as_icon_get_scale (icon));
    pixbuf = load_icon_file (path, size);
    if (pixbuf != NULL)
      return image_with_source (gtk_image_new_from_pixbuf (pixbuf), size,
                                as_icon_get_kind (icon) == AS_ICON_KIND_CACHED ? "cached" : "local");
  }

  /* 2. stock アイコン (テーマのアイコン名) */
  for (guint i = 0; i < icons->len; i++) {
    AsIcon *icon = g_ptr_array_index (icons, i);
    const gchar *name = as_icon_get_name (icon);
    if (as_icon_get_kind (icon) == AS_ICON_KIND_STOCK && name != NULL &&
        gtk_icon_theme_has_icon (theme, name))
      return image_with_source (gtk_image_new_from_icon_name (name, GTK_ICON_SIZE_DIALOG),
                                size, "stock");
  }

  /* 3. キャッシュが無い場合 (DEP-11 のアイコンを取得していない等) は、
   *    cached アイコンのファイル名からテーマを探す (インストール済みアプリ向け) */
  for (guint i = 0; i < files->len; i++) {
    const gchar *name = as_icon_get_name (g_ptr_array_index (files, i));
    g_autofree gchar *theme_name = name ? theme_name_from (name) : NULL;
    if (theme_name != NULL && gtk_icon_theme_has_icon (theme, theme_name))
      return image_with_source (gtk_image_new_from_icon_name (theme_name, GTK_ICON_SIZE_DIALOG),
                                size, "theme");
  }

  return image_with_source (gtk_image_new_from_icon_name ("application-x-executable",
                                                          GTK_ICON_SIZE_DIALOG), size, "generic");
}

GtkWidget *
ls_app_row_new (AsComponent *cpt, gboolean installed)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *hbox = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *vbox = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  GtkWidget *icon = ls_app_icon_new (cpt, 48);
  GtkWidget *name_label, *summary_label;
  const gchar *name = as_component_get_name (cpt);
  const gchar *summary = as_component_get_summary (cpt);
  g_autofree gchar *markup = g_markup_printf_escaped ("<b>%s</b>", name ? name : "");

  gtk_container_set_border_width (GTK_CONTAINER (hbox), 6);
  gtk_image_set_pixel_size (GTK_IMAGE (icon), 48);

  name_label = gtk_label_new (NULL);
  gtk_label_set_markup (GTK_LABEL (name_label), markup);
  gtk_label_set_xalign (GTK_LABEL (name_label), 0.0);

  summary_label = gtk_label_new (summary ? summary : "");
  gtk_label_set_xalign (GTK_LABEL (summary_label), 0.0);
  gtk_label_set_ellipsize (GTK_LABEL (summary_label), PANGO_ELLIPSIZE_END);
  gtk_style_context_add_class (gtk_widget_get_style_context (summary_label), "dim-label");

  gtk_box_pack_start (GTK_BOX (vbox), name_label, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (vbox), summary_label, FALSE, FALSE, 0);
  gtk_widget_set_valign (vbox, GTK_ALIGN_CENTER);

  gtk_box_pack_start (GTK_BOX (hbox), icon, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (hbox), vbox, TRUE, TRUE, 0);
  if (installed)
    gtk_box_pack_end (GTK_BOX (hbox), gtk_label_new ("インストール済み"), FALSE, FALSE, 0);

  gtk_container_add (GTK_CONTAINER (row), hbox);
  g_object_set_data_full (G_OBJECT (row), "ls-component", g_object_ref (cpt), g_object_unref);

  /* AT-SPI (E2E テスト・支援技術) からアプリ名で行を見つけられるようにする */
  atk_object_set_name (gtk_widget_get_accessible (row), name ? name : "");

  gtk_widget_show_all (row);
  return row;
}

AsComponent *
ls_app_row_get_component (GtkListBoxRow *row)
{
  return g_object_get_data (G_OBJECT (row), "ls-component");
}
