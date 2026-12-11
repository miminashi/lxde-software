/* ls-app-row: アプリ一覧の行とアイコンの作成 */
#pragma once

#include <gtk/gtk.h>
#include <appstream.h>

G_BEGIN_DECLS

/* AsComponent のアイコンを GtkImage として作る (見つからなければ汎用アイコン) */
GtkWidget   *ls_app_icon_new           (AsComponent *cpt,
                                        gint         size);

/* 一覧の行。行には component が関連付けられる (ls_app_row_get_component) */
GtkWidget   *ls_app_row_new            (AsComponent *cpt,
                                        gboolean     installed);
AsComponent *ls_app_row_get_component  (GtkListBoxRow *row);

G_END_DECLS
