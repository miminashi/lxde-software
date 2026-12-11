/* ls-screenshots: 詳細ページのスクリーンショット (サムネイルの帯と拡大表示)
 *
 * DEP-11 のスクリーンショットはリモート画像なので、libsoup でダウンロードし
 * $XDG_CACHE_HOME/lxde-software/screenshots/ にキャッシュする
 * (本家: src/gnome-software/src/gs-screenshot-image.c)。
 * 取得できない URL (Debian trixie のカタログでは多い) は、その旨を表示する。
 */
#include "ls-screenshots.h"

#include <libsoup/soup.h>

#include "ls-media-catalog.h"
#include "ls-net.h"

#define THUMB_WIDTH   400
#define THUMB_HEIGHT  225
#define VIEW_WIDTH   1000
#define VIEW_HEIGHT   650

struct _LsScreenshots {
  GtkBox        parent_instance;

  GtkWidget    *strip;
  GCancellable *cancellable;
  AsComponent  *cpt;
  guint         n_thumbs;    /* 帯に並べたサムネイルの数 */
  guint         n_failed;    /* そのうち取得に失敗した数 */
};

G_DEFINE_TYPE (LsScreenshots, ls_screenshots, GTK_TYPE_BOX)

/* ------------------------------------------------------------------------ */
/* ダウンロードとキャッシュ                                                 */
/* ------------------------------------------------------------------------ */

/* この実行中に取得に失敗した URL (再試行しない) */
static GHashTable *
get_failed_urls (void)
{
  static GHashTable *failed = NULL;

  if (failed == NULL)
    failed = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  return failed;
}

static gchar *
cache_path_for (const gchar *url)
{
  g_autofree gchar *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA1, url, -1);

  return g_build_filename (g_get_user_cache_dir (), "lxde-software", "screenshots", hash, NULL);
}

static void
send_and_read_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(GTask) task = G_TASK (user_data);
  SoupMessage *msg = g_task_get_task_data (task);
  const gchar *url = g_object_get_data (G_OBJECT (task), "ls-url");
  g_autoptr(GBytes) bytes = NULL;
  g_autofree gchar *path = NULL;
  g_autofree gchar *dir = NULL;
  GError *error = NULL;
  guint status;

  bytes = soup_session_send_and_read_finish (SOUP_SESSION (source), res, &error);
  if (bytes == NULL) {
    if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
      g_hash_table_insert (get_failed_urls (), g_strdup (url), g_strdup (error->message));
    g_task_return_error (task, error);
    return;
  }

  status = soup_message_get_status (msg);
  if (status != SOUP_STATUS_OK) {
    g_autofree gchar *reason = g_strdup_printf ("HTTP %u", status);

    g_debug ("screenshot: %s: %s", url, reason);
    g_hash_table_insert (get_failed_urls (), g_strdup (url), g_strdup (reason));
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", reason);
    return;
  }

  /* キャッシュに保存 (失敗しても表示はできるので無視する) */
  path = cache_path_for (url);
  dir = g_path_get_dirname (path);
  if (g_mkdir_with_parents (dir, 0755) == 0)
    g_file_set_contents (path, g_bytes_get_data (bytes, NULL), g_bytes_get_size (bytes), NULL);
  g_debug ("screenshot: downloaded %s (%" G_GSIZE_FORMAT " bytes)", url, g_bytes_get_size (bytes));

  g_task_return_pointer (task, g_steal_pointer (&bytes), (GDestroyNotify) g_bytes_unref);
}

