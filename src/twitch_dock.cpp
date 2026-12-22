#include "twitch_dock.hpp"
#include "share.hpp"
#include "twitch_profile.hpp"
#include "twitch_title_script.hpp"

#include <browser-panel.hpp>
#include <obs-frontend-api.h>

#include <QDockWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLibraryInfo>
#include <QUuid>

namespace stream_share {
namespace {
constexpr int maxAttempts = 3;
constexpr int maxDockWaits = 12;

bool supportedBrowserPanel() {
  return supportedHost() && isCompatibleBrowserPanel(browserPanelVersion());
}

QDockWidget *twitchInfoDock() {
  auto *main = static_cast<QWidget *>(obs_frontend_get_main_window());
  return main ? main->findChild<QDockWidget *>(QStringLiteral("twitchInfo"))
              : nullptr;
}
} // namespace

int browserPanelVersion() {
#ifdef STREAM_SHARE_OBS_SMOKE
  const int incompatibleVersion =
      qEnvironmentVariableIntValue("STREAM_SHARE_SMOKE_INCOMPATIBLE_BROWSER");
  // Test builds may force an incompatible interface, never force compatibility.
  if (incompatibleVersion > 0 && !isCompatibleBrowserPanel(incompatibleVersion))
    return incompatibleVersion;
#endif
  return obs_browser_qcef_version();
}

bool supportedHost() {
  const uint32_t obsVersion = obs_get_version();
  const QVersionNumber runtimeObs(static_cast<int>(obsVersion >> 24),
                                  static_cast<int>((obsVersion >> 16) & 0xff),
                                  static_cast<int>(obsVersion & 0xffff));
  const QVersionNumber minimumObs(LIBOBS_API_MAJOR_VER, LIBOBS_API_MINOR_VER,
                                  LIBOBS_API_PATCH_VER);
  const QVersionNumber minimumQt(QT_VERSION_MAJOR, QT_VERSION_MINOR,
                                 QT_VERSION_PATCH);
  // The OBS loader resolves the baseline API. Qt and the browser panel
  // retain independent ABI checks.
  return runtimeObs >= minimumObs &&
         isCompatibleVersion(QLibraryInfo::version(), minimumQt);
}

bool twitchServiceSelected() {
  auto *service = obs_frontend_get_streaming_service();
  if (!service || QString::fromUtf8(obs_service_get_id(service)) !=
                      QStringLiteral("rtmp_common"))
    return false;
  auto *settings = obs_service_get_settings(service);
  if (!settings)
    return false;
  // Read only the public service selector; do not access connection
  // credentials.
  const bool twitch =
      QString::fromUtf8(obs_data_get_string(settings, "service")) ==
      QStringLiteral("Twitch");
  obs_data_release(settings);
  return twitch;
}

QString twitchProfileCandidate() {
  return supportedBrowserPanel() && twitchServiceSelected()
             ? twitchProfileLogin(obs_frontend_get_profile_config())
             : QString{};
}

QString linkedTwitchLogin() {
  // The Dock object disappears after disconnect, even if an old Name is saved.
  return twitchInfoDock() ? twitchProfileCandidate() : QString{};
}

TwitchDockReader::TwitchDockReader(QObject *parent) : QObject(parent) {
  timer_.setSingleShot(true);
  connect(&timer_, &QTimer::timeout, this, &TwitchDockReader::poll);
}

void TwitchDockReader::start(const QString &login) {
  cancel();
  login_ = login;
  busy_ = true;
  timer_.start(0);
}

void TwitchDockReader::cancel() {
  timer_.stop();
  if (browser_)
    disconnect(browser_, nullptr, this, nullptr);
  browser_.clear();
  login_.clear();
  marker_.clear();
  originalTitle_.clear();
  candidate_.clear();
  attempts_ = 0;
  waits_ = 0;
  busy_ = false;
}

void TwitchDockReader::finish(bool success) {
  const QString login = login_;
  const QString value = success ? std::move(candidate_) : QString{};
  cancel();
  emit finished(value, login);
}

void TwitchDockReader::onTitleChanged(const QString &title) {
  if (!busy_ || marker_.isEmpty() || !browser_ || sender() != browser_.data())
    return;
  auto *dock = twitchInfoDock();
  if (!dock || dock->widget() != browser_.data()) {
    finish();
    return;
  }
  if (!title.startsWith(marker_)) {
    if (!candidate_.isEmpty())
      finish(title == originalTitle_ && linkedTwitchLogin() == login_);
    return;
  }
  // A valid title and the original page title fit within this encoded bound.
  // Reject unusually large or malformed browser notifications before decoding.
  if (title.size() > 32768)
    return;
  const auto payload = title.mid(marker_.size());
  if (!payload.startsWith(QStringLiteral("title:")))
    return;
  const auto parts = QJsonDocument::fromJson(QByteArray::fromPercentEncoding(
                                                 payload.mid(6).toUtf8()))
                         .array();
  if (parts.size() != 2 || !parts.at(0).isString() || !parts.at(1).isString())
    return;
  const QString value = parts.at(0).toString();
  const QString previous = parts.at(1).toString();
  if (value.trimmed().isEmpty() || characterCount(value) > maxTitleCharacters ||
      previous.size() > 1024)
    return;
  originalTitle_ = previous;
  candidate_ = value;
}

void TwitchDockReader::poll() {
  if (!busy_)
    return;
  if (!candidate_.isEmpty() || login_.isEmpty() ||
      twitchProfileCandidate() != login_ || attempts_ >= maxAttempts) {
    finish();
    return;
  }
  auto *dock = twitchInfoDock();
  if (!dock) {
    if (++waits_ >= maxDockWaits) {
      finish();
      return;
    }
    timer_.start(1000);
    return;
  }
  auto *widget = dock->widget();
  if (!dock->isVisible() || !widget || !widget->inherits("QCefWidget")) {
    finish();
    return;
  }
  if (browser_ != widget) {
    if (browser_)
      disconnect(browser_, nullptr, this, nullptr);
    browser_ = widget;
    if (!connect(widget, SIGNAL(titleChanged(QString)), this,
                 SLOT(onTitleChanged(QString)))) {
      finish();
      return;
    }
  }
  ++attempts_;
  marker_ = QStringLiteral("STREAM_SHARE_DOCK_") +
            QUuid::createUuid().toString(QUuid::Id128) + QLatin1Char(':');
  const QString script = twitchTitleScript(login_, marker_);
  // Set the timeout before requesting JS: the title signal can be synchronous.
  timer_.start(2500);
  static_cast<QCefWidget *>(widget)->executeJavaScript(
      script.toUtf8().toStdString());
}
} // namespace stream_share
