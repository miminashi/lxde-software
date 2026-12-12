/* ls-catalog: AppStream カタログ (AsPool) のラッパー
 *
 * gnome-software は AppStream XML を独自に libxmlb の silo へ変換しているが
 * (src/gnome-software/plugins/core/gs-plugin-appstream.c)、ここでは
 * libappstream の AsPool のキャッシュと検索をそのまま使う。
 */
#include "ls-catalog.h"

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
 * 重複 (同じ ID) を除いて取り出し、名前順に並べる */
static GPtrArray *
filter_box (AsComponentBox *box)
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
  g_ptr_array_sort (out, compare_by_name);
  return out;
}

GPtrArray *
ls_catalog_search (LsCatalog *self, const gchar *text)
{
  g_autoptr(AsComponentBox) box = as_pool_search (self->pool, text);

  return filter_box (box);
}

GPtrArray *
ls_catalog_by_category (LsCatalog *self, const gchar *category)
{
  const gchar *cats[] = { category, NULL };
  g_autoptr(AsComponentBox) box =
    as_pool_get_components_by_categories (self->pool, (gchar **) cats);

  return filter_box (box);
}

GPtrArray *
ls_catalog_all_apps (LsCatalog *self)
{
  g_autoptr(AsComponentBox) box =
    as_pool_get_components_by_kind (self->pool, AS_COMPONENT_KIND_DESKTOP_APP);

  return filter_box (box);
}