/* URL の画像データ (GBytes) を、キャッシュかネットワークから取得する */
static void
fetch_bytes_async (const gchar         *url,
                   GCancellable        *cancellable,
                   GAsyncReadyCallback  callback,
                   gpointer             user_data)
{
  GTask *task = g_task_new (NULL, cancellable, callback, user_data);
  g_autofree gchar *path = NULL;
  const gchar *failed_reason;
  gchar *data = NULL;
  gsize len = 0;
  SoupMessage *msg;

  g_object_set_data_full (G_OBJECT (task), "ls-url", g_strdup (url), g_free);

  /* ローカルファイル (metainfo に file:// や絶対パスで書かれた場合) */
  if (g_str_has_prefix (url, "file://") || g_path_is_absolute (url)) {
    g_autofree gchar *local = g_str_has_prefix (url, "file://")
                                ? g_filename_from_uri (url, NULL, NULL) : g_strdup (url);
    GError *error = NULL;

    if (local != NULL && g_file_get_contents (local, &data, &len, &error))
      g_task_return_pointer (task, g_bytes_new_take (data, len), (GDestroyNotify) g_bytes_unref);
    else if (error != NULL)
      g_task_return_error (task, error);
    else
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "不正な URL です");
    g_object_unref (task);
    return;
  }

  path = cache_path_for (url);
  if (g_file_get_contents (path, &data, &len, NULL)) {
    g_debug ("screenshot: cache hit %s", url);
    g_task_return_pointer (task, g_bytes_new_take (data, len), (GDestroyNotify) g_bytes_unref);
    g_object_unref (task);
    return;
  }

  failed_reason = g_hash_table_lookup (get_failed_urls (), url);
  if (failed_reason != NULL) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", failed_reason);
    g_object_unref (task);
    return;
  }

  msg = soup_message_new (SOUP_METHOD_GET, url);
  if (msg == NULL) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "不正な URL です");
    g_object_unref (task);
    return;
  }
  g_task_set_task_data (task, msg, g_object_unref);
  soup_session_send_and_read_async (ls_net_get_session (), msg, G_PRIORITY_LOW, cancellable,
                                    send_and_read_cb, task);
}

static GBytes *
fetch_bytes_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

static GdkPixbuf *
pixbuf_from_bytes (GBytes *bytes, gint width, gint height, GError **error)
{
  g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_bytes (bytes);

  return gdk_pixbuf_new_from_stream_at_scale (stream, width, height, TRUE, NULL, error);
}

/* ------------------------------------------------------------------------ */
/* 画像の表示枠 (読み込み中 / 画像 / エラー)                                 */
/* ------------------------------------------------------------------------ */

typedef struct {
  LsScreenshots *owner; /* 帯のサムネイルなら所属先 (失敗の集計用)。拡大表示では NULL */
  GtkWidget *stack;     /* "loading" / "image" / "error" */
  GtkWidget *image;
  GtkWidget *error_label;
  GtkWidget *accessible_widget;
  gint       width;
  gint       height;
} ImageSlot;

static void
image_slot_free (ImageSlot *slot)
{
  g_clear_object (&slot->owner);
  g_clear_object (&slot->stack);
  g_clear_object (&slot->image);
  g_clear_object (&slot->error_label);
  g_clear_object (&slot->accessible_widget);
  g_free (slot);
}

/* child: GtkStack の子 ("loading" / "image" / "error")、state: 公開する状態名 */
static void
slot_set_state (ImageSlot *slot, const gchar *child, const gchar *state)
{
  gtk_stack_set_visible_child_name (GTK_STACK (slot->stack), child);
  atk_object_set_description (gtk_widget_get_accessible (slot->accessible_widget), state);

  /* 帯のサムネイルがすべて取得できなかったら、帯ごと隠す */
  if (slot->owner != NULL && g_str_equal (state, "error")) {
    LsScreenshots *self = slot->owner;
    if (++self->n_failed >= self->n_thumbs)
      gtk_widget_hide (GTK_WIDGET (self));
  }
}

