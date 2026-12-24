#include "share.hpp"

#include <QRegularExpression>
#include <QStringList>

namespace stream_share {
qsizetype characterCount(const QString &value) { return value.toUcs4().size(); }

bool isCompatibleVersion(const QVersionNumber &runtime,
                         const QVersionNumber &minimum) {
  return runtime.majorVersion() == minimum.majorVersion() && runtime >= minimum;
}

bool isCompatibleBrowserPanel(int version) { return version == 3; }

QUrl twitchUrl(const QString &channel) {
  static const QRegularExpression pattern(
      QStringLiteral("\\A[A-Za-z0-9_]{1,25}\\z"));
  const QString login = channel.trimmed();
  if (!pattern.match(login).hasMatch())
    return {};
  return QUrl(QStringLiteral("https://www.twitch.tv/") + login.toLower());
}

QString postText(const QString &title, const QString &extra, const QUrl &url) {
  QStringList parts;
  if (!title.trimmed().isEmpty())
    parts << title.trimmed();
  if (!extra.trimmed().isEmpty())
    parts << extra;
  parts << url.toString();
  return parts.join(QStringLiteral("\n\n"));
}

QUrl intentUrl(const QString &text) {
  return QUrl::fromEncoded(
      QByteArrayLiteral("https://x.com/intent/tweet?text=") +
          QUrl::toPercentEncoding(text),
      QUrl::StrictMode);
}

bool possiblyOverLimit(const QString &title, const QString &extra) {
  // Conservative estimate: X uses weighted characters and a length of 23 for
  // URLs.
  const QUrl placeholder(QStringLiteral("https://t.co/placeholder"));
  const auto text = postText(title, extra, placeholder);
  const auto content = text.left(text.size() - placeholder.toString().size());
  int weight = 23;
  for (const auto cp : content.toUcs4()) {
    const bool single = cp <= 0x10FF || (cp >= 0x2000 && cp <= 0x200D) ||
                        (cp >= 0x2010 && cp <= 0x201F) ||
                        (cp >= 0x2032 && cp <= 0x2037);
    weight += single ? 1 : 2;
  }
  return weight > 280;
}

void TitleChoice::setManual(const QString &value) {
  clear();
  value_ = value;
}

void TitleChoice::setDockValue(const QString &value, const QString &channel) {
  value_ = value;
  channel_ = channel;
  fromDock_ = true;
}

void TitleChoice::clear() {
  value_.clear();
  channel_.clear();
  fromDock_ = false;
}

bool TitleChoice::canPostFor(const QString &channel) const {
  return !channel.isEmpty() &&
         (!fromDock_ || (channel_ == channel && !value_.trimmed().isEmpty()));
}

bool StreamStartGate::started(bool enabled) {
  if (handled_)
    return false;
  handled_ = true;
  return enabled;
}
} // namespace stream_share
