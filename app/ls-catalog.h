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

/* 以下はすべて AsComponent の GPtrArray (名前順、パッケージ名を持つデスクトップアプリのみ) */
GPtrArray  *ls_catalog_search          (LsCatalog   *self,
                                        const gchar *text);
GPtrArray  *ls_catalog_by_category     (LsCatalog   *self,
                                        const gchar *category);
GPtrArray  *ls_catalog_all_apps        (LsCatalog   *self);

/* 表示対象のアプリのうち、カタログ (DEP-11) にアイコンのファイルがある (cached か remote の
 * アイコンを持つ) 数 (with_cached) と、そのうち読めるアイコンのファイルがない数 (missing) を数える */
void        ls_catalog_count_icons     (LsCatalog   *self,
                                        guint       *with_cached,
                                        guint       *missing);

/* AsComponent の最初のパッケージ名 (なければ NULL) */
const gchar *ls_component_get_pkgname  (AsComponent *cpt);

G_END_DECLS
