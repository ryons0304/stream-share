#include "twitch_profile.hpp"
#include "twitch_title_script.hpp"

#include <browser-panel.hpp>
#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QCryptographicHash>
#include <QDockWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <QUuid>

OBS_DECLARE_MODULE()

namespace {
constexpr int maxAttempts = 3;

class LiveDockProbe final : public QObject {
  Q_OBJECT
public:
  explicit LiveDockProbe(QString resultPath)
      : resultPath_(std::move(resultPath)) {}

  void start() { QTimer::singleShot(1000, this, &LiveDockProbe::poll); }

private slots:
  void onTitle(const QString &title) {
    if (done_)
      return;
    if (!title.startsWith(marker_)) {
      if (captured_) {
        restored_ = title == originalTitle_;
        finish();
      }
      return;
    }
    const auto payload = title.mid(marker_.size());
    if (!payload.startsWith(QStringLiteral("title:")))
      return;
    const auto decoded =
        QByteArray::fromPercentEncoding(payload.mid(6).toUtf8());
    const auto parts = QJsonDocument::fromJson(decoded).array();
    if (parts.size() != 2 || !parts.at(0).isString() || !parts.at(1).isString())
      return;
    const QString value = parts.at(0).toString();
    originalTitle_ = parts.at(1).toString();
    if (value.isEmpty() || value.size() > 280 || originalTitle_.size() > 1024)
      return;
    const auto normalized =
        QString(value)
            .normalized(QString::NormalizationForm_KC)
            .remove(QRegularExpression(QStringLiteral("\\s+")));
    const auto hash = QCryptographicHash::hash(normalized.toUtf8(),
                                               QCryptographicHash::Sha256)
                          .toHex();
    const QByteArray expected =
        qgetenv("STREAM_SHARE_LIVE_PROBE_EXPECTED_SHA256");
    captured_ = true;
    matches_ = !expected.isEmpty() && hash == expected;
  }

private:
  void poll() {
    if (done_)
      return;
    if (captured_) {
      // If no restoration signal has arrived, fail the restoration check.
      finish();
      return;
    }
    const QString login =
        stream_share::twitchProfileLogin(obs_frontend_get_profile_config());
    channelFound_ = !login.isEmpty();
    if (!channelFound_) {
      finish();
      return;
    }
    auto *main = static_cast<QWidget *>(obs_frontend_get_main_window());
    auto *dock =
        main ? main->findChild<QDockWidget *>(QStringLiteral("twitchInfo"))
             : nullptr;
    dockFound_ = dock != nullptr;
    auto *candidate = dock ? dock->widget() : nullptr;
    if (!candidate || !candidate->inherits("QCefWidget") ||
        !dock->isVisible()) {
      if (++waits_ >= 30) {
        finish();
        return;
      }
      QTimer::singleShot(1000, this, &LiveDockProbe::poll);
      return;
    }
    dockVisible_ = true;
    if (attempts_ >= maxAttempts) {
      finish();
      return;
    }
    if (candidate != widget_) {
      if (widget_)
        QObject::disconnect(widget_, nullptr, this, nullptr);
      widget_ = candidate;
      if (!QObject::connect(candidate, SIGNAL(titleChanged(QString)), this,
                            SLOT(onTitle(QString)))) {
        finish();
        return;
      }
    }
    ++attempts_;
    marker_ = QStringLiteral("STREAM_SHARE_DOCK_PROBE_") +
              QUuid::createUuid().toString(QUuid::Id128) + QLatin1Char(':');
    // Only the visible, uniquely identified title textarea is read. The
    // document title is restored immediately after the local signal is emitted.
    // No network requests, cookie/storage accesses or form submissions occur.
    const QString script = stream_share::twitchTitleScript(login, marker_);
    // Runtime Qt type check above ensures the widget implements QCefWidget.
    static_cast<QCefWidget *>(candidate)->executeJavaScript(
        script.toUtf8().toStdString());
    QTimer::singleShot(4000, this, &LiveDockProbe::poll);
  }

  void finish() {
    if (done_)
      return;
    done_ = true;
    if (widget_)
      QObject::disconnect(widget_, nullptr, this, nullptr);
    const auto flag = [](bool value) {
      return value ? QByteArrayLiteral("YES") : QByteArrayLiteral("NO");
    };
    QByteArray result = "profile_channel=" + flag(channelFound_) + '\n' +
                        "twitch_dock=" + flag(dockFound_) + '\n' +
                        "dock_visible=" + flag(dockVisible_) + '\n' +
                        "title_form_value=" + flag(captured_) + '\n' +
                        "matches_observed_title=" + flag(matches_) + '\n' +
                        "document_title_restored=" + flag(restored_) + '\n' +
                        "attempts=" + QByteArray::number(attempts_) + '\n';
    QSaveFile file(resultPath_);
    if (file.open(QIODevice::WriteOnly) && file.write(result) == result.size())
      file.commit();
    blog(LOG_INFO, "[Stream Share live probe] completed (status only)");
  }

  QString resultPath_;
  QString marker_;
  QString originalTitle_;
  QPointer<QWidget> widget_;
  int waits_ = 0;
  int attempts_ = 0;
  bool channelFound_ = false;
  bool dockFound_ = false;
  bool dockVisible_ = false;
  bool captured_ = false;
  bool matches_ = false;
  bool restored_ = false;
  bool done_ = false;
};

QPointer<LiveDockProbe> probe;
bool callbackRegistered = false;

void eventCallback(enum obs_frontend_event event, void *) {
  if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING && probe) {
    probe->start();
  } else if (event == OBS_FRONTEND_EVENT_EXIT) {
    obs_frontend_remove_event_callback(eventCallback, nullptr);
    callbackRegistered = false;
    delete probe;
    probe.clear();
  }
}
} // namespace

bool obs_module_load() {
  const QString path = qEnvironmentVariable("STREAM_SHARE_LIVE_PROBE_RESULT");
  if (path.isEmpty())
    return false;
  probe = new LiveDockProbe(path);
  obs_frontend_add_event_callback(eventCallback, nullptr);
  callbackRegistered = true;
  return true;
}

void obs_module_unload() {
  if (callbackRegistered) {
    obs_frontend_remove_event_callback(eventCallback, nullptr);
    callbackRegistered = false;
  }
  delete probe;
}

#include "live_dock_probe.moc"
