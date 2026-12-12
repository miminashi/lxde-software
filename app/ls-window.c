/* ls-window: メインウィンドウ
 *
 * ページ構成 (main_stack):
 *   loading    起動時のカタログ読み込み中 (足りなければ PackageKit で取得する)
 *   explore    探す (カテゴリ一覧 / アプリ一覧 = explore_stack)
 *   installed  インストール済み
 *   updates    更新
 *   details    アプリ詳細 (タブには出さない)
 */
#include "ls-window.h"
#include "ls-app-row.h"
#include "ls-backend.h"
#include "ls-catalog.h"
#include "ls-details.h"
#include "ls-swcatalog.h"

typedef enum {
  OP_NONE,
  OP_INSTALL,
  OP_REMOVE,
  OP_REFRESH_CACHE,
  OP_UPDATE,
} LsOperation;

struct _LsWindow {
  GtkApplicationWindow  parent_instance;

  LsCatalog   *catalog;
  LsBackend   *backend;
  guint        startup_pending;
  gboolean     catalog_loaded;
  gboolean     bootstrapping;   /* 起動時にカタログを取得中 */

  /* 実行中の操作 (同時に 1 つだけ) */
  LsOperation  op;
  AsComponent *op_cpt;

  /* 探すページの一覧の内容 (再描画用) */
  gchar       *list_category;   /* カテゴリ表示中ならその ID */
  gchar       *list_search;     /* 検索結果表示中ならその文字列 */

  gchar       *details_return_page;
  GPtrArray   *updates;         /* PkPackage */

  GtkWidget   *back_button;
  GtkWidget   *search_entry;
  GtkWidget   *info_bar;
  GtkWidget   *info_label;
  GtkWidget   *main_stack;
  GtkWidget   *loading_label;
  GtkWidget   *loading_progress;

  GtkWidget   *explore_stack;
  GtkWidget   *list_title;
  GtkWidget   *app_list;
  GtkWidget   *empty_label;

  GtkWidget   *installed_title;
  GtkWidget   *installed_list;

  GtkWidget   *updates_status;
  GtkWidget   *updates_progress;
  GtkWidget   *check_button;
  GtkWidget   *update_all_button;
  GtkWidget   *updates_list;

  GtkWidget   *details;
};

G_DEFINE_TYPE (LsWindow, ls_window, GTK_TYPE_APPLICATION_WINDOW)

static const struct {
  const gchar *id;      /* freedesktop のメインカテゴリ */
  const gchar *label;
  const gchar *icon;
} categories[] = {
  { "AudioVideo",  "オーディオ・ビデオ", "applications-multimedia" },
  { "Development", "開発",               "applications-development" },
  { "Education",   "教育",               "applications-science" },
  { "Game",        "ゲーム",             "applications-games" },
  { "Graphics",    "グラフィックス",     "applications-graphics" },
  { "Network",     "インターネット",     "applications-internet" },
  { "Office",      "オフィス",           "applications-office" },
  { "Science",     "科学",               "applications-science" },
  { "System",      "システム",           "applications-system" },
  { "Utility",     "ユーティリティ",     "applications-utilities" },
};

static void refresh_lists (LsWindow *self);
static void load_updates (LsWindow *self);

/* ------------------------------------------------------------------------ */
/* 共通                                                                     */
/* ------------------------------------------------------------------------ */

static void
show_error (LsWindow *self, const gchar *what, const GError *error)
{
  g_autofree gchar *msg = g_strdup_printf ("%s: %s", what, error ? error->message : "不明なエラー");

  g_warning ("%s", msg);
  gtk_label_set_text (GTK_LABEL (self->info_label), msg);
  gtk_widget_show (self->info_bar);
}

static void
info_bar_response_cb (GtkInfoBar *bar, gint response, LsWindow *self)
{
  gtk_widget_hide (GTK_WIDGET (bar));
}

static void
clear_list (GtkWidget *list)
{
  GList *children = gtk_container_get_children (GTK_CONTAINER (list));

  for (GList *l = children; l != NULL; l = l->next)
    gtk_widget_destroy (l->data);
  g_list_free (children);
}

static gboolean
cpt_is_installed (LsWindow *self, AsComponent *cpt)
{
  return ls_backend_is_installed (self->backend, ls_component_get_pkgname (cpt));
}

static void
fill_app_list (LsWindow *self, GtkWidget *list, GPtrArray *apps)
{
  clear_list (list);
  for (guint i = 0; i < apps->len; i++) {
    AsComponent *cpt = g_ptr_array_index (apps, i);
    gtk_container_add (GTK_CONTAINER (list), ls_app_row_new (cpt, cpt_is_installed (self, cpt)));
  }
}

