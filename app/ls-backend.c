/* ls-backend: PackageKit (packagekit-glib2) のラッパー
 *
 * resolve → install/remove の流れは gnome-software の
 * src/gnome-software/plugins/packagekit/gs-plugin-packagekit.c を参考にしている。
 * 権限昇格は PackageKit + polkit に任せる。
 */
#include "ls-backend.h"

struct _LsBackend {
  GObject     parent_instance;
  PkTask     *task;
  GHashTable *installed;   /* パッケージ名の集合 */
};

G_DEFINE_TYPE (LsBackend, ls_backend, G_TYPE_OBJECT)

static void
ls_backend_finalize (GObject *object)
{
  LsBackend *self = LS_BACKEND (object);

  g_clear_object (&self->task);
  g_clear_pointer (&self->installed, g_hash_table_unref);
  G_OBJECT_CLASS (ls_backend_parent_class)->finalize (object);
}

static void
ls_backend_class_init (LsBackendClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = ls_backend_finalize;
}

static void
ls_backend_init (LsBackend *self)
{
  self->task = pk_task_new ();
  /* 事前シミュレーション (確認ダイアログ用) は使わない */
  pk_task_set_simulate (self->task, FALSE);
  /* 必要なら polkit の認証ダイアログを出してよい */
  pk_client_set_interactive (PK_CLIENT (self->task), TRUE);
  self->installed = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

LsBackend *
ls_backend_new (void)
{
  return g_object_new (LS_TYPE_BACKEND, NULL);
}

/* ------------------------------------------------------------------------ */
/* 共通処理                                                                 */
/* ------------------------------------------------------------------------ */

typedef struct {
  gchar          *pkgname;
  LsProgressFunc  progress;
  gpointer        progress_data;
  gboolean        want_installed;   /* resolve で探す状態 */
} OpData;

static void
op_data_free (OpData *op)
{
  g_free (op->pkgname);
  g_free (op);
}

static OpData *
op_data_new (const gchar *pkgname, LsProgressFunc progress, gpointer progress_data)
{
  OpData *op = g_new0 (OpData, 1);

  op->pkgname = g_strdup (pkgname);
  op->progress = progress;
  op->progress_data = progress_data;
  return op;
}

static const gchar *
status_to_text (PkStatusEnum status)
{
  switch (status) {
  case PK_STATUS_ENUM_WAIT:
  case PK_STATUS_ENUM_WAITING_FOR_LOCK:
  case PK_STATUS_ENUM_WAITING_FOR_AUTH:
    return "待機中…";
  case PK_STATUS_ENUM_SETUP:
  case PK_STATUS_ENUM_RUNNING:
  case PK_STATUS_ENUM_QUERY:
  case PK_STATUS_ENUM_INFO:
  case PK_STATUS_ENUM_DEP_RESOLVE:
    return "準備中…";
  case PK_STATUS_ENUM_REFRESH_CACHE:
  case PK_STATUS_ENUM_LOADING_CACHE:
  case PK_STATUS_ENUM_DOWNLOAD_REPOSITORY:
  case PK_STATUS_ENUM_DOWNLOAD_PACKAGELIST:
    return "パッケージ情報を更新中…";
  case PK_STATUS_ENUM_DOWNLOAD:
    return "ダウンロード中…";
  case PK_STATUS_ENUM_INSTALL:
    return "インストール中…";
  case PK_STATUS_ENUM_REMOVE:
    return "削除中…";
  case PK_STATUS_ENUM_UPDATE:
    return "更新中…";
  case PK_STATUS_ENUM_CLEANUP:
  case PK_STATUS_ENUM_FINISHED:
    return "仕上げ中…";
  default:
    return NULL;
  }
}

static void
progress_cb (PkProgress *progress, PkProgressType type, gpointer user_data)
{
  OpData *op = user_data;
  gint percent = -1;
  PkStatusEnum status = PK_STATUS_ENUM_UNKNOWN;

  if (op == NULL || op->progress == NULL)
    return;
  if (type != PK_PROGRESS_TYPE_PERCENTAGE && type != PK_PROGRESS_TYPE_STATUS)
    return;

  g_object_get (progress, "percentage", &percent, "status", &status, NULL);
  /* PackageKit は不明な進捗を 101 で表す */
  if (percent < 0 || percent > 100)
    percent = -1;
  op->progress (percent, status_to_text (status), op->progress_data);
}

/* PkResults に含まれるトランザクションエラーを GError に変換 */
static PkResults *
check_results (PkResults *results, GError **error)
{
  PkError *pk_error;

  if (results == NULL)
    return NULL;
  pk_error = pk_results_get_error_code (results);
  if (pk_error != NULL) {
    g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s",
                 pk_error_get_details (pk_error));
    g_object_unref (pk_error);
    g_object_unref (results);
    return NULL;
  }
  return results;
}