/* 表示枠を作る。accessible_widget に状態 (description) を公開する */
static GtkWidget *
image_slot_new (gint width, gint height, GtkWidget *accessible_widget, ImageSlot **out)
{
  ImageSlot *slot = g_new0 (ImageSlot, 1);
  GtkWidget *spinner = gtk_spinner_new ();
  GtkWidget *stack = gtk_stack_new ();

  gtk_widget_set_size_request (stack, width, height);
  gtk_spinner_start (GTK_SPINNER (spinner));
  gtk_widget_set_halign (spinner, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (spinner, GTK_ALIGN_CENTER);
  gtk_stack_add_named (GTK_STACK (stack), spinner, "loading");

  slot->image = g_object_ref (gtk_image_new ());
  gtk_stack_add_named (GTK_STACK (stack), slot->image, "image");

  slot->error_label = g_object_ref (gtk_label_new ("スクリーンショットを取得できませんでした"));
  gtk_label_set_line_wrap (GTK_LABEL (slot->error_label), TRUE);
  gtk_label_set_justify (GTK_LABEL (slot->error_label), GTK_JUSTIFY_CENTER);
  gtk_style_context_add_class (gtk_widget_get_style_context (slot->error_label), "dim-label");
  gtk_stack_add_named (GTK_STACK (stack), slot->error_label, "error");

  slot->stack = g_object_ref (stack);
  slot->accessible_widget = g_object_ref (accessible_widget);
  slot->width = width;
  slot->height = height;
  gtk_widget_show_all (stack);
  slot_set_state (slot, "loading", "loading");
  *out = slot;
  return stack;
}

static void
slot_fetch_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  ImageSlot *slot = user_data;
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = fetch_bytes_finish (res, &error);
  g_autoptr(GdkPixbuf) pixbuf = NULL;

  /* 別のアプリに切り替えた / ダイアログを閉じた: ウィジェットには触らない */
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    image_slot_free (slot);
    return;
  }

  if (bytes != NULL)
    pixbuf = pixbuf_from_bytes (bytes, slot->width, slot->height, &error);

  if (pixbuf != NULL) {
    gtk_image_set_from_pixbuf (GTK_IMAGE (slot->image), pixbuf);
    slot_set_state (slot, "image", "loaded");
  } else {
    g_autofree gchar *tooltip = g_strdup_printf ("スクリーンショットを取得できませんでした\n%s",
                                                 error ? error->message : "");
    gtk_widget_set_tooltip_text (slot->error_label, tooltip);
    slot_set_state (slot, "error", "error");
  }
  image_slot_free (slot);
}

static void
slot_load (ImageSlot *slot, const gchar *url, GCancellable *cancellable)
{
  if (url == NULL) {
    slot_set_state (slot, "error", "error");
    image_slot_free (slot);
    return;
  }
  fetch_bytes_async (url, cancellable, slot_fetch_cb, slot);
}

/* ------------------------------------------------------------------------ */
/* 拡大表示ダイアログ                                                       */
/* ------------------------------------------------------------------------ */

/* 元画像 (source) があればそれを、なければ最大の画像を返す */
static AsImage *
pick_large_image (AsScreenshot *scr)
{
  GPtrArray *images = as_screenshot_get_images (scr);
  AsImage *best = NULL;

  for (guint i = 0; images != NULL && i < images->len; i++) {
    AsImage *img = g_ptr_array_index (images, i);

    if (as_image_get_kind (img) == AS_IMAGE_KIND_SOURCE)
      return img;
    if (best == NULL || as_image_get_width (img) > as_image_get_width (best))
      best = img;
  }
  return best;
}

static void
viewer_destroy_cb (GtkWidget *dialog, GCancellable *cancellable)
{
  g_cancellable_cancel (cancellable);
}

static void
unref_closure_data (gpointer data, GClosure *closure)
{
  g_object_unref (data);
}

static void
show_viewer (GtkWidget *parent, AsScreenshot *scr)
{
  AsImage *img = pick_large_image (scr);
  const gchar *caption = as_screenshot_get_caption (scr);
  GtkWidget *toplevel = gtk_widget_get_toplevel (parent);
  GtkWidget *dialog, *content, *frame, *label;
  GCancellable *cancellable = g_cancellable_new ();
  ImageSlot *slot;
  gint width = VIEW_WIDTH, height = VIEW_HEIGHT;

  /* 元画像より大きく引き伸ばさない */
  if (img != NULL && as_image_get_width (img) > 0 && as_image_get_height (img) > 0) {
    gdouble scale = MIN (1.0, MIN ((gdouble) VIEW_WIDTH / as_image_get_width (img),
                                   (gdouble) VIEW_HEIGHT / as_image_get_height (img)));
    width = (gint) (as_image_get_width (img) * scale);
    height = (gint) (as_image_get_height (img) * scale);
  }

  dialog = gtk_dialog_new_with_buttons ("スクリーンショット",
                                        GTK_IS_WINDOW (toplevel) ? GTK_WINDOW (toplevel) : NULL,
                                        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                        "閉じる", GTK_RESPONSE_CLOSE,
                                        NULL);
  gtk_window_set_resizable (GTK_WINDOW (dialog), FALSE);
  content = gtk_dialog_get_content_area (GTK_DIALOG (dialog));
  gtk_container_set_border_width (GTK_CONTAINER (content), 12);
  gtk_box_set_spacing (GTK_BOX (content), 8);

  frame = image_slot_new (width, height, dialog, &slot);
  atk_object_set_name (gtk_widget_get_accessible (slot->image), "拡大したスクリーンショット");
  gtk_box_pack_start (GTK_BOX (content), frame, TRUE, TRUE, 0);
  if (caption != NULL && caption[0] != '\0') {
    label = gtk_label_new (caption);
    gtk_label_set_line_wrap (GTK_LABEL (label), TRUE);
    gtk_box_pack_start (GTK_BOX (content), label, FALSE, FALSE, 0);
    gtk_widget_show (label);
  }

  g_signal_connect (dialog, "response", G_CALLBACK (gtk_widget_destroy), NULL);
  g_signal_connect_data (dialog, "destroy", G_CALLBACK (viewer_destroy_cb),
                         cancellable, unref_closure_data, 0);
  gtk_widget_show (dialog);

  slot_load (slot, img ? as_image_get_url (img) : NULL, cancellable);
}

