#ifndef STREAM_SHARE_TWITCH_PROFILE_HPP
#define STREAM_SHARE_TWITCH_PROFILE_HPP

#include "share.hpp"

#include <util/config-file.h>

namespace stream_share {
// These two non-secret fields are written by Auth::Save and
// TwitchAuth::SaveInternal in OBS 33.0.3. Read via libobs's public API.
inline QString twitchProfileLogin(config_t *config) {
  if (!config || QString::fromUtf8(config_get_string(config, "Auth", "Type")) !=
                     QStringLiteral("Twitch"))
    return {};
  const QString login =
      QString::fromUtf8(config_get_string(config, "Twitch", "Name"));
  const QUrl url = twitchUrl(login);
  return url.isEmpty() ? QString{} : url.path().mid(1);
}
} // namespace stream_share

#endif // STREAM_SHARE_TWITCH_PROFILE_HPP