static GtkWidget *
scrolled (GtkWidget *child)
{
  GtkWidget *sw = gtk_scrolled_window_new (NULL, NULL);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_container_add (GTK_CONTAINER (sw), child);
  gtk_widget_set_vexpand (sw, TRUE);
  return sw;
}

static GtkWidget *
title_label (void)
{
  GtkWidget *label = gtk_label_new (NULL);

  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_widget_set_margin_start (label, 12);
  gtk_widget_set_margin_top (label, 8);
  gtk_widget_set_margin_bottom (label, 4);
  return label;
}

static void
set_title_markup (GtkWidget *label, const gchar *text)
{
  g_autofree gchar *markup = g_markup_printf_escaped ("<span size='large' weight='bold'>%s</span>", text);

  gtk_label_set_markup (GTK_LABEL (label), markup);
  atk_object_set_name (gtk_widget_get_accessible (label), text);
}

/* ------------------------------------------------------------------------ */
/* ナビゲーション                                                           */
/* ------------------------------------------------------------------------ */

static void
update_back_button (LsWindow *self)
{
  const gchar *page = gtk_stack_get_visible_child_name (GTK_STACK (self->main_stack));
  const gchar *sub = gtk_stack_get_visible_child_name (GTK_STACK (self->explore_stack));
  gboolean visible = g_strcmp0 (page, "details") == 0 ||
                     (g_strcmp0 (page, "explore") == 0 && g_strcmp0 (sub, "list") == 0);

  gtk_widget_set_visible (self->back_button, visible);
}

static void
show_categories (LsWindow *self)
{
  g_clear_pointer (&self->list_category, g_free);
  g_clear_pointer (&self->list_search, g_free);
  gtk_stack_set_visible_child_name (GTK_STACK (self->explore_stack), "categories");
  update_back_button (self);
}

static void
back_clicked_cb (GtkButton *button, LsWindow *self)
{
  const gchar *page = gtk_stack_get_visible_child_name (GTK_STACK (self->main_stack));

  if (g_strcmp0 (page, "details") == 0) {
    gtk_stack_set_visible_child_name (GTK_STACK (self->main_stack),
                                      self->details_return_page ? self->details_return_page : "explore");
  } else {
    gtk_entry_set_text (GTK_ENTRY (self->search_entry), "");
    show_categories (self);
  }
  update_back_button (self);
}

static void
main_page_changed_cb (GtkStack *stack, GParamSpec *pspec, LsWindow *self)
{
  const gchar *page = gtk_stack_get_visible_child_name (stack);

  update_back_button (self);
  /* 更新ページを初めて開いたときに一覧を取得する */
  if (g_strcmp0 (page, "updates") == 0 && self->updates == NULL && self->op == OP_NONE)
    load_updates (self);
}

/* ------------------------------------------------------------------------ */
/* 探す: カテゴリ・検索                                                     */
/* ------------------------------------------------------------------------ */

static void
show_app_list (LsWindow *self, const gchar *title, GPtrArray *apps)
{
  set_title_markup (self->list_title, title);
  fill_app_list (self, self->app_list, apps);
  gtk_widget_set_visible (self->empty_label, apps->len == 0);
  gtk_stack_set_visible_child_name (GTK_STACK (self->explore_stack), "list");
  gtk_stack_set_visible_child_name (GTK_STACK (self->main_stack), "explore");
  update_back_button (self);
}

static void
show_category (LsWindow *self, const gchar *id)
{
  g_autoptr(GPtrArray) apps = ls_catalog_by_category (self->catalog, id);
  const gchar *label = id;

  for (guint i = 0; i < G_N_ELEMENTS (categories); i++)
    if (g_strcmp0 (categories[i].id, id) == 0)
      label = categories[i].label;

  g_free (self->list_category);
  self->list_category = g_strdup (id);
  g_clear_pointer (&self->list_search, g_free);
  show_app_list (self, label, apps);
}

static void
show_search (LsWindow *self, const gchar *text)
{
  g_autoptr(GPtrArray) apps = ls_catalog_search (self->catalog, text);
  g_autofree gchar *title = g_strdup_printf ("「%s」の検索結果 (%u 件)", text, apps->len);

  g_free (self->list_search);
  self->list_search = g_strdup (text);
  g_clear_pointer (&self->list_category, g_free);
  show_app_list (self, title, apps);
}

static void
category_clicked_cb (GtkButton *button, LsWindow *self)
{
  show_category (self, g_object_get_data (G_OBJECT (button), "ls-category"));
}

static void
search_changed_cb (GtkSearchEntry *entry, LsWindow *self)
{
  g_autofree gchar *text = g_strstrip (g_strdup (gtk_entry_get_text (GTK_ENTRY (entry))));

  if (!self->catalog_loaded)
    return;
  if (text[0] == '\0') {
    if (self->list_search != NULL)
      show_categories (self);
    return;
  }
  show_search (self, text);
}

