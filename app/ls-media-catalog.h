/* ls-media-catalog: スクリーンショットの URL を、配布元の最新 DEP-11 カタログから引き直す
 *
 * Debian stable では、apt が取得するミラーのカタログが古いハッシュの URL を指したままで、
 * スクリーンショットがほぼ 404 になる。配布元 (appstream.debian.org/data) の最新カタログを
 * 取得・キャッシュし、スクリーンショットの情報だけをそこから使う。
 */
#pragma once

#include <gio/gio.h>
#include <appstream.h>

G_BEGIN_DECLS

#define LS_TYPE_MEDIA_CATALOG (ls_media_catalog_get_type ())
G_DECLARE_FINAL_TYPE (LsMediaCatalog, ls_media_catalog, LS, MEDIA_CATALOG, GObject)

LsMediaCatalog *ls_media_catalog_get_default   (void);

/* cpt が補完の対象 (origin が debian-<suite>-<component>) かどうか */
gboolean        ls_media_catalog_is_applicable (AsComponent *cpt);

/* 最新カタログでの cpt のスクリーンショット (AsScreenshot の GPtrArray) を返す。
 * 対象外・見つからない・取得できない場合は NULL (error は設定しない)。 */
void            ls_media_catalog_lookup_async  (LsMediaCatalog      *self,
                                                AsComponent         *cpt,
                                                GCancellable        *cancellable,
                                                GAsyncReadyCallback  callback,
                                                gpointer             user_data);
GPtrArray      *ls_media_catalog_lookup_finish (LsMediaCatalog *self,
                                                GAsyncResult   *result,
                                                GError        **error);

G_END_DECLS
