/* ls-media-catalog: スクリーンショットの URL を、配布元の最新 DEP-11 カタログから引き直す
 *
 * 取得先:   <base>/<suite>/<component>/Components-<arch>.yml.gz
 *           base は既定で https://appstream.debian.org/data (環境変数 LS_MEDIA_CATALOG_URL で上書き)
 * キャッシュ: $XDG_CACHE_HOME/lxde-software/catalogs/<suite>-<component>-<arch>.yml.gz
 *           MAX_AGE 以内ならそのまま使い、古ければ If-Modified-Since 付きで取り直す。
 *           ネットワークに失敗したら古いキャッシュでも使う。
 * 解析:     ワーカースレッドで AsMetadata に読ませ、ID → スクリーンショットの表だけを残す。
 */
#include "ls-media-catalog.h"
#include "ls-net.h"

#include <utime.h>
#include <glib/gstdio.h>
#include <string.h>

#define DEFAULT_BASE_URL "https://appstream.debian.org/data"
#define MAX_AGE          (7 * G_TIME_SPAN_DAY)

typedef enum {
  ENTRY_IDLE,
  ENTRY_LOADING,
  ENTRY_READY,
  ENTRY_FAILED,
} EntryState;

typedef struct {
  gchar      *url;
  gchar      *cache_path;
  EntryState  state;
  GHashTable *shots;     /* コンポーネント ID → GPtrArray (AsScreenshot) */
  GPtrArray  *waiters;   /* 読み込み完了を待つ GTask */
} CatalogEntry;

struct _LsMediaCatalog {
  GObject     parent_instance;
  GHashTable *entries;   /* "<suite>-<component>-<arch>" → CatalogEntry */
  gchar      *arch;
};

G_DEFINE_TYPE (LsMediaCatalog, ls_media_catalog, G_TYPE_OBJECT)

static void
catalog_entry_free (CatalogEntry *entry)
{
  g_free (entry->url);
  g_free (entry->cache_path);
  g_clear_pointer (&entry->shots, g_hash_table_unref);
  g_clear_pointer (&entry->waiters, g_ptr_array_unref);
  g_free (entry);
}

static void
ls_media_catalog_finalize (GObject *object)
{
  LsMediaCatalog *self = LS_MEDIA_CATALOG (object);

  g_hash_table_unref (self->entries);
  g_free (self->arch);
  G_OBJECT_CLASS (ls_media_catalog_parent_class)->finalize (object);
}

static void
ls_media_catalog_class_init (LsMediaCatalogClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = ls_media_catalog_finalize;
}

static gchar *
detect_arch (void)
{
  g_autofree gchar *out = NULL;

  if (g_spawn_command_line_sync ("dpkg --print-architecture", &out, NULL, NULL, NULL) &&
      out != NULL && g_strstrip (out)[0] != '\0')
    return g_steal_pointer (&out);
  return g_strdup ("amd64");
}

static void
ls_media_catalog_init (LsMediaCatalog *self)
{
  self->entries = g_hash_table_new_full (g_str_hash, g_str_equal, g_free,
                                         (GDestroyNotify) catalog_entry_free);
  self->arch = detect_arch ();
}

LsMediaCatalog *
ls_media_catalog_get_default (void)
{
  static LsMediaCatalog *instance = NULL;

  if (instance == NULL)
    instance = g_object_new (LS_TYPE_MEDIA_CATALOG, NULL);
  return instance;
}

/* origin "debian-<suite>-<component>" を分解する (suite は "trixie-backports" のように - を含みうる) */
static gboolean
parse_origin (const gchar *origin, gchar **suite, gchar **component)
{
  const gchar *rest, *dash;

  if (origin == NULL || !g_str_has_prefix (origin, "debian-"))
    return FALSE;
  rest = origin + strlen ("debian-");
  dash = strrchr (rest, '-');
  if (dash == NULL || dash == rest || dash[1] == '\0')
    return FALSE;
  *suite = g_strndup (rest, dash - rest);
  *component = g_strdup (dash + 1);
  return TRUE;
}

