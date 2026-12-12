/* ls-swcatalog: システムの AppStream カタログ (swcatalog) が揃っているかの判定
 *
 * Debian では、apt がカタログ (DEP-11) とアイコンを取得し、appstream の apt フック
 * (APT::Update::Post-Invoke-Success) が /var/lib/swcatalog/{yaml,icons} へ展開する。
 * appstream・apt-config-icons を入れた直後は、次の apt update まで何もない。
 * そのときはアプリが PackageKit でキャッシュを更新して取得する (ls-window.c)。
 */
#include "ls-swcatalog.h"

#include <glib/gstdio.h>
#include <gio/gio.h>

#define RETRY_INTERVAL (24 * G_TIME_SPAN_HOUR)

static const gchar *catalog_dirs[] = {
  "/var/lib/swcatalog/yaml",
  "/var/lib/swcatalog/xml",
  "/usr/share/swcatalog/yaml",
  "/usr/share/swcatalog/xml",
  NULL
};

/* ディレクトリに (want_dir なら) サブディレクトリ、そうでなければ何かのエントリがあるか */
static gboolean
dir_has_entries (const gchar *path, gboolean want_dir)
{
  g_autoptr(GDir) dir = g_dir_open (path, 0, NULL);
  const gchar *name;

  if (dir == NULL)
    return FALSE;
  while ((name = g_dir_read_name (dir)) != NULL) {
    g_autofree gchar *child = g_build_filename (path, name, NULL);
    if (!want_dir || g_file_test (child, G_FILE_TEST_IS_DIR))
      return TRUE;
  }
  return FALSE;
}

static gchar *
stamp_path (void)
{
  return g_build_filename (g_get_user_cache_dir (), "lxde-software", "catalog-refresh-stamp", NULL);
}

static gboolean
attempted_recently (void)
{
  g_autofree gchar *path = stamp_path ();
  GStatBuf st;

  if (g_stat (path, &st) != 0)
    return FALSE;
  return g_get_real_time () - (gint64) st.st_mtime * G_USEC_PER_SEC < RETRY_INTERVAL;
}

gboolean
ls_swcatalog_needs_refresh (void)
{
  gboolean has_catalog = FALSE;
  gboolean missing_icons;

  for (guint i = 0; catalog_dirs[i] != NULL; i++)
    has_catalog = has_catalog || dir_has_entries (catalog_dirs[i], FALSE);
  /* apt 由来のカタログ (yaml) があるのにアイコンがない */
  missing_icons = dir_has_entries ("/var/lib/swcatalog/yaml", FALSE) &&
                  !dir_has_entries ("/var/lib/swcatalog/icons", TRUE);

  if (has_catalog && !missing_icons)
    return FALSE;
  g_debug ("swcatalog: catalog %s, icons %s", has_catalog ? "ok" : "missing",
           missing_icons ? "missing" : "ok");
  if (attempted_recently ()) {
    g_debug ("swcatalog: refresh was attempted within a day, skipping");
    return FALSE;
  }
  return TRUE;
}

void
ls_swcatalog_mark_attempted (void)
{
  g_autofree gchar *path = stamp_path ();
  g_autofree gchar *dir = g_path_get_dirname (path);
  g_autoptr(GError) error = NULL;

  g_mkdir_with_parents (dir, 0755);
  if (!g_file_set_contents (path, "", 0, &error))
    g_warning ("swcatalog: cannot write %s: %s", path, error->message);
}
