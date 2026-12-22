#ifndef STREAM_SHARE_SHARE_HPP
#define STREAM_SHARE_SHARE_HPP

#include <QString>
#include <QUrl>
#include <QVersionNumber>

namespace stream_share {
inline constexpr qsizetype maxTitleCharacters = 140;
qsizetype characterCount(const QString &value);
QUrl twitchUrl(const QString &channel);
QString postText(const QString &title, const QString &extra, const QUrl &url);
QUrl intentUrl(const QString &text);
bool possiblyOverLimit(const QString &title, const QString &extra);
bool isCompatibleVersion(const QVersionNumber &runtime,
                         const QVersionNumber &minimum);

bool isCompatibleBrowserPanel(int version);

// A value from the editable Dock is bound to the linked channel.
class TitleChoice {
public:
  void setManual(const QString &value);
  void setDockValue(const QString &value, const QString &channel);
  void clear();
  bool fromDock() const { return fromDock_; }
  bool canPostFor(const QString &channel) const;
  const QString &value() const { return value_; }
  const QString &channel() const { return channel_; }

private:
  QString value_;
  QString channel_;
  bool fromDock_ = false;
};

class StreamStartGate {
public:
  explicit StreamStartGate(bool active = false) : handled_(active) {}
  bool started(bool enabled);
  void stopped() { handled_ = false; }

private:
  bool handled_;
};
} // namespace stream_share

#endif // STREAM_SHARE_SHARE_HPP