gboolean
ls_media_catalog_is_applicable (AsComponent *cpt)
{
  g_autofree gchar *suite = NULL;
  g_autofree gchar *component = NULL;

  return parse_origin (as_component_get_origin (cpt), &suite, &component);
}

/* ------------------------------------------------------------------------ */
/* 解析 (ワーカースレッド)                                                  */
/* ------------------------------------------------------------------------ */

static GBytes *
gunzip_bytes (GBytes *compressed, GCancellable *cancellable, GError **error)
{
  g_autoptr(GInputStream) mem = g_memory_input_stream_new_from_bytes (compressed);
  g_autoptr(GConverter) zlib = G_CONVERTER (g_zlib_decompressor_new (G_ZLIB_COMPRESSOR_FORMAT_GZIP));
  g_autoptr(GInputStream) in = g_converter_input_stream_new (mem, zlib);
  g_autoptr(GOutputStream) out = g_memory_output_stream_new_resizable ();

  if (g_output_stream_splice (out, in,
                              G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET,
                              cancellable, error) < 0)
    return NULL;
  return g_memory_output_stream_steal_as_bytes (G_MEMORY_OUTPUT_STREAM (out));
}

static void
parse_thread (GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable)
{
  GBytes *compressed = task_data;
  g_autoptr(GBytes) yaml = NULL;
  g_autoptr(AsMetadata) metadata = as_metadata_new ();
  AsComponentBox *box;
  const gchar *media_base;
  GHashTable *shots;
  GError *error = NULL;
  gint64 start = g_get_monotonic_time ();

  yaml = gunzip_bytes (compressed, cancellable, &error);
  if (yaml == NULL) {
    g_task_return_error (task, error);
    return;
  }

  as_metadata_set_format_style (metadata, AS_FORMAT_STYLE_CATALOG);
  if (!as_metadata_parse_bytes (metadata, yaml, AS_FORMAT_KIND_YAML, &error)) {
    g_task_return_error (task, error);
    return;
  }

  media_base = as_metadata_get_media_baseurl (metadata);
  box = as_metadata_get_components (metadata);
  shots = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_ptr_array_unref);

  for (guint i = 0; i < as_component_box_len (box); i++) {
    AsComponent *cpt = as_component_box_index (box, i);
    GPtrArray *list = as_component_get_screenshots_all (cpt);
    GPtrArray *copy;

    if (list == NULL || list->len == 0 || as_component_get_id (cpt) == NULL)
      continue;

    copy = g_ptr_array_new_with_free_func (g_object_unref);
    for (guint j = 0; j < list->len; j++) {
      AsScreenshot *scr = g_ptr_array_index (list, j);
      GPtrArray *images = as_screenshot_get_images_all (scr);

      /* MediaBaseUrl が反映されていない相対 URL は、絶対 URL にする */
      for (guint k = 0; media_base != NULL && images != NULL && k < images->len; k++) {
        AsImage *img = g_ptr_array_index (images, k);
        const gchar *url = as_image_get_url (img);
        if (url != NULL && strstr (url, "://") == NULL) {
          g_autofree gchar *abs = g_strdup_printf ("%s/%s", media_base, url);
          as_image_set_url (img, abs);
        }
      }
      g_ptr_array_add (copy, g_object_ref (scr));
    }
    g_hash_table_replace (shots, g_strdup (as_component_get_id (cpt)), copy);
  }

  g_debug ("media-catalog: parsed %u components (%u with screenshots) in %.2f s",
           as_component_box_len (box), g_hash_table_size (shots),
           (g_get_monotonic_time () - start) / (gdouble) G_USEC_PER_SEC);
  g_task_return_pointer (task, shots, (GDestroyNotify) g_hash_table_unref);
}

/* ------------------------------------------------------------------------ */
/* 読み込みの完了と待ち手への通知                                           */
/* ------------------------------------------------------------------------ */