/* ------------------------------------------------------------------------ */
/* 詳細ページとインストール / 削除                                          */
/* ------------------------------------------------------------------------ */

static void
sync_details_state (LsWindow *self)
{
  LsDetails *details = LS_DETAILS (self->details);
  AsComponent *cpt = ls_details_get_component (details);
  gboolean busy_here;

  if (cpt == NULL)
    return;
  busy_here = (self->op == OP_INSTALL || self->op == OP_REMOVE) && self->op_cpt == cpt;
  if (busy_here) {
    ls_details_set_state (details, LS_DETAILS_STATE_BUSY);
    return;
  }
  ls_details_set_state (details, cpt_is_installed (self, cpt) ? LS_DETAILS_STATE_INSTALLED
                                                              : LS_DETAILS_STATE_AVAILABLE);
  /* 別の操作の実行中はボタンを押せないようにする */
  if (self->op != OP_NONE)
    gtk_widget_set_sensitive (GTK_WIDGET (details), FALSE);
  else
    gtk_widget_set_sensitive (GTK_WIDGET (details), TRUE);
}

static void
show_details (LsWindow *self, AsComponent *cpt)
{
  const gchar *page = gtk_stack_get_visible_child_name (GTK_STACK (self->main_stack));

  if (g_strcmp0 (page, "details") != 0) {
    g_free (self->details_return_page);
    self->details_return_page = g_strdup (page);
  }
  ls_details_set_component (LS_DETAILS (self->details), cpt);
  gtk_widget_set_sensitive (self->details, TRUE);
  sync_details_state (self);
  gtk_stack_set_visible_child_name (GTK_STACK (self->main_stack), "details");
  update_back_button (self);
}

static void
row_activated_cb (GtkListBox *list, GtkListBoxRow *row, LsWindow *self)
{
  AsComponent *cpt = ls_app_row_get_component (row);

  if (cpt != NULL)
    show_details (self, cpt);
}

static void
op_progress_cb (gint percent, const gchar *status, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);

  if (self->op == OP_INSTALL || self->op == OP_REMOVE) {
    if (ls_details_get_component (LS_DETAILS (self->details)) == self->op_cpt)
      ls_details_set_progress (LS_DETAILS (self->details), percent, status);
  } else if (self->op == OP_REFRESH_CACHE && self->bootstrapping) {
    if (percent >= 0)
      gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->loading_progress), percent / 100.0);
    else
      gtk_progress_bar_pulse (GTK_PROGRESS_BAR (self->loading_progress));
    if (status != NULL)
      gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->loading_progress), status);
  } else if (self->op == OP_REFRESH_CACHE || self->op == OP_UPDATE) {
    if (percent >= 0)
      gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->updates_progress), percent / 100.0);
    else
      gtk_progress_bar_pulse (GTK_PROGRESS_BAR (self->updates_progress));
    if (status != NULL)
      gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->updates_progress), status);
  }
}

static void
end_operation (LsWindow *self)
{
  self->op = OP_NONE;
  g_clear_object (&self->op_cpt);
  gtk_widget_set_sensitive (self->check_button, TRUE);
  gtk_widget_set_sensitive (self->update_all_button, self->updates != NULL && self->updates->len > 0);
  gtk_widget_hide (self->updates_progress);
}

static void
modify_done_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;
  gboolean ok;
  LsOperation op = self->op;

  if (op == OP_INSTALL)
    ok = ls_backend_install_finish (LS_BACKEND (source), res, &error);
  else
    ok = ls_backend_remove_finish (LS_BACKEND (source), res, &error);

  if (!ok)
    show_error (self, op == OP_INSTALL ? "インストールに失敗しました" : "削除に失敗しました", error);

  end_operation (self);
  sync_details_state (self);
  refresh_lists (self);
  g_object_unref (self);
}

static void
details_action_cb (LsDetails *details, LsWindow *self)
{
  AsComponent *cpt = ls_details_get_component (details);
  const gchar *pkgname = ls_component_get_pkgname (cpt);

  if (self->op != OP_NONE || pkgname == NULL)
    return;

  self->op_cpt = g_object_ref (cpt);
  gtk_widget_set_sensitive (self->check_button, FALSE);
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  if (ls_details_get_state (details) == LS_DETAILS_STATE_INSTALLED) {
    self->op = OP_REMOVE;
    sync_details_state (self);
    ls_backend_remove_async (self->backend, pkgname, op_progress_cb, self,
                             modify_done_cb, g_object_ref (self));
  } else {
    self->op = OP_INSTALL;
    sync_details_state (self);
    ls_backend_install_async (self->backend, pkgname, op_progress_cb, self,
                              modify_done_cb, g_object_ref (self));
  }
}

