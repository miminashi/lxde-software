/* ls-catalog: AppStream カタログ (AsPool) のラッパー
 *
 * gnome-software は AppStream XML を独自に libxmlb の silo へ変換しているが
 * (src/gnome-software/plugins/core/gs-plugin-appstream.c)、ここでは
 * libappstream の AsPool のキャッシュと検索をそのまま使う。
 */
#include "ls-catalog.h"
#include "ls-swcatalog.h"

struct _LsCatalog {
  GObject  parent_instance;
  AsPool  *pool;
};

G_DEFINE_TYPE (LsCatalog, ls_catalog, G_TYPE_OBJECT)

static void
ls_catalog_finalize (GObject *object)
{
  LsCatalog *self = LS_CATALOG (object);

  g_clear_object (&self->pool);
  G_OBJECT_CLASS (ls_catalog_parent_class)->finalize (object);
}

static void
ls_catalog_class_init (LsCatalogClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = ls_catalog_finalize;
}

static void
ls_catalog_init (LsCatalog *self)
{
  self->pool = as_pool_new ();
}

LsCatalog *
ls_catalog_new (void)
{
  return g_object_new (LS_TYPE_CATALOG, NULL);
}

static void
pool_load_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  GError *error = NULL;

  if (!as_pool_load_finish (AS_POOL (source), res, &error))
    g_task_return_error (task, error);
  else
    g_task_return_boolean (task, TRUE);
}

void
ls_catalog_load_async (LsCatalog           *self,
                       GCancellable        *cancellable,
                       GAsyncReadyCallback  callback,
                       gpointer             user_data)
{
  GTask *task = g_task_new (self, cancellable, callback, user_data);

  as_pool_load_async (self->pool, cancellable, pool_load_cb, task);
}

static void
pool_reload_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  LsCatalog *self = g_task_get_source_object (task);
  GError *error = NULL;

  if (!as_pool_load_finish (AS_POOL (source), res, &error)) {
    g_task_return_error (task, error);
    return;
  }
  g_set_object (&self->pool, AS_POOL (source));
  g_task_return_boolean (task, TRUE);
}

void
ls_catalog_reload_async (LsCatalog           *self,
                         GCancellable        *cancellable,
                         GAsyncReadyCallback  callback,
                         gpointer             user_data)
{
  GTask *task = g_task_new (self, cancellable, callback, user_data);
  g_autoptr(AsPool) pool = as_pool_new ();

  as_pool_load_async (pool, cancellable, pool_reload_cb, task);
}

gboolean
ls_catalog_load_finish (LsCatalog *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}

const gchar *
ls_component_get_pkgname (AsComponent *cpt)
{
  gchar **pkgnames = as_component_get_pkgnames (cpt);

  if (pkgnames == NULL || pkgnames[0] == NULL || pkgnames[0][0] == '\0')
    return NULL;
  return pkgnames[0];
}

static gint
compare_by_name (gconstpointer a, gconstpointer b)
{
  AsComponent *ca = *(AsComponent **) a;
  AsComponent *cb = *(AsComponent **) b;
  const gchar *na = as_component_get_name (ca);
  const gchar *nb = as_component_get_name (cb);

  return g_utf8_collate (na ? na : "", nb ? nb : "");
}

/* AsComponentBox から、表示対象 (パッケージ名ありのデスクトップアプリ) だけを
 * 重複 (同じ ID) を除いて取り出す。sort_by_name なら名前順に並べ、そうでなければ元の順
 * (検索なら関連度順) のまま */
static GPtrArray *
filter_box_sorted (AsComponentBox *box, gboolean sort_by_name)
{
  GPtrArray *out = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr(GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);

  if (box == NULL)
    return out;

  for (guint i = 0; i < as_component_box_len (box); i++) {
    AsComponent *cpt = as_component_box_index (box, i);
    const gchar *id = as_component_get_id (cpt);

    if (as_component_get_kind (cpt) != AS_COMPONENT_KIND_DESKTOP_APP)
      continue;
    if (ls_component_get_pkgname (cpt) == NULL || id == NULL)
      continue;
    if (!g_hash_table_add (seen, (gpointer) id))
      continue;
    g_ptr_array_add (out, g_object_ref (cpt));
  }
  if (sort_by_name)
    g_ptr_array_sort (out, compare_by_name);
  return out;
}

static GPtrArray *
filter_box (AsComponentBox *box)
{
  return filter_box_sorted (box, TRUE);
}

/* 検索は 1 回 0.3〜0.8 秒、カテゴリの取得と並べ替えも数百 ms かかるので、メインループの外
 * (スレッド) で行う。AsPool は内部の GRWLock で守られているので、別スレッドから使ってよい。
 * 再読み込み (ls_catalog_reload_async) でプールが差し替わっても、使用中のプールは ref で保つ */
typedef enum {
  QUERY_SEARCH,
  QUERY_CATEGORY,
} QueryKind;

typedef struct {
  QueryKind  kind;
  gchar     *text;   /* 検索語かカテゴリ ID */
  AsPool    *pool;
} QueryData;