static GPtrArray *
entry_lookup (CatalogEntry *entry, const gchar *id)
{
  GPtrArray *list;

  if (entry->state != ENTRY_READY || entry->shots == NULL || id == NULL)
    return NULL;
  list = g_hash_table_lookup (entry->shots, id);
  return list != NULL ? g_ptr_array_ref (list) : NULL;
}

static void
entry_finish (CatalogEntry *entry, GHashTable *shots)
{
  g_autoptr(GPtrArray) waiters = g_steal_pointer (&entry->waiters);

  entry->waiters = g_ptr_array_new_with_free_func (g_object_unref);
  entry->shots = shots;
  entry->state = shots != NULL ? ENTRY_READY : ENTRY_FAILED;

  for (guint i = 0; i < waiters->len; i++) {
    GTask *task = g_ptr_array_index (waiters, i);
    g_task_return_pointer (task, entry_lookup (entry, g_task_get_task_data (task)),
                           (GDestroyNotify) g_ptr_array_unref);
  }
}

static void
parse_done_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  CatalogEntry *entry = user_data;
  g_autoptr(GError) error = NULL;
  GHashTable *shots = g_task_propagate_pointer (G_TASK (res), &error);

  if (shots == NULL)
    g_warning ("media-catalog: %s を解析できませんでした: %s", entry->url, error->message);
  entry_finish (entry, shots);
}

static void
start_parse (CatalogEntry *entry, GBytes *compressed)
{
  GTask *task = g_task_new (NULL, NULL, parse_done_cb, entry);

  g_task_set_task_data (task, g_bytes_ref (compressed), (GDestroyNotify) g_bytes_unref);
  g_task_run_in_thread (task, parse_thread);
  g_object_unref (task);
}

/* キャッシュを解析する。読めなければ失敗として待ち手に返す */
static void
parse_cache_or_fail (CatalogEntry *entry)
{
  gchar *data = NULL;
  gsize len = 0;

  if (g_file_get_contents (entry->cache_path, &data, &len, NULL)) {
    g_autoptr(GBytes) bytes = g_bytes_new_take (data, len);
    start_parse (entry, bytes);
  } else {
    entry_finish (entry, NULL);
  }
}

/* ------------------------------------------------------------------------ */
/* ダウンロード                                                             */
/* ------------------------------------------------------------------------ */

static void
download_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  CatalogEntry *entry = user_data;
  SoupMessage *msg = soup_session_get_async_result_message (SOUP_SESSION (source), res);  /* transfer none */
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = soup_session_send_and_read_finish (SOUP_SESSION (source), res, &error);
  guint status = msg != NULL ? soup_message_get_status (msg) : 0;

  if (bytes != NULL && status == SOUP_STATUS_OK) {
    g_autofree gchar *dir = g_path_get_dirname (entry->cache_path);
    g_autoptr(GError) write_error = NULL;

    g_debug ("media-catalog: downloaded %s (%" G_GSIZE_FORMAT " bytes)", entry->url,
             g_bytes_get_size (bytes));
    if (g_mkdir_with_parents (dir, 0755) != 0 ||
        !g_file_set_contents (entry->cache_path, g_bytes_get_data (bytes, NULL),
                              g_bytes_get_size (bytes), &write_error))
      g_warning ("media-catalog: キャッシュに保存できませんでした: %s",
                 write_error ? write_error->message : entry->cache_path);
    start_parse (entry, bytes);
  } else if (bytes != NULL && status == SOUP_STATUS_NOT_MODIFIED) {
    /* 更新なし: キャッシュの日付だけ新しくして使う */
    g_debug ("media-catalog: not modified %s", entry->url);
    g_utime (entry->cache_path, NULL);
    parse_cache_or_fail (entry);
  } else {
    g_warning ("media-catalog: %s を取得できませんでした: %s", entry->url,
               error ? error->message : soup_status_get_phrase (status));
    parse_cache_or_fail (entry);   /* 古いキャッシュがあればそれを使う */
  }
}