/* ------------------------------------------------------------------------ */
/* インストール済み                                                         */
/* ------------------------------------------------------------------------ */

static void
refresh_installed_page (LsWindow *self)
{
  g_autoptr(GPtrArray) all = ls_catalog_all_apps (self->catalog);
  g_autoptr(GPtrArray) installed = g_ptr_array_new ();
  g_autofree gchar *title = NULL;

  for (guint i = 0; i < all->len; i++) {
    AsComponent *cpt = g_ptr_array_index (all, i);
    if (cpt_is_installed (self, cpt))
      g_ptr_array_add (installed, cpt);
  }
  title = g_strdup_printf ("インストール済みのアプリ (%u 件)", installed->len);
  set_title_markup (self->installed_title, title);
  fill_app_list (self, self->installed_list, installed);
}

/* カタログやインストール状態が変わったときに、各一覧を作り直す */
static void
refresh_lists (LsWindow *self)
{
  if (!self->catalog_loaded)
    return;
  refresh_installed_page (self);
  if (self->list_category != NULL) {
    g_autofree gchar *id = g_strdup (self->list_category);
    g_autoptr(GPtrArray) apps = ls_catalog_by_category (self->catalog, id);
    fill_app_list (self, self->app_list, apps);
  } else if (self->list_search != NULL) {
    g_autoptr(GPtrArray) apps = ls_catalog_search (self->catalog, self->list_search);
    fill_app_list (self, self->app_list, apps);
  }
}

/* ------------------------------------------------------------------------ */
/* 更新                                                                     */
/* ------------------------------------------------------------------------ */

static void
set_updates_status (LsWindow *self, const gchar *text)
{
  gtk_label_set_text (GTK_LABEL (self->updates_status), text);
  atk_object_set_name (gtk_widget_get_accessible (self->updates_status), text);
}

static void
fill_updates_list (LsWindow *self)
{
  g_autofree gchar *status = NULL;

  clear_list (self->updates_list);
  for (guint i = 0; self->updates != NULL && i < self->updates->len; i++) {
    PkPackage *pkg = g_ptr_array_index (self->updates, i);
    g_autofree gchar *text = g_strdup_printf ("%s  %s", pk_package_get_name (pkg),
                                              pk_package_get_version (pkg));
    GtkWidget *label = gtk_label_new (text);
    GtkWidget *row = gtk_list_box_row_new ();

    gtk_label_set_xalign (GTK_LABEL (label), 0.0);
    gtk_widget_set_margin_start (label, 12);
    gtk_widget_set_margin_top (label, 4);
    gtk_widget_set_margin_bottom (label, 4);
    gtk_container_add (GTK_CONTAINER (row), label);
    atk_object_set_name (gtk_widget_get_accessible (row), pk_package_get_name (pkg));
    gtk_widget_show_all (row);
    gtk_container_add (GTK_CONTAINER (self->updates_list), row);
  }

  if (self->updates == NULL || self->updates->len == 0)
    status = g_strdup ("利用可能な更新はありません");
  else
    status = g_strdup_printf ("%u 件の更新があります", self->updates->len);
  set_updates_status (self, status);
  gtk_widget_set_sensitive (self->update_all_button,
                            self->op == OP_NONE && self->updates != NULL && self->updates->len > 0);
}

static void
get_updates_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;
  GPtrArray *updates = ls_backend_get_updates_finish (LS_BACKEND (source), res, &error);

  end_operation (self);
  if (updates == NULL) {
    set_updates_status (self, "更新の確認に失敗しました");
    show_error (self, "更新の確認に失敗しました", error);
  } else {
    g_clear_pointer (&self->updates, g_ptr_array_unref);
    self->updates = updates;
    fill_updates_list (self);
  }
  sync_details_state (self);
  g_object_unref (self);
}

static void
load_updates (LsWindow *self)
{
  set_updates_status (self, "更新を確認中…");
  self->op = OP_REFRESH_CACHE;
  gtk_widget_set_sensitive (self->check_button, FALSE);
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  ls_backend_get_updates_async (self->backend, get_updates_cb, g_object_ref (self));
}

static void
refresh_cache_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_backend_refresh_cache_finish (LS_BACKEND (source), res, &error)) {
    end_operation (self);
    set_updates_status (self, "パッケージ情報の更新に失敗しました");
    show_error (self, "パッケージ情報の更新に失敗しました", error);
    sync_details_state (self);
  } else {
    gtk_widget_hide (self->updates_progress);
    load_updates (self);
  }
  g_object_unref (self);
}

