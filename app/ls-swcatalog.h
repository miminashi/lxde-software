/* ls-swcatalog: システムの AppStream カタログ (swcatalog) が揃っているかの判定 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* カタログかアイコンのデータがなく、取得を試すべきなら TRUE
 * (前回の試行から 1 日以内なら FALSE) */
gboolean ls_swcatalog_needs_refresh  (void);

/* 取得を試した時刻を記録する */
void     ls_swcatalog_mark_attempted (void);

G_END_DECLS