/* ------------------------------------------------------------------------ */
/* サムネイルの帯                                                           */
/* ------------------------------------------------------------------------ */

static void
thumb_clicked_cb (GtkButton *button, gpointer user_data)
{
  AsScreenshot *scr = g_object_get_data (G_OBJECT (button), "ls-screenshot");

  if (scr != NULL)
    show_viewer (GTK_WIDGET (button), scr);
}

static void
clear_strip (LsScreenshots *self)
{
  GList *children = gtk_container_get_children (GTK_CONTAINER (self->strip));

  for (GList *l = children; l != NULL; l = l->next)
    gtk_widget_destroy (l->data);
  g_list_free (children);
}

/* サムネイルに使う画像: 幅 THUMB_WIDTH 以上のサムネイルのうち最小のもの。
 * なければ元画像 (縮小して使う)、それもなければ最大のサムネイル */
static AsImage *
pick_thumb_image (AsScreenshot *scr)
{
  GPtrArray *images = as_screenshot_get_images (scr);
  AsImage *fit = NULL, *source = NULL, *largest = NULL;

  for (guint i = 0; images != NULL && i < images->len; i++) {
    AsImage *img = g_ptr_array_index (images, i);
    guint w = as_image_get_width (img) * MAX (as_image_get_scale (img), 1u);

    if (as_image_get_kind (img) == AS_IMAGE_KIND_SOURCE) {
      source = img;
      continue;
    }
    if (w >= THUMB_WIDTH && (fit == NULL || w < as_image_get_width (fit) * MAX (as_image_get_scale (fit), 1u)))
      fit = img;
    if (largest == NULL || w > as_image_get_width (largest) * MAX (as_image_get_scale (largest), 1u))
      largest = img;
  }
  if (fit != NULL)
    return fit;
  if (source != NULL)
    return source;
  return largest;
}

static void
render (LsScreenshots *self, GPtrArray *screenshots)
{
  guint n = 0;

  clear_strip (self);
  self->n_thumbs = 0;
  self->n_failed = 0;

  /* 先に数えておく (失敗の集計で全数を使うため) */
  for (guint i = 0; screenshots != NULL && i < screenshots->len; i++) {
    AsScreenshot *scr = g_ptr_array_index (screenshots, i);
    if (as_screenshot_get_media_kind (scr) == AS_SCREENSHOT_MEDIA_KIND_IMAGE &&
        pick_thumb_image (scr) != NULL)
      self->n_thumbs++;
  }
  gtk_widget_set_visible (GTK_WIDGET (self), self->n_thumbs > 0);

  for (guint i = 0; screenshots != NULL && i < screenshots->len; i++) {
    AsScreenshot *scr = g_ptr_array_index (screenshots, i);
    const gchar *caption = as_screenshot_get_caption (scr);
    AsImage *img;
    GtkWidget *button, *frame;
    ImageSlot *slot;
    g_autofree gchar *name = NULL;

    if (as_screenshot_get_media_kind (scr) != AS_SCREENSHOT_MEDIA_KIND_IMAGE)
      continue;
    img = pick_thumb_image (scr);
    if (img == NULL)
      continue;

    n++;
    button = gtk_button_new ();
    gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
    name = g_strdup_printf ("スクリーンショット %u", n);
    atk_object_set_name (gtk_widget_get_accessible (button), name);
    gtk_widget_set_tooltip_text (button, caption != NULL && caption[0] != '\0' ? caption : name);
    g_object_set_data_full (G_OBJECT (button), "ls-screenshot", g_object_ref (scr), g_object_unref);
    g_signal_connect (button, "clicked", G_CALLBACK (thumb_clicked_cb), NULL);

    frame = image_slot_new (THUMB_WIDTH, THUMB_HEIGHT, button, &slot);
    slot->owner = g_object_ref (self);
    gtk_container_add (GTK_CONTAINER (button), frame);
    gtk_widget_show (button);
    gtk_box_pack_start (GTK_BOX (self->strip), button, FALSE, FALSE, 0);

    slot_load (slot, as_image_get_url (img), self->cancellable);
  }
}