static void
check_clicked_cb (GtkButton *button, LsWindow *self)
{
  if (self->op != OP_NONE)
    return;
  self->op = OP_REFRESH_CACHE;
  set_updates_status (self, "パッケージ情報を更新中…");
  gtk_widget_set_sensitive (self->check_button, FALSE);
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->updates_progress), 0.0);
  gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->updates_progress), "準備中…");
  gtk_widget_show (self->updates_progress);
  sync_details_state (self);
  ls_backend_refresh_cache_async (self->backend, op_progress_cb, self,
                                  refresh_cache_cb, g_object_ref (self));
}

static void
installed_after_update_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_backend_refresh_installed_finish (LS_BACKEND (source), res, &error))
    show_error (self, "インストール済みパッケージの取得に失敗しました", error);
  refresh_lists (self);
  load_updates (self);
  g_object_unref (self);
}

static void
update_done_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_backend_update_finish (LS_BACKEND (source), res, &error)) {
    end_operation (self);
    set_updates_status (self, "更新に失敗しました");
    show_error (self, "更新に失敗しました", error);
    sync_details_state (self);
    g_object_unref (self);
    return;
  }
  end_operation (self);
  self->op = OP_REFRESH_CACHE;  /* 一覧の再取得が終わるまで他の操作を止める */
  ls_backend_refresh_installed_async (self->backend, installed_after_update_cb, self);
}

static void
update_all_clicked_cb (GtkButton *button, LsWindow *self)
{
  if (self->op != OP_NONE || self->updates == NULL || self->updates->len == 0)
    return;
  self->op = OP_UPDATE;
  set_updates_status (self, "更新中…");
  gtk_widget_set_sensitive (self->check_button, FALSE);
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->updates_progress), 0.0);
  gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->updates_progress), "準備中…");
  gtk_widget_show (self->updates_progress);
  sync_details_state (self);
  ls_backend_update_async (self->backend, self->updates, op_progress_cb, self,
                           update_done_cb, g_object_ref (self));
}

/* ------------------------------------------------------------------------ */
/* 起動                                                                     */
/* ------------------------------------------------------------------------ */

static void
finish_startup (LsWindow *self)
{
  g_autoptr(GPtrArray) all = NULL;

  if (self->bootstrapping) {
    self->bootstrapping = FALSE;
    end_operation (self);
  }
  /* カタログが空なら、「見つかりませんでした」ではなく原因が分かる表示にする */
  all = ls_catalog_all_apps (self->catalog);
  gtk_label_set_text (GTK_LABEL (self->empty_label), all->len > 0
                      ? "見つかりませんでした"
                      : "アプリ情報がありません。ネットワーク接続を確認して、アプリを起動し直してください");
  refresh_lists (self);
  gtk_stack_set_visible_child_name (GTK_STACK (self->main_stack), "explore");
  gtk_widget_set_sensitive (self->search_entry, TRUE);
  /* 起動前に入力された検索語があれば反映 */
  search_changed_cb (GTK_SEARCH_ENTRY (self->search_entry), self);
}

static void
bootstrap_reload_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_catalog_load_finish (LS_CATALOG (source), res, &error)) {
    show_error (self, "アプリカタログの読み込みに失敗しました", error);
  } else {
    guint with_cached = 0, missing = 0;

    ls_swcatalog_log_state ();
    ls_catalog_count_icons (self->catalog, &with_cached, &missing);
    if (ls_swcatalog_icons_missing (with_cached, missing)) {
      g_autoptr(GError) icon_error =
        g_error_new (G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                     "%u 件中 %u 件のアイコンが見つかりません", with_cached, missing);
      show_error (self, "アプリのアイコンを取得できませんでした", icon_error);
    }
  }
  finish_startup (self);
  g_object_unref (self);
}

static void
bootstrap_refresh_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_backend_refresh_cache_finish (LS_BACKEND (source), res, &error)) {
    show_error (self, "アプリ情報を取得できませんでした", error);
    finish_startup (self);
  } else {
    g_debug ("swcatalog: PackageKit refresh succeeded, reloading the catalog");
    gtk_label_set_text (GTK_LABEL (self->loading_label), "アプリカタログを読み込み中…");
    gtk_widget_hide (self->loading_progress);
    ls_catalog_reload_async (self->catalog, NULL, bootstrap_reload_cb, g_object_ref (self));
  }
  g_object_unref (self);
}

/* インストール直後などで、システムにカタログやアイコンがなければ PackageKit で取得する
 * (apt update と同じ処理。appstream の apt フックが /var/lib/swcatalog へ展開する) */
