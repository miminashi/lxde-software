/* ls-details: アプリ詳細ページ */
#pragma once

#include <gtk/gtk.h>
#include <appstream.h>

G_BEGIN_DECLS

typedef enum {
  LS_DETAILS_STATE_AVAILABLE,   /* 未インストール */
  LS_DETAILS_STATE_INSTALLED,   /* インストール済み */
  LS_DETAILS_STATE_BUSY,        /* インストール / 削除の処理中 */
} LsDetailsState;

#define LS_TYPE_DETAILS (ls_details_get_type ())
G_DECLARE_FINAL_TYPE (LsDetails, ls_details, LS, DETAILS, GtkBox)

GtkWidget      *ls_details_new           (void);
void            ls_details_set_component (LsDetails   *self,
                                          AsComponent *cpt);
AsComponent    *ls_details_get_component (LsDetails   *self);
void            ls_details_set_state     (LsDetails      *self,
                                          LsDetailsState  state);
LsDetailsState  ls_details_get_state     (LsDetails   *self);
/* percent: 0-100 または -1 (不明) */
void            ls_details_set_progress  (LsDetails   *self,
                                          gint         percent,
                                          const gchar *text);

/* シグナル "action": インストール / 削除ボタンが押された */

G_END_DECLS
