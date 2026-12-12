/* ls-swcatalog: システムの AppStream カタログ (swcatalog) とアイコンの状態 */
#pragma once

#include <appstream.h>

G_BEGIN_DECLS

/* cached / local アイコンのファイルを探す。見つからない・読めないときは NULL を返し、
 * reason (NULL 可) に理由を入れる */
gchar   *ls_swcatalog_resolve_icon   (AsIcon       *icon,
                                      gchar       **reason);

/* カタログがないか、cached アイコンを持つアプリの半分以上でアイコンのファイルがなく、
 * 取得を試すべきなら TRUE (前回の試行から 1 日以内なら FALSE)。
 * with_cached / missing は ls_catalog_count_icons() の結果 */
gboolean ls_swcatalog_needs_refresh  (guint         with_cached,
                                      guint         missing);

/* アイコンが足りないとみなす割合か */
gboolean ls_swcatalog_icons_missing  (guint         with_cached,
                                      guint         missing);

/* 取得を試した時刻を記録する */
void     ls_swcatalog_mark_attempted (void);

/* カタログ・アイコンのディレクトリと apt の DEP-11 設定をデバッグ出力する (LS_DEBUG=1) */
void     ls_swcatalog_log_state      (void);

/* デバッグ出力が有効か */
gboolean ls_debug_enabled            (void);

G_END_DECLS