static void
start_bootstrap (LsWindow *self)
{
  ls_swcatalog_mark_attempted ();
  self->bootstrapping = TRUE;
  self->op = OP_REFRESH_CACHE;
  gtk_widget_set_sensitive (self->check_button, FALSE);
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  gtk_label_set_text (GTK_LABEL (self->loading_label), "アプリ情報を取得しています…");
  gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->loading_progress), 0.0);
  gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->loading_progress), "準備中…");
  gtk_widget_show (self->loading_progress);
  ls_backend_refresh_cache_async (self->backend, op_progress_cb, self,
                                  bootstrap_refresh_cb, g_object_ref (self));
}

static void
startup_step_done (LsWindow *self)
{
  if (--self->startup_pending > 0)
    return;
  if (self->catalog_loaded) {
    guint with_cached = 0, missing = 0;

    ls_swcatalog_log_state ();
    ls_catalog_count_icons (self->catalog, &with_cached, &missing);
    if (ls_swcatalog_needs_refresh (with_cached, missing)) {
      start_bootstrap (self);
      return;
    }
  }
  finish_startup (self);
}

static void
catalog_loaded_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_catalog_load_finish (LS_CATALOG (source), res, &error))
    show_error (self, "アプリカタログの読み込みに失敗しました", error);
  else
    self->catalog_loaded = TRUE;
  startup_step_done (self);
  g_object_unref (self);
}

static void
installed_loaded_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  LsWindow *self = LS_WINDOW (user_data);
  g_autoptr(GError) error = NULL;

  if (!ls_backend_refresh_installed_finish (LS_BACKEND (source), res, &error))
    show_error (self, "インストール済みパッケージの取得に失敗しました", error);
  startup_step_done (self);
  g_object_unref (self);
}

/* ------------------------------------------------------------------------ */
/* ウィジェット構築                                                         */
/* ------------------------------------------------------------------------ */

static GtkWidget *
build_categories (LsWindow *self)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *flow = gtk_flow_box_new ();
  GtkWidget *title = title_label ();

  set_title_markup (title, "カテゴリ");
  gtk_flow_box_set_selection_mode (GTK_FLOW_BOX (flow), GTK_SELECTION_NONE);
  gtk_flow_box_set_homogeneous (GTK_FLOW_BOX (flow), TRUE);
  gtk_flow_box_set_max_children_per_line (GTK_FLOW_BOX (flow), 5);
  gtk_flow_box_set_column_spacing (GTK_FLOW_BOX (flow), 8);
  gtk_flow_box_set_row_spacing (GTK_FLOW_BOX (flow), 8);
  gtk_container_set_border_width (GTK_CONTAINER (flow), 12);
  gtk_widget_set_valign (flow, GTK_ALIGN_START);

  for (guint i = 0; i < G_N_ELEMENTS (categories); i++) {
    GtkWidget *button = gtk_button_new_with_label (categories[i].label);
    GtkWidget *image = gtk_image_new_from_icon_name (categories[i].icon, GTK_ICON_SIZE_DND);

    gtk_button_set_image (GTK_BUTTON (button), image);
    gtk_button_set_always_show_image (GTK_BUTTON (button), TRUE);
    gtk_button_set_image_position (GTK_BUTTON (button), GTK_POS_TOP);
    gtk_widget_set_size_request (button, 150, 80);
    g_object_set_data (G_OBJECT (button), "ls-category", (gpointer) categories[i].id);
    g_signal_connect (button, "clicked", G_CALLBACK (category_clicked_cb), self);
    gtk_container_add (GTK_CONTAINER (flow), button);
  }

  gtk_box_pack_start (GTK_BOX (box), title, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), scrolled (flow), TRUE, TRUE, 0);
  return box;
}

static GtkWidget *
new_app_list (LsWindow *self, const gchar *accessible_name)
{
  GtkWidget *list = gtk_list_box_new ();

  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_list_box_set_activate_on_single_click (GTK_LIST_BOX (list), TRUE);
  g_signal_connect (list, "row-activated", G_CALLBACK (row_activated_cb), self);
  atk_object_set_name (gtk_widget_get_accessible (list), accessible_name);
  return list;
}

static GtkWidget *
build_explore (LsWindow *self)
{
  GtkWidget *list_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  self->explore_stack = gtk_stack_new ();
  gtk_stack_set_transition_type (GTK_STACK (self->explore_stack), GTK_STACK_TRANSITION_TYPE_NONE);
  gtk_stack_add_named (GTK_STACK (self->explore_stack), build_categories (self), "categories");

  self->list_title = title_label ();
  self->app_list = new_app_list (self, "アプリ一覧");
  self->empty_label = gtk_label_new ("見つかりませんでした");
  gtk_label_set_line_wrap (GTK_LABEL (self->empty_label), TRUE);
  gtk_widget_set_no_show_all (self->empty_label, TRUE);
  gtk_box_pack_start (GTK_BOX (list_box), self->list_title, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (list_box), self->empty_label, FALSE, FALSE, 12);
  gtk_box_pack_start (GTK_BOX (list_box), scrolled (self->app_list), TRUE, TRUE, 0);
  gtk_stack_add_named (GTK_STACK (self->explore_stack), list_box, "list");

  g_signal_connect_swapped (self->explore_stack, "notify::visible-child-name",
                            G_CALLBACK (update_back_button), self);
  return self->explore_stack;
}

