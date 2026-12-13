/* ls-catalog: AppStream カタログ (AsPool) のラッパー */
#pragma once

#include <gio/gio.h>
#include <appstream.h>

G_BEGIN_DECLS

#define LS_TYPE_CATALOG (ls_catalog_get_type ())
G_DECLARE_FINAL_TYPE (LsCatalog, ls_catalog, LS, CATALOG, GObject)

LsCatalog  *ls_catalog_new             (void);
void        ls_catalog_load_async      (LsCatalog           *self,
                                        GCancellable        *cancellable,
                                        GAsyncReadyCallback  callback,
                                        gpointer             user_data);
gboolean    ls_catalog_load_finish     (LsCatalog           *self,
                                        GAsyncResult        *result,
                                        GError             **error);
/* システムのカタログが更新された後に、新しい AsPool で読み直す (finish は load_finish) */
void        ls_catalog_reload_async    (LsCatalog           *self,
                                        GCancellable        *cancellable,
                                        GAsyncReadyCallback  callback,
                                        gpointer             user_data);

/* 検索 (スレッドで行う)。結果は AsComponent の GPtrArray (関連度順、パッケージ名を持つ
 * デスクトップアプリのみ)。cancellable を取り消すと G_IO_ERROR_CANCELLED で終わる */
void        ls_catalog_search_async    (LsCatalog           *self,
                                        const gchar         *text,
                                        GCancellable        *cancellable,
                                        GAsyncReadyCallback  callback,
                                        gpointer             user_data);
GPtrArray  *ls_catalog_search_finish   (LsCatalog           *self,
                                        GAsyncResult        *result,
                                        GError             **error);

/* カテゴリのアプリ (スレッドで行う)。結果は検索と同じ形で、名前順 */
void        ls_catalog_by_category_async  (LsCatalog           *self,
                                           const gchar         *category,
                                           GCancellable        *cancellable,
                                           GAsyncReadyCallback  callback,
                                           gpointer             user_data);
GPtrArray  *ls_catalog_by_category_finish (LsCatalog           *self,
                                           GAsyncResult        *result,
                                           GError             **error);

/* 表示対象のすべてのアプリ (AsComponent の GPtrArray、名前順、パッケージ名を持つデスクトップアプリのみ) */
GPtrArray  *ls_catalog_all_apps        (LsCatalog   *self);

/* 表示対象のアプリのうち、カタログ (DEP-11) にアイコンのファイルがある (cached か remote の
 * アイコンを持つ) 数 (with_cached) と、そのうち読めるアイコンのファイルがない数 (missing) を数える */
void        ls_catalog_count_icons     (LsCatalog   *self,
                                        guint       *with_cached,
                                        guint       *missing);

/* AsComponent の最初のパッケージ名 (なければ NULL) */
const gchar *ls_component_get_pkgname  (AsComponent *cpt);

G_END_DECLS
