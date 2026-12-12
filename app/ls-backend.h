/* ls-backend: PackageKit (packagekit-glib2) のラッパー */
#pragma once

#include <gio/gio.h>
#include <packagekit-glib2/packagekit.h>

G_BEGIN_DECLS

#define LS_TYPE_BACKEND (ls_backend_get_type ())
G_DECLARE_FINAL_TYPE (LsBackend, ls_backend, LS, BACKEND, GObject)

/* percent: 0-100、不明なら -1。status: 表示用の短い文字列 (NULL 可) */
typedef void (*LsProgressFunc) (gint         percent,
                                const gchar *status,
                                gpointer     user_data);

LsBackend *ls_backend_new                     (void);

/* インストール済みパッケージ一覧を取得し直す */
void       ls_backend_refresh_installed_async (LsBackend           *self,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
gboolean   ls_backend_refresh_installed_finish(LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);
gboolean   ls_backend_is_installed            (LsBackend   *self,
                                               const gchar *pkgname);

/* インストール / 削除 (パッケージ名で指定) */
void       ls_backend_install_async           (LsBackend           *self,
                                               const gchar         *pkgname,
                                               LsProgressFunc       progress,
                                               gpointer             progress_data,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
gboolean   ls_backend_install_finish          (LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);
void       ls_backend_remove_async            (LsBackend           *self,
                                               const gchar         *pkgname,
                                               LsProgressFunc       progress,
                                               gpointer             progress_data,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
gboolean   ls_backend_remove_finish           (LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);

/* 更新: 一覧は PkPackage の GPtrArray */
/* キャッシュの更新 (apt update 相当)。apt の設定を読み直させるため、先に packagekitd に終了を依頼する */
void       ls_backend_refresh_cache_async     (LsBackend           *self,
                                               LsProgressFunc       progress,
                                               gpointer             progress_data,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
gboolean   ls_backend_refresh_cache_finish    (LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);
void       ls_backend_get_updates_async       (LsBackend           *self,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
GPtrArray *ls_backend_get_updates_finish      (LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);
void       ls_backend_update_async            (LsBackend           *self,
                                               GPtrArray           *packages,
                                               LsProgressFunc       progress,
                                               gpointer             progress_data,
                                               GAsyncReadyCallback  callback,
                                               gpointer             user_data);
gboolean   ls_backend_update_finish           (LsBackend           *self,
                                               GAsyncResult        *result,
                                               GError             **error);

G_END_DECLS