static void
lookup_cb (GObject *source, GAsyncResult *res, gpointer user_data)
{
  g_autoptr(LsScreenshots) self = LS_SCREENSHOTS (user_data);
  g_autoptr(GError) error = NULL;
  g_autoptr(GPtrArray) latest = ls_media_catalog_lookup_finish (LS_MEDIA_CATALOG (source), res, &error);

  /* 別のアプリに切り替えた */
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) || self->cpt == NULL)
    return;
  /* 最新カタログにあればそれを、なければシステムのカタログの情報を使う */
  render (self, latest != NULL ? latest : as_component_get_screenshots_all (self->cpt));
}

static void
show_loading (LsScreenshots *self)
{
  GtkWidget *spinner = gtk_spinner_new ();

  clear_strip (self);
  gtk_spinner_start (GTK_SPINNER (spinner));
  gtk_widget_set_size_request (spinner, THUMB_WIDTH, THUMB_HEIGHT);
  atk_object_set_name (gtk_widget_get_accessible (spinner), "スクリーンショットを読み込み中");
  gtk_widget_show (spinner);
  gtk_box_pack_start (GTK_BOX (self->strip), spinner, FALSE, FALSE, 0);
  gtk_widget_show (GTK_WIDGET (self));
}

void
ls_screenshots_set_component (LsScreenshots *self, AsComponent *cpt)
{
  GPtrArray *own = as_component_get_screenshots_all (cpt);

  /* 前のアプリのダウンロードを止める */
  g_cancellable_cancel (self->cancellable);
  g_clear_object (&self->cancellable);
  self->cancellable = g_cancellable_new ();
  g_set_object (&self->cpt, cpt);

  /* Debian のカタログのアプリは、配布元の最新カタログで URL を引き直す
   * (システムのカタログにスクリーンショットが無いアプリは対象にしない) */
  if (own != NULL && own->len > 0 && ls_media_catalog_is_applicable (cpt)) {
    show_loading (self);
    ls_media_catalog_lookup_async (ls_media_catalog_get_default (), cpt, self->cancellable,
                                   lookup_cb, g_object_ref (self));
    return;
  }
  render (self, own);
}

/* ------------------------------------------------------------------------ */

static void
ls_screenshots_dispose (GObject *object)
{
  LsScreenshots *self = LS_SCREENSHOTS (object);

  if (self->cancellable != NULL)
    g_cancellable_cancel (self->cancellable);
  g_clear_object (&self->cancellable);
  g_clear_object (&self->cpt);
  G_OBJECT_CLASS (ls_screenshots_parent_class)->dispose (object);
}

static void
ls_screenshots_class_init (LsScreenshotsClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = ls_screenshots_dispose;
}

static void
ls_screenshots_init (LsScreenshots *self)
{
  GtkWidget *scroll = gtk_scrolled_window_new (NULL, NULL);

  gtk_orientable_set_orientation (GTK_ORIENTABLE (self), GTK_ORIENTATION_VERTICAL);
  self->cancellable = g_cancellable_new ();

  self->strip = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  atk_object_set_name (gtk_widget_get_accessible (self->strip), "スクリーンショット一覧");
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
  gtk_widget_set_size_request (scroll, -1, THUMB_HEIGHT + 30);
  gtk_container_add (GTK_CONTAINER (scroll), self->strip);
  gtk_widget_show_all (scroll);
  gtk_box_pack_start (GTK_BOX (self), scroll, FALSE, FALSE, 0);
  gtk_widget_set_no_show_all (GTK_WIDGET (self), TRUE);
}

GtkWidget *
ls_screenshots_new (void)
{
  return g_object_new (LS_TYPE_SCREENSHOTS, NULL);
}