static PkResults *
client_finish (GObject *source, GAsyncResult *res, GError **error)
{
  return check_results (pk_client_generic_finish (PK_CLIENT (source), res, error), error);
}

static PkResults *
task_finish (GObject *source, GAsyncResult *res, GError **error)
{
  return check_results (pk_task_generic_finish (PK_TASK (source), res, error), error);
}

/* PkPackage の配列から package-id の strv を作る */
static gchar **
package_ids_from_array (GPtrArray *packages)
{
  GStrvBuilder *builder = g_strv_builder_new ();
  gchar **ids;

  for (guint i = 0; i < packages->len; i++)
    g_strv_builder_add (builder, pk_package_get_id (g_ptr_array_index (packages, i)));
  ids = g_strv_builder_end (builder);
  g_strv_builder_unref (builder);
  return ids;
}

/* ------------------------------------------------------------------------ */
/* インストール済み一覧                                                     */
/* ------------------------------------------------------------------------ */

static void
get_packages_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  LsBackend *self = g_task_get_source_object (task);
  g_autoptr(PkResults) results = NULL;
  g_autoptr(GPtrArray) packages = NULL;
  GError *error = NULL;

  results = client_finish (source, res, &error);
  if (results == NULL) {
    g_task_return_error (task, error);
    return;
  }

  g_hash_table_remove_all (self->installed);
  packages = pk_results_get_package_array (results);
  for (guint i = 0; i < packages->len; i++) {
    PkPackage *pkg = g_ptr_array_index (packages, i);
    g_hash_table_add (self->installed, g_strdup (pk_package_get_name (pkg)));
  }
  g_task_return_boolean (task, TRUE);
}

void
ls_backend_refresh_installed_async (LsBackend           *self,
                                    GAsyncReadyCallback  callback,
                                    gpointer             user_data)
{
  GTask *task = g_task_new (self, NULL, callback, user_data);

  pk_client_get_packages_async (PK_CLIENT (self->task),
                                pk_bitfield_value (PK_FILTER_ENUM_INSTALLED),
                                NULL, NULL, NULL,
                                get_packages_cb, task);
}

gboolean
ls_backend_refresh_installed_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}

gboolean
ls_backend_is_installed (LsBackend *self, const gchar *pkgname)
{
  return pkgname != NULL && g_hash_table_contains (self->installed, pkgname);
}

/* ------------------------------------------------------------------------ */
/* インストール / 削除: resolve で package-id を求めてから実行する          */
/* ------------------------------------------------------------------------ */

static void
modify_done_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  LsBackend *self = g_task_get_source_object (task);
  OpData *op = g_task_get_task_data (task);
  g_autoptr(PkResults) results = NULL;
  GError *error = NULL;

  results = task_finish (source, res, &error);
  if (results == NULL) {
    g_task_return_error (task, error);
    return;
  }

  if (op->want_installed)   /* 削除した */
    g_hash_table_remove (self->installed, op->pkgname);
  else                      /* インストールした */
    g_hash_table_add (self->installed, g_strdup (op->pkgname));
  g_task_return_boolean (task, TRUE);
}

static void
resolve_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  GTask *task = G_TASK (user_data);
  LsBackend *self = g_task_get_source_object (task);
  OpData *op = g_task_get_task_data (task);
  g_autoptr(PkResults) results = NULL;
  g_autoptr(GPtrArray) packages = NULL;
  g_auto(GStrv) ids = NULL;
  GError *error = NULL;

  results = client_finish (source, res, &error);
  if (results == NULL) {
    g_task_return_error (task, error);
    g_object_unref (task);
    return;
  }

  packages = pk_results_get_package_array (results);
  if (packages->len == 0) {
    if (op->want_installed)
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                               "パッケージ %s はインストールされていません", op->pkgname);
    else if (ls_backend_is_installed (self, op->pkgname))
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_EXISTS,
                               "パッケージ %s は既にインストールされています", op->pkgname);
    else
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                               "パッケージ %s が見つかりません", op->pkgname);
    g_object_unref (task);
    return;
  }

  /* resolve は 1 つの名前に対して 1 件を想定 (NEWEST / ARCH フィルタ) */
  ids = g_new0 (gchar *, 2);
  ids[0] = g_strdup (pk_package_get_id (g_ptr_array_index (packages, 0)));

  if (op->want_installed)
    pk_task_remove_packages_async (self->task, ids,
                                   TRUE,    /* allow_deps: 依存するパッケージも削除 */
                                   FALSE,   /* autoremove */
                                   NULL, progress_cb, op,
                                   modify_done_cb, task);
  else
    pk_task_install_packages_async (self->task, ids,
                                    NULL, progress_cb, op,
                                    modify_done_cb, task);
}

