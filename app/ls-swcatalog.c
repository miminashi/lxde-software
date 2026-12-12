/* ls-swcatalog: システムの AppStream カタログ (swcatalog) とアイコンの状態
 *
 * Debian では、apt がカタログ (DEP-11) とアイコンを取得し、appstream の apt フック
 * (APT::Update::Post-Invoke-Success) が /var/lib/swcatalog/{yaml,icons} へ展開する。
 * appstream・apt-config-icons を入れた直後は、次の apt update まで何もない。
 * そのときはアプリが PackageKit でキャッシュを更新して取得する (ls-window.c)。
 *
 * アイコンが揃っているかは、ディレクトリの有無ではなく、カタログのアプリのアイコンが
 * 実際に読めるかで判定する (取得元ごとの欠け・空のディレクトリ・権限の問題も拾うため)。
 */
#include "ls-swcatalog.h"

#include <errno.h>
#include <string.h>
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

/* AppStream の cached アイコンの置き場所 (DEP-11 / ローカル metainfo) */
static const gchar *icon_roots[] = {
  "/var/lib/swcatalog/icons",
  "/var/lib/app-info/icons",
  "/var/cache/app-info/icons",
  "/usr/share/swcatalog/icons",
  "/usr/share/app-info/icons",
  NULL
};

gboolean
ls_debug_enabled (void)
{
  return !g_log_writer_default_would_drop (G_LOG_LEVEL_DEBUG, G_LOG_DOMAIN);
}

/* path が読めるファイルなら TRUE。読めないときは理由を *reason に入れる (既にあれば上書きしない) */
static gboolean
readable_file (const gchar *path, gchar **reason)
{
  GStatBuf st;

  if (g_stat (path, &st) != 0) {
    int err = errno;
    if (err != ENOENT && reason != NULL && *reason == NULL)
      *reason = g_strdup_printf ("%s: %s", path, g_strerror (err));
    return FALSE;
  }
  if (g_access (path, R_OK) != 0) {
    if (reason != NULL && *reason == NULL)
      *reason = g_strdup_printf ("%s: %s", path, g_strerror (errno));
    return FALSE;
  }
  return TRUE;
}

/* <root>/<origin> の一覧。アイコンを 1 つ探すたびにディレクトリを読むと遅い
 * (起動時に全アプリ分を調べる) ので、数秒だけ使い回す */
static GPtrArray *
origin_dirs (void)
{
  static GPtrArray *dirs = NULL;
  static gint64 stamp = 0;
  gint64 now = g_get_monotonic_time ();

  if (dirs != NULL && now - stamp < 5 * G_USEC_PER_SEC)
    return dirs;
  g_clear_pointer (&dirs, g_ptr_array_unref);
  dirs = g_ptr_array_new_with_free_func (g_free);
  stamp = now;
  for (guint i = 0; icon_roots[i] != NULL; i++) {
    g_autoptr(GDir) dir = g_dir_open (icon_roots[i], 0, NULL);
    const gchar *origin;

    while (dir != NULL && (origin = g_dir_read_name (dir)) != NULL)
      g_ptr_array_add (dirs, g_build_filename (icon_roots[i], origin, NULL));
  }
  return dirs;
}

/* <root>/<origin>/<W>x<H>[@<scale>]/<name> を探す */
static gchar *
find_cached_icon (const gchar *name, guint width, guint height, guint scale, gchar **reason)
{
  g_autofree gchar *size_dir = scale > 1 ? g_strdup_printf ("%ux%u@%u", width, height, scale)
                                         : g_strdup_printf ("%ux%u", width, height);
  GPtrArray *dirs = origin_dirs ();

  for (guint i = 0; i < dirs->len; i++) {
    g_autofree gchar *path = g_build_filename (g_ptr_array_index (dirs, i), size_dir, name, NULL);
    if (readable_file (path, reason))
      return g_steal_pointer (&path);
  }
  if (reason != NULL && *reason == NULL)
    *reason = g_strdup_printf ("%s/%s がどのアイコンディレクトリにもない", size_dir, name);
  return NULL;
}

gchar *
ls_swcatalog_resolve_icon (AsIcon *icon, gchar **reason)
{
  const gchar *name = as_icon_get_name (icon);
  const gchar *filename = as_icon_get_filename (icon);
  AsIconKind kind = as_icon_get_kind (icon);

  if (filename != NULL && g_path_is_absolute (filename)) {
    if (readable_file (filename, reason))
      return g_strdup (filename);
    if (reason != NULL && *reason == NULL)
      *reason = g_strdup_printf ("%s: ファイルがない", filename);
    return NULL;
  }
  if (kind == AS_ICON_KIND_CACHED && name != NULL)
    return find_cached_icon (name, as_icon_get_width (icon), as_icon_get_height (icon),
                             as_icon_get_scale (icon), reason);
  if (reason != NULL && *reason == NULL)
    *reason = g_strdup ("ファイル名がない");
  return NULL;
}