static GtkWidget *
build_installed (LsWindow *self)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  self->installed_title = title_label ();
  set_title_markup (self->installed_title, "インストール済みのアプリ");
  self->installed_list = new_app_list (self, "インストール済みアプリ一覧");
  gtk_box_pack_start (GTK_BOX (box), self->installed_title, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), scrolled (self->installed_list), TRUE, TRUE, 0);
  return box;
}

static GtkWidget *
build_updates (LsWindow *self)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);

  gtk_container_set_border_width (GTK_CONTAINER (bar), 12);
  self->updates_status = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (self->updates_status), 0.0);
  set_updates_status (self, "更新ページを開くと確認します");
  self->check_button = gtk_button_new_with_label ("更新を確認");
  g_signal_connect (self->check_button, "clicked", G_CALLBACK (check_clicked_cb), self);
  self->update_all_button = gtk_button_new_with_label ("すべて更新");
  gtk_style_context_add_class (gtk_widget_get_style_context (self->update_all_button), "suggested-action");
  gtk_widget_set_sensitive (self->update_all_button, FALSE);
  g_signal_connect (self->update_all_button, "clicked", G_CALLBACK (update_all_clicked_cb), self);

  gtk_box_pack_start (GTK_BOX (bar), self->updates_status, TRUE, TRUE, 0);
  gtk_box_pack_end (GTK_BOX (bar), self->update_all_button, FALSE, FALSE, 0);
  gtk_box_pack_end (GTK_BOX (bar), self->check_button, FALSE, FALSE, 0);

  self->updates_progress = gtk_progress_bar_new ();
  gtk_progress_bar_set_show_text (GTK_PROGRESS_BAR (self->updates_progress), TRUE);
  gtk_widget_set_no_show_all (self->updates_progress, TRUE);
  gtk_widget_set_margin_start (self->updates_progress, 12);
  gtk_widget_set_margin_end (self->updates_progress, 12);
  atk_object_set_name (gtk_widget_get_accessible (self->updates_progress), "更新の進捗");

  self->updates_list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->updates_list), GTK_SELECTION_NONE);
  atk_object_set_name (gtk_widget_get_accessible (self->updates_list), "更新一覧");

  gtk_box_pack_start (GTK_BOX (box), bar, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), self->updates_progress, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), scrolled (self->updates_list), TRUE, TRUE, 0);
  return box;
}

static GtkWidget *
build_loading (LsWindow *self)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget *spinner = gtk_spinner_new ();

  gtk_spinner_start (GTK_SPINNER (spinner));
  gtk_widget_set_size_request (spinner, 32, 32);
  self->loading_label = gtk_label_new ("アプリカタログを読み込み中…");
  gtk_box_pack_start (GTK_BOX (box), spinner, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), self->loading_label, FALSE, FALSE, 0);
  self->loading_progress = gtk_progress_bar_new ();
  gtk_progress_bar_set_show_text (GTK_PROGRESS_BAR (self->loading_progress), TRUE);
  gtk_widget_set_size_request (self->loading_progress, 360, -1);
  gtk_widget_set_halign (self->loading_progress, GTK_ALIGN_CENTER);
  gtk_widget_set_no_show_all (self->loading_progress, TRUE);
  atk_object_set_name (gtk_widget_get_accessible (self->loading_progress), "取得の進捗");
  gtk_box_pack_start (GTK_BOX (box), self->loading_progress, FALSE, FALSE, 0);
  gtk_widget_set_valign (box, GTK_ALIGN_CENTER);
  return box;
}

static void
ls_window_dispose (GObject *object)
{
  LsWindow *self = LS_WINDOW (object);

  g_clear_object (&self->catalog);
  g_clear_object (&self->backend);
  g_clear_object (&self->op_cpt);
  g_clear_pointer (&self->updates, g_ptr_array_unref);
  g_clear_pointer (&self->list_category, g_free);
  g_clear_pointer (&self->list_search, g_free);
  g_clear_pointer (&self->details_return_page, g_free);
  G_OBJECT_CLASS (ls_window_parent_class)->dispose (object);
}

static void
ls_window_class_init (LsWindowClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = ls_window_dispose;
}