static void
start_modify (LsBackend           *self,
              const gchar         *pkgname,
              gboolean             remove,
              LsProgressFunc       progress,
              gpointer             progress_data,
              GAsyncReadyCallback  callback,
              gpointer             user_data)
{
  GTask *task = g_task_new (self, NULL, callback, user_data);
  OpData *op = op_data_new (pkgname, progress, progress_data);
  const gchar *names[] = { pkgname, NULL };
  PkBitfield filters;

  op->want_installed = remove;
  g_task_set_task_data (task, op, (GDestroyNotify) op_data_free);

  if (remove)
    filters = pk_bitfield_from_enums (PK_FILTER_ENUM_INSTALLED, PK_FILTER_ENUM_ARCH, -1);
  else
    filters = pk_bitfield_from_enums (PK_FILTER_ENUM_NOT_INSTALLED, PK_FILTER_ENUM_NEWEST,
                                      PK_FILTER_ENUM_ARCH, -1);

  pk_client_resolve_async (PK_CLIENT (self->task), filters, (gchar **) names,
                           NULL, progress_cb, op, resolve_cb, task);
}

void
ls_backend_install_async (LsBackend *self, const gchar *pkgname,
                          LsProgressFunc progress, gpointer progress_data,
                          GAsyncReadyCallback callback, gpointer user_data)
{
  start_modify (self, pkgname, FALSE, progress, progress_data, callback, user_data);
}

gboolean
ls_backend_install_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}

void
ls_backend_remove_async (LsBackend *self, const gchar *pkgname,
                         LsProgressFunc progress, gpointer progress_data,
                         GAsyncReadyCallback callback, gpointer user_data)
{
  start_modify (self, pkgname, TRUE, progress, progress_data, callback, user_data);
}

gboolean
ls_backend_remove_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}

/* ------------------------------------------------------------------------ */
/* 更新                                                                     */
/* ------------------------------------------------------------------------ */

static void
refresh_cache_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  g_autoptr(PkResults) results = NULL;
  GError *error = NULL;

  results = client_finish (source, res, &error);
  if (results == NULL)
    g_task_return_error (task, error);
  else
    g_task_return_boolean (task, TRUE);
}

static void
start_refresh_cache (GTask *task)
{
  LsBackend *self = g_task_get_source_object (task);
  OpData *op = g_task_get_task_data (task);

  pk_client_refresh_cache_async (PK_CLIENT (self->task), FALSE,
                                 NULL, progress_cb, op,
                                 refresh_cache_cb, task);
}

/* packagekitd は起動時に読んだ apt の設定を使い続ける。lxde-software の deb を入れる途中で
 * (dpkg のフックから) 起動した packagekitd は、後から入った apt-config-icons の設定
 * (/etc/apt/apt.conf.d/60icons) を知らず、キャッシュを更新してもアイコンを取得しない。
 * そこで更新の前に終了を依頼し (SuggestDaemonQuit)、終わるのを待ってから更新する。
 * 次の呼び出しで、設定を読み直した packagekitd が起動する。
 * 直前の処理 (起動時のインストール済み一覧の取得など) が残っていると、依頼は後回しにされて
 * 終了まで 10 秒ほどかかる。1 秒ごとに依頼し直すと数秒で終わる。 */
#define DAEMON_QUIT_TIMEOUT 20

typedef struct {
  GTask     *task;
  PkControl *control;
  guint      watch_id;
  guint      timeout_id;
  guint      retry_id;
} RestartData;

static void
restart_finish (RestartData *rd)
{
  GTask *task = rd->task;

  if (rd->watch_id != 0)
    g_bus_unwatch_name (rd->watch_id);
  if (rd->timeout_id != 0)
    g_source_remove (rd->timeout_id);
  if (rd->retry_id != 0)
    g_source_remove (rd->retry_id);
  g_object_unref (rd->control);
  g_free (rd);
  start_refresh_cache (task);
}