/* ディレクトリに何かのエントリがあるか */
static gboolean
dir_has_entries (const gchar *path)
{
  g_autoptr(GDir) dir = g_dir_open (path, 0, NULL);

  return dir != NULL && g_dir_read_name (dir) != NULL;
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
ls_swcatalog_icons_missing (guint with_cached, guint missing)
{
  return with_cached > 0 && missing * 2 >= with_cached;
}

gboolean
ls_swcatalog_needs_refresh (guint with_cached, guint missing)
{
  gboolean has_catalog = FALSE;
  gboolean missing_icons = ls_swcatalog_icons_missing (with_cached, missing);

  for (guint i = 0; catalog_dirs[i] != NULL; i++)
    has_catalog = has_catalog || dir_has_entries (catalog_dirs[i]);

  g_debug ("swcatalog: catalog %s, icons %u/%u missing (%s)", has_catalog ? "ok" : "missing",
           missing, with_cached, missing_icons ? "missing" : "ok");
  if (has_catalog && !missing_icons)
    return FALSE;
  if (attempted_recently ()) {
    g_debug ("swcatalog: refresh was attempted within a day, skipping "
             "(remove ~/.cache/lxde-software/catalog-refresh-stamp to retry)");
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

static void
log_dir_listing (const gchar *path)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GDir) dir = g_dir_open (path, 0, &error);
  const gchar *name;
  guint n = 0;

  if (dir == NULL) {
    g_debug ("swcatalog: %s: %s", path, error->message);
    return;
  }
  while ((name = g_dir_read_name (dir)) != NULL) {
    g_autofree gchar *child = g_build_filename (path, name, NULL);
    g_autofree gchar *target = g_file_read_link (child, NULL);
    g_debug ("swcatalog: %s/%s%s%s", path, name, target ? " -> " : "", target ? target : "");
    n++;
  }
  if (n == 0)
    g_debug ("swcatalog: %s: (空)", path);
}

static void
log_icon_dirs (void)
{
  for (guint i = 0; icon_roots[i] != NULL; i++) {
    g_autoptr(GDir) dir = g_dir_open (icon_roots[i], 0, NULL);
    const gchar *origin;

    if (dir == NULL)
      continue;
    while ((origin = g_dir_read_name (dir)) != NULL) {
      g_autofree gchar *odir = g_build_filename (icon_roots[i], origin, NULL);
      g_autoptr(GError) error = NULL;
      g_autoptr(GDir) sizes = g_dir_open (odir, 0, &error);
      const gchar *size;

      if (sizes == NULL) {
        g_debug ("swcatalog: %s: %s", odir, error->message);
        continue;
      }
      while ((size = g_dir_read_name (sizes)) != NULL) {
        g_autofree gchar *sdir = g_build_filename (odir, size, NULL);
        g_autoptr(GError) serr = NULL;
        g_autoptr(GDir) files = g_dir_open (sdir, 0, &serr);
        GStatBuf st;
        guint n = 0;

        if (files != NULL)
          while (g_dir_read_name (files) != NULL)
            n++;
        if (g_stat (sdir, &st) == 0)
          g_debug ("swcatalog: %s: %u 件 (mode %o, uid %u)%s%s", sdir, n,
                   (guint) (st.st_mode & 07777), (guint) st.st_uid,
                   serr ? " " : "", serr ? serr->message : "");
      }
    }
  }
}

/* apt の設定で DEP-11 (カタログ・アイコン) の取得が有効か */
static void
log_apt_targets (void)
{
  g_autofree gchar *out = NULL;
  g_autoptr(GError) error = NULL;
  const gchar *argv[] = { "apt-config", "dump", NULL };
  g_auto(GStrv) lines = NULL;

  if (!g_spawn_sync (NULL, (gchar **) argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                     NULL, NULL, &out, NULL, NULL, &error)) {
    g_debug ("swcatalog: apt-config: %s", error->message);
    return;
  }
  lines = g_strsplit (out, "\n", -1);
  for (guint i = 0; lines[i] != NULL; i++) {
    if (g_str_has_prefix (lines[i], "Acquire::IndexTargets::deb::DEP-11") &&
        (strstr (lines[i], "::DefaultEnabled ") != NULL || strstr (lines[i], "::MetaKey ") != NULL))
      g_debug ("swcatalog: apt: %s", lines[i]);
  }
}

void
ls_swcatalog_log_state (void)
{
  if (!ls_debug_enabled ())
    return;
  for (guint i = 0; catalog_dirs[i] != NULL; i++)
    log_dir_listing (catalog_dirs[i]);
  log_icon_dirs ();
  log_apt_targets ();
}
