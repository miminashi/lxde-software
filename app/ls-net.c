/* ls-net: アプリ全体で共有する HTTP セッション */
#include "ls-net.h"

SoupSession *
ls_net_get_session (void)
{
  static SoupSession *session = NULL;

  if (session == NULL)
    session = soup_session_new_with_options ("user-agent", "lxde-software/0.1",
                                             "timeout", 60,
                                             NULL);
  return session;
}
