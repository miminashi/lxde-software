/* ls-details: アプリ詳細ページ */
#include "ls-details.h"
#include "ls-app-row.h"
#include "ls-catalog.h"
#include "ls-screenshots.h"

struct _LsDetails {
  GtkBox          parent_instance;

  AsComponent    *cpt;
  LsDetailsState  state;

  GtkWidget      *icon_box;
  GtkWidget      *name_label;
  GtkWidget      *summary_label;
  GtkWidget      *action_button;
  GtkWidget      *progress_bar;
  GtkWidget      *screenshots;
  GtkWidget      *description_label;
  GtkWidget      *license_label;
  GtkWidget      *package_label;
  GtkWidget      *homepage_label;
};

G_DEFINE_TYPE (LsDetails, ls_details, GTK_TYPE_BOX)

enum { SIGNAL_ACTION, N_SIGNALS };
static guint signals[N_SIGNALS];

static void
ls_details_dispose (GObject *object)
{
  LsDetails *self = LS_DETAILS (object);

  g_clear_object (&self->cpt);
  G_OBJECT_CLASS (ls_details_parent_class)->dispose (object);
}

static void
ls_details_class_init (LsDetailsClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = ls_details_dispose;

  signals[SIGNAL_ACTION] =
    g_signal_new ("action", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
action_clicked_cb (GtkButton *button, LsDetails *self)
{
  g_signal_emit (self, signals[SIGNAL_ACTION], 0);
}

static GtkWidget *
info_label (void)
{
  GtkWidget *label = gtk_label_new (NULL);

  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  /* 選択可能なラベルはフォーカスを受けると全文が選択されるため、
   * ページを開いたときに選択状態にならないようフォーカス対象から外す
   * (マウスでの選択・コピーはできる) */
  gtk_widget_set_can_focus (label, FALSE);
  gtk_label_set_line_wrap (GTK_LABEL (label), TRUE);
  return label;
}

static void
ls_details_init (LsDetails *self)
{
  GtkWidget *header = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 16);
  GtkWidget *titles = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *action_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *grid = gtk_grid_new ();
  const gchar *keys[] = { "ライセンス", "パッケージ", "ウェブサイト" };
  GtkWidget **values[] = { &self->license_label, &self->package_label, &self->homepage_label };

  gtk_orientable_set_orientation (GTK_ORIENTABLE (self), GTK_ORIENTATION_VERTICAL);
  gtk_box_set_spacing (GTK_BOX (self), 16);
  gtk_container_set_border_width (GTK_CONTAINER (self), 18);

  /* ヘッダ: アイコン・名前・概要・ボタン */
  self->icon_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_box_pack_start (GTK_BOX (header), self->icon_box, FALSE, FALSE, 0);

  self->name_label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (self->name_label), 0.0);
  gtk_label_set_selectable (GTK_LABEL (self->name_label), TRUE);
  gtk_widget_set_can_focus (self->name_label, FALSE);
  self->summary_label = info_label ();
  gtk_box_pack_start (GTK_BOX (titles), self->name_label, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (titles), self->summary_label, FALSE, FALSE, 0);
  gtk_widget_set_valign (titles, GTK_ALIGN_CENTER);
  gtk_box_pack_start (GTK_BOX (header), titles, TRUE, TRUE, 0);

  self->action_button = gtk_button_new_with_label ("インストール");
  g_signal_connect (self->action_button, "clicked", G_CALLBACK (action_clicked_cb), self);
  self->progress_bar = gtk_progress_bar_new ();
  gtk_progress_bar_set_show_text (GTK_PROGRESS_BAR (self->progress_bar), TRUE);
  atk_object_set_name (gtk_widget_get_accessible (self->progress_bar), "進捗");
  gtk_widget_set_no_show_all (self->progress_bar, TRUE);
  gtk_widget_set_size_request (action_box, 180, -1);
  gtk_box_pack_start (GTK_BOX (action_box), self->action_button, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (action_box), self->progress_bar, FALSE, FALSE, 0);
  gtk_widget_set_valign (action_box, GTK_ALIGN_CENTER);
  gtk_box_pack_end (GTK_BOX (header), action_box, FALSE, FALSE, 0);

  gtk_box_pack_start (GTK_BOX (self), header, FALSE, FALSE, 0);

  /* スクリーンショット */
  self->screenshots = ls_screenshots_new ();
  gtk_box_pack_start (GTK_BOX (self), self->screenshots, FALSE, FALSE, 0);

  /* 説明 */
  self->description_label = info_label ();
  gtk_label_set_max_width_chars (GTK_LABEL (self->description_label), 80);
  gtk_box_pack_start (GTK_BOX (self), self->description_label, FALSE, FALSE, 0);

  /* 詳細情報 */
  gtk_grid_set_column_spacing (GTK_GRID (grid), 12);
  gtk_grid_set_row_spacing (GTK_GRID (grid), 6);
  for (guint i = 0; i < G_N_ELEMENTS (keys); i++) {
    GtkWidget *key = gtk_label_new (keys[i]);

    gtk_label_set_xalign (GTK_LABEL (key), 1.0);
    gtk_style_context_add_class (gtk_widget_get_style_context (key), "dim-label");
    *values[i] = info_label ();
    atk_object_set_name (gtk_widget_get_accessible (*values[i]), keys[i]);
    gtk_grid_attach (GTK_GRID (grid), key, 0, i, 1, 1);
    gtk_grid_attach (GTK_GRID (grid), *values[i], 1, i, 1, 1);
  }
  gtk_box_pack_start (GTK_BOX (self), grid, FALSE, FALSE, 0);
}