static void
start_load (CatalogEntry *entry)
{
  g_autoptr(GFile) file = g_file_new_for_path (entry->cache_path);
  g_autoptr(GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_TIME_MODIFIED,
                                                 G_FILE_QUERY_INFO_NONE, NULL, NULL);
  g_autoptr(GDateTime) mtime = info ? g_file_info_get_modification_date_time (info) : NULL;
  g_autoptr(GDateTime) now = g_date_time_new_now_utc ();
  SoupMessage *msg;

  entry->state = ENTRY_LOADING;

  if (mtime != NULL && g_date_time_difference (now, mtime) < MAX_AGE) {
    g_debug ("media-catalog: using cache %s", entry->cache_path);
    parse_cache_or_fail (entry);
    return;
  }

  msg = soup_message_new (SOUP_METHOD_GET, entry->url);
  if (msg == NULL) {
    g_warning ("media-catalog: 不正な URL です: %s", entry->url);
    entry_finish (entry, NULL);
    return;
  }
  if (mtime != NULL) {
    g_autofree gchar *since = soup_date_time_to_string (mtime, SOUP_DATE_HTTP);
    soup_message_headers_append (soup_message_get_request_headers (msg), "If-Modified-Since", since);
  }
  g_debug ("media-catalog: downloading %s", entry->url);
  /* 送信中はセッションが msg を保持し、download_cb では
   * soup_session_get_async_result_message() (transfer none) で参照する */
  soup_session_send_and_read_async (ls_net_get_session (), msg, G_PRIORITY_LOW, NULL,
                                    download_cb, entry);
  g_object_unref (msg);
}

/* ------------------------------------------------------------------------ */
/* 公開 API                                                                 */
/* ------------------------------------------------------------------------ */

static CatalogEntry *
get_entry (LsMediaCatalog *self, const gchar *suite, const gchar *component)
{
  g_autofree gchar *key = g_strdup_printf ("%s-%s-%s", suite, component, self->arch);
  CatalogEntry *entry = g_hash_table_lookup (self->entries, key);
  const gchar *base;
  g_autofree gchar *file = NULL;

  if (entry != NULL)
    return entry;

  base = g_getenv ("LS_MEDIA_CATALOG_URL");
  if (base == NULL || base[0] == '\0')
    base = DEFAULT_BASE_URL;

  entry = g_new0 (CatalogEntry, 1);
  entry->url = g_strdup_printf ("%s/%s/%s/Components-%s.yml.gz", base, suite, component, self->arch);
  file = g_strdup_printf ("%s.yml.gz", key);
  entry->cache_path = g_build_filename (g_get_user_cache_dir (), "lxde-software", "catalogs", file, NULL);
  entry->waiters = g_ptr_array_new_with_free_func (g_object_unref);
  g_hash_table_insert (self->entries, g_steal_pointer (&key), entry);
  return entry;
}

void
ls_media_catalog_lookup_async (LsMediaCatalog      *self,
                               AsComponent         *cpt,
                               GCancellable        *cancellable,
                               GAsyncReadyCallback  callback,
                               gpointer             user_data)
{
  g_autoptr(GTask) task = g_task_new (self, cancellable, callback, user_data);
  g_autofree gchar *suite = NULL;
  g_autofree gchar *component = NULL;
  CatalogEntry *entry;

  g_task_set_task_data (task, g_strdup (as_component_get_id (cpt)), g_free);

  if (!parse_origin (as_component_get_origin (cpt), &suite, &component)) {
    g_task_return_pointer (task, NULL, NULL);
    return;
  }

  entry = get_entry (self, suite, component);
  switch (entry->state) {
  case ENTRY_READY:
  case ENTRY_FAILED:
    g_task_return_pointer (task, entry_lookup (entry, as_component_get_id (cpt)),
                           (GDestroyNotify) g_ptr_array_unref);
    break;
  case ENTRY_IDLE:
    g_ptr_array_add (entry->waiters, g_object_ref (task));
    start_load (entry);
    break;
  case ENTRY_LOADING:
  default:
    g_ptr_array_add (entry->waiters, g_object_ref (task));
    break;
  }
}

GPtrArray *
ls_media_catalog_lookup_finish (LsMediaCatalog *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