static void
query_data_free (QueryData *data)
{
  g_free (data->text);
  g_object_unref (data->pool);
  g_free (data);
}

static void
query_thread (GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable)
{
  QueryData *data = task_data;
  g_autoptr(AsComponentBox) box = NULL;
  GPtrArray *apps;

  if (g_task_return_error_if_cancelled (task))
    return;
  if (data->kind == QUERY_SEARCH) {
    box = as_pool_search (data->pool, data->text);
  } else {
    const gchar *cats[] = { data->text, NULL };
    box = as_pool_get_components_by_categories (data->pool, (gchar **) cats);
  }
  if (g_task_return_error_if_cancelled (task))
    return;
  /* 検索は関連度順のまま、カテゴリは名前順 */
  apps = filter_box_sorted (box, data->kind == QUERY_CATEGORY);
  g_task_return_pointer (task, apps, (GDestroyNotify) g_ptr_array_unref);
}

static void
query_async (LsCatalog           *self,
             QueryKind            kind,
             const gchar         *text,
             GCancellable        *cancellable,
             GAsyncReadyCallback  callback,
             gpointer             user_data,
             gpointer             source_tag)
{
  g_autoptr(GTask) task = g_task_new (self, cancellable, callback, user_data);
  QueryData *data = g_new0 (QueryData, 1);

  data->kind = kind;
  data->text = g_strdup (text);
  data->pool = g_object_ref (self->pool);
  g_task_set_source_tag (task, source_tag);
  g_task_set_task_data (task, data, (GDestroyNotify) query_data_free);
  g_task_run_in_thread (task, query_thread);
}

void
ls_catalog_search_async (LsCatalog           *self,
                         const gchar         *text,
                         GCancellable        *cancellable,
                         GAsyncReadyCallback  callback,
                         gpointer             user_data)
{
  query_async (self, QUERY_SEARCH, text, cancellable, callback, user_data, ls_catalog_search_async);
}

GPtrArray *
ls_catalog_search_finish (LsCatalog *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

void
ls_catalog_by_category_async (LsCatalog           *self,
                              const gchar         *category,
                              GCancellable        *cancellable,
                              GAsyncReadyCallback  callback,
                              gpointer             user_data)
{
  query_async (self, QUERY_CATEGORY, category, cancellable, callback, user_data,
               ls_catalog_by_category_async);
}

GPtrArray *
ls_catalog_by_category_finish (LsCatalog *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

GPtrArray *
ls_catalog_all_apps (LsCatalog *self)
{
  g_autoptr(AsComponentBox) box =
    as_pool_get_components_by_kind (self->pool, AS_COMPONENT_KIND_DESKTOP_APP);

  return filter_box (box);
}

void
ls_catalog_count_icons (LsCatalog *self, guint *with_cached, guint *missing)
{
  g_autoptr(AsComponentBox) box =
    as_pool_get_components_by_kind (self->pool, AS_COMPONENT_KIND_DESKTOP_APP);
  guint n_apps = 0, n_cached = 0, n_missing = 0;

  /* 起動時に呼ぶので、filter_box() の並べ替えは省く */
  for (guint i = 0; box != NULL && i < as_component_box_len (box); i++) {
    AsComponent *cpt = as_component_box_index (box, i);
    GPtrArray *icons;
    gboolean has_cached = FALSE, found = FALSE;
    g_autofree gchar *reason = NULL;

    if (ls_component_get_pkgname (cpt) == NULL)
      continue;
    n_apps++;
    icons = as_component_get_icons (cpt);
    for (guint j = 0; icons != NULL && j < icons->len && !found; j++) {
      AsIcon *icon = g_ptr_array_index (icons, j);
      AsIconKind kind = as_icon_get_kind (icon);
      g_autofree gchar *path = NULL;

      /* DEP-11 はアイコンのファイルを cached と remote (URL) の両方で載せる。
       * libappstream はファイルが見つからない cached を読み込み時に捨てるので、
       * remote だけが残っていれば「ファイルがない」ことになる */
      if (kind == AS_ICON_KIND_REMOTE) {
        has_cached = TRUE;
        continue;
      }
      if (kind != AS_ICON_KIND_CACHED)
        continue;
      has_cached = TRUE;
      path = ls_swcatalog_resolve_icon (icon, reason == NULL ? &reason : NULL);
      found = path != NULL;
    }
    if (has_cached && !found && reason == NULL)
      reason = g_strdup ("cached アイコンがない (libappstream がファイルを見つけられなかった)");
    if (!has_cached)
      continue;
    n_cached++;
    if (!found) {
      if (n_missing < 5)
        g_debug ("swcatalog: icon missing for %s: %s", as_component_get_id (cpt),
                 reason ? reason : "?");
      n_missing++;
    }
  }
  g_debug ("swcatalog: %u apps, %u with cached icons, %u missing", n_apps, n_cached, n_missing);
  *with_cached = n_cached;
  *missing = n_missing;
}
