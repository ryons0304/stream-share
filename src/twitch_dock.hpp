#ifndef STREAM_SHARE_TWITCH_DOCK_HPP
#define STREAM_SHARE_TWITCH_DOCK_HPP

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVersionNumber>
#include <QWidget>

namespace stream_share {
int browserPanelVersion();
bool supportedHost();
bool twitchServiceSelected();
QString twitchProfileCandidate();
QString linkedTwitchLogin();

// Reads only the visible title-input value of the matching linked account.
// The signal conveys a form value; it does not establish Twitch save state.
class TwitchDockReader final : public QObject {
  Q_OBJECT
public:
  explicit TwitchDockReader(QObject *parent = nullptr);
  void start(const QString &login);
  void cancel();
  bool busy() const { return busy_; }

signals:
  void finished(const QString &value, const QString &login);

private slots:
  void poll();
  void onTitleChanged(const QString &title);

private:
  void finish(bool success = false);
  QTimer timer_;
  QPointer<QWidget> browser_;
  QString login_;
  QString marker_;
  QString originalTitle_;
  QString candidate_;
  int attempts_ = 0;
  int waits_ = 0;
  bool busy_ = false;
};
} // namespace stream_share

#endif // STREAM_SHARE_TWITCH_DOCK_HPP
