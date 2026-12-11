/* ls-screenshots: 詳細ページのスクリーンショット (サムネイルの帯と拡大表示) */
#pragma once

#include <gtk/gtk.h>
#include <appstream.h>

G_BEGIN_DECLS

#define LS_TYPE_SCREENSHOTS (ls_screenshots_get_type ())
G_DECLARE_FINAL_TYPE (LsScreenshots, ls_screenshots, LS, SCREENSHOTS, GtkBox)

GtkWidget *ls_screenshots_new           (void);
/* 表示するアプリを切り替える。スクリーンショットがなければウィジェットごと隠す */
void       ls_screenshots_set_component (LsScreenshots *self,
                                         AsComponent   *cpt);

G_END_DECLS