GtkWidget *
ls_details_new (void)
{
  return g_object_new (LS_TYPE_DETAILS, NULL);
}

void
ls_details_set_component (LsDetails *self, AsComponent *cpt)
{
  const gchar *name = as_component_get_name (cpt);
  const gchar *summary = as_component_get_summary (cpt);
  const gchar *description = as_component_get_description (cpt);
  const gchar *license = as_component_get_project_license (cpt);
  const gchar *homepage = as_component_get_url (cpt, AS_URL_KIND_HOMEPAGE);
  g_autofree gchar *name_markup = g_markup_printf_escaped ("<span size='x-large' weight='bold'>%s</span>",
                                                           name ? name : "");
  g_autofree gchar *desc_text = NULL;
  GList *children;

  g_set_object (&self->cpt, cpt);

  children = gtk_container_get_children (GTK_CONTAINER (self->icon_box));
  for (GList *l = children; l != NULL; l = l->next)
    gtk_widget_destroy (l->data);
  g_list_free (children);
  {
    GtkWidget *icon = ls_app_icon_new (cpt, 96);
    gtk_image_set_pixel_size (GTK_IMAGE (icon), 96);
    gtk_box_pack_start (GTK_BOX (self->icon_box), icon, FALSE, FALSE, 0);
    gtk_widget_show (icon);
  }

  ls_screenshots_set_component (LS_SCREENSHOTS (self->screenshots), cpt);
  gtk_label_set_markup (GTK_LABEL (self->name_label), name_markup);
  atk_object_set_name (gtk_widget_get_accessible (self->name_label), name ? name : "");
  gtk_label_set_text (GTK_LABEL (self->summary_label), summary ? summary : "");

  /* AppStream の説明は XML マークアップなのでテキストに変換する */
  if (description != NULL)
    desc_text = as_markup_convert (description, AS_MARKUP_KIND_TEXT, NULL);
  gtk_label_set_text (GTK_LABEL (self->description_label), desc_text ? g_strstrip (desc_text) : "");

  gtk_label_set_text (GTK_LABEL (self->license_label), license ? license : "不明");
  gtk_label_set_text (GTK_LABEL (self->package_label), ls_component_get_pkgname (cpt));
  if (homepage != NULL) {
    g_autofree gchar *link = g_markup_printf_escaped ("<a href=\"%s\">%s</a>", homepage, homepage);
    gtk_label_set_markup (GTK_LABEL (self->homepage_label), link);
  } else {
    gtk_label_set_text (GTK_LABEL (self->homepage_label), "なし");
  }
}

AsComponent *
ls_details_get_component (LsDetails *self)
{
  return self->cpt;
}

void
ls_details_set_state (LsDetails *self, LsDetailsState state)
{
  GtkStyleContext *ctx = gtk_widget_get_style_context (self->action_button);

  self->state = state;
  gtk_style_context_remove_class (ctx, "suggested-action");
  gtk_style_context_remove_class (ctx, "destructive-action");

  switch (state) {
  case LS_DETAILS_STATE_AVAILABLE:
    gtk_button_set_label (GTK_BUTTON (self->action_button), "インストール");
    gtk_style_context_add_class (ctx, "suggested-action");
    gtk_widget_set_sensitive (self->action_button, TRUE);
    gtk_widget_hide (self->progress_bar);
    break;
  case LS_DETAILS_STATE_INSTALLED:
    gtk_button_set_label (GTK_BUTTON (self->action_button), "削除");
    gtk_style_context_add_class (ctx, "destructive-action");
    gtk_widget_set_sensitive (self->action_button, TRUE);
    gtk_widget_hide (self->progress_bar);
    break;
  case LS_DETAILS_STATE_BUSY:
    gtk_widget_set_sensitive (self->action_button, FALSE);
    gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->progress_bar), 0.0);
    gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->progress_bar), "準備中…");
    gtk_widget_show (self->progress_bar);
    break;
  default:
    break;
  }
}

LsDetailsState
ls_details_get_state (LsDetails *self)
{
  return self->state;
}

void
ls_details_set_progress (LsDetails *self, gint percent, const gchar *text)
{
  if (percent >= 0)
    gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (self->progress_bar), percent / 100.0);
  else
    gtk_progress_bar_pulse (GTK_PROGRESS_BAR (self->progress_bar));
  if (text != NULL)
    gtk_progress_bar_set_text (GTK_PROGRESS_BAR (self->progress_bar), text);
}