static void
daemon_vanished_cb (GDBusConnection *connection, const gchar *name, gpointer user_data)
{
  g_debug ("packagekit: daemon is not running, refreshing with a fresh daemon");
  restart_finish (user_data);
}

static gboolean
daemon_quit_timeout_cb (gpointer user_data)
{
  RestartData *rd = user_data;

  g_debug ("packagekit: daemon did not quit within %d s, refreshing anyway", DAEMON_QUIT_TIMEOUT);
  rd->timeout_id = 0;
  restart_finish (rd);
  return G_SOURCE_REMOVE;
}

static void
retry_quit_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  pk_control_suggest_daemon_quit_finish (PK_CONTROL (source), res, NULL);
}

static gboolean
retry_quit_tick_cb (gpointer user_data)
{
  RestartData *rd = user_data;

  pk_control_suggest_daemon_quit_async (rd->control, NULL, retry_quit_cb, NULL);
  return G_SOURCE_CONTINUE;
}

static void
suggest_quit_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  RestartData *rd = user_data;
  g_autoptr(GError) error = NULL;

  if (!pk_control_suggest_daemon_quit_finish (PK_CONTROL (source), res, &error)) {
    g_debug ("packagekit: SuggestDaemonQuit failed: %s", error->message);
    restart_finish (rd);
    return;
  }
  rd->timeout_id = g_timeout_add_seconds (DAEMON_QUIT_TIMEOUT, daemon_quit_timeout_cb, rd);
  rd->retry_id = g_timeout_add_seconds (1, retry_quit_tick_cb, rd);
  rd->watch_id = g_bus_watch_name (G_BUS_TYPE_SYSTEM, "org.freedesktop.PackageKit",
                                   G_BUS_NAME_WATCHER_FLAGS_NONE,
                                   NULL, daemon_vanished_cb, rd, NULL);
}

void
ls_backend_refresh_cache_async (LsBackend *self,
                                LsProgressFunc progress, gpointer progress_data,
                                GAsyncReadyCallback callback, gpointer user_data)
{
  GTask *task = g_task_new (self, NULL, callback, user_data);
  OpData *op = op_data_new (NULL, progress, progress_data);
  RestartData *rd = g_new0 (RestartData, 1);

  g_task_set_task_data (task, op, (GDestroyNotify) op_data_free);
  rd->task = task;
  rd->control = pk_control_new ();
  pk_control_suggest_daemon_quit_async (rd->control, NULL, suggest_quit_cb, rd);
}

gboolean
ls_backend_refresh_cache_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}

static void
get_updates_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  g_autoptr(PkResults) results = NULL;
  GError *error = NULL;

  results = client_finish (source, res, &error);
  if (results == NULL) {
    g_task_return_error (task, error);
    return;
  }
  g_task_return_pointer (task, pk_results_get_package_array (results),
                         (GDestroyNotify) g_ptr_array_unref);
}

void
ls_backend_get_updates_async (LsBackend *self, GAsyncReadyCallback callback, gpointer user_data)
{
  GTask *task = g_task_new (self, NULL, callback, user_data);

  pk_client_get_updates_async (PK_CLIENT (self->task),
                               pk_bitfield_value (PK_FILTER_ENUM_NONE),
                               NULL, NULL, NULL,
                               get_updates_cb, task);
}

GPtrArray *
ls_backend_get_updates_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

static void
update_done_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  g_autoptr(PkResults) results = NULL;
  GError *error = NULL;

  results = task_finish (source, res, &error);
  if (results == NULL)
    g_task_return_error (task, error);
  else
    g_task_return_boolean (task, TRUE);
}

void
ls_backend_update_async (LsBackend *self, GPtrArray *packages,
                         LsProgressFunc progress, gpointer progress_data,
                         GAsyncReadyCallback callback, gpointer user_data)
{
  GTask *task = g_task_new (self, NULL, callback, user_data);
  OpData *op = op_data_new (NULL, progress, progress_data);
  g_auto(GStrv) ids = package_ids_from_array (packages);

  g_task_set_task_data (task, op, (GDestroyNotify) op_data_free);
  pk_task_update_packages_async (self->task, ids,
                                 NULL, progress_cb, op,
                                 update_done_cb, task);
}

gboolean
ls_backend_update_finish (LsBackend *self, GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