static void
ls_window_init (LsWindow *self)
{
  GtkWidget *vbox = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *toolbar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *switcher = gtk_stack_switcher_new ();
  GtkWidget *details_scroll;

  self->catalog = ls_catalog_new ();
  self->backend = ls_backend_new ();

  gtk_window_set_title (GTK_WINDOW (self), "ソフトウェア");
  gtk_window_set_icon_name (GTK_WINDOW (self), "system-software-install");
  gtk_window_set_default_size (GTK_WINDOW (self), 1000, 700);

  /* ツールバー: 戻る / ページ切り替え / 検索 */
  gtk_container_set_border_width (GTK_CONTAINER (toolbar), 6);
  self->back_button = gtk_button_new_with_label ("戻る");
  gtk_button_set_image (GTK_BUTTON (self->back_button),
                        gtk_image_new_from_icon_name ("go-previous", GTK_ICON_SIZE_BUTTON));
  gtk_widget_set_no_show_all (self->back_button, TRUE);
  g_signal_connect (self->back_button, "clicked", G_CALLBACK (back_clicked_cb), self);

  self->search_entry = gtk_search_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (self->search_entry), "アプリを検索");
  gtk_entry_set_width_chars (GTK_ENTRY (self->search_entry), 30);
  atk_object_set_name (gtk_widget_get_accessible (self->search_entry), "検索");
  gtk_widget_set_sensitive (self->search_entry, FALSE);
  g_signal_connect (self->search_entry, "search-changed", G_CALLBACK (search_changed_cb), self);

  gtk_box_pack_start (GTK_BOX (toolbar), self->back_button, FALSE, FALSE, 0);
  gtk_widget_set_halign (switcher, GTK_ALIGN_CENTER);
  gtk_box_set_center_widget (GTK_BOX (toolbar), switcher);
  gtk_box_pack_end (GTK_BOX (toolbar), self->search_entry, FALSE, FALSE, 0);

  /* エラー表示 */
  self->info_bar = gtk_info_bar_new ();
  gtk_info_bar_set_message_type (GTK_INFO_BAR (self->info_bar), GTK_MESSAGE_ERROR);
  gtk_info_bar_set_show_close_button (GTK_INFO_BAR (self->info_bar), TRUE);
  self->info_label = gtk_label_new (NULL);
  gtk_label_set_line_wrap (GTK_LABEL (self->info_label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (self->info_label), 0.0);
  atk_object_set_name (gtk_widget_get_accessible (self->info_label), "エラー");
  gtk_container_add (GTK_CONTAINER (gtk_info_bar_get_content_area (GTK_INFO_BAR (self->info_bar))),
                     self->info_label);
  gtk_widget_show (self->info_label);
  gtk_widget_set_no_show_all (self->info_bar, TRUE);
  g_signal_connect (self->info_bar, "response", G_CALLBACK (info_bar_response_cb), self);

  /* ページ */
  self->main_stack = gtk_stack_new ();
  gtk_stack_set_transition_type (GTK_STACK (self->main_stack), GTK_STACK_TRANSITION_TYPE_NONE);
  gtk_stack_add_named (GTK_STACK (self->main_stack), build_loading (self), "loading");
  gtk_stack_add_titled (GTK_STACK (self->main_stack), build_explore (self), "explore", "探す");
  gtk_stack_add_titled (GTK_STACK (self->main_stack), build_installed (self), "installed", "インストール済み");
  gtk_stack_add_titled (GTK_STACK (self->main_stack), build_updates (self), "updates", "更新");

  self->details = ls_details_new ();
  g_signal_connect (self->details, "action", G_CALLBACK (details_action_cb), self);
  details_scroll = scrolled (self->details);
  gtk_stack_add_named (GTK_STACK (self->main_stack), details_scroll, "details");
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), GTK_STACK (self->main_stack));
  g_signal_connect (self->main_stack, "notify::visible-child-name",
                    G_CALLBACK (main_page_changed_cb), self);

  gtk_box_pack_start (GTK_BOX (vbox), toolbar, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (vbox), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (vbox), self->info_bar, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (vbox), self->main_stack, TRUE, TRUE, 0);
  gtk_container_add (GTK_CONTAINER (self), vbox);
  gtk_widget_show_all (vbox);
  gtk_stack_set_visible_child_name (GTK_STACK (self->main_stack), "loading");

  /* カタログとインストール済み一覧を並行して読み込む */
  self->startup_pending = 2;
  ls_catalog_load_async (self->catalog, NULL, catalog_loaded_cb, g_object_ref (self));
  ls_backend_refresh_installed_async (self->backend, installed_loaded_cb, g_object_ref (self));
}

GtkWidget *
ls_window_new (GtkApplication *app)
{
  return g_object_new (LS_TYPE_WINDOW, "application", app, NULL);
}
