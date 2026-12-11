/* ls-net: アプリ全体で共有する HTTP セッション */
#pragma once

#include <libsoup/soup.h>

G_BEGIN_DECLS

SoupSession *ls_net_get_session (void);

G_END_DECLS
