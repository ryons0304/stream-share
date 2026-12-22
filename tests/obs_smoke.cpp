#include "share.hpp"
#include "twitch_dock.hpp"
#include "twitch_profile.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/bmem.h>

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QUrlQuery>

#include <functional>

#ifdef Q_OS_MACOS
#include <mach/mach.h>
#endif

#ifdef STREAM_SHARE_PANEL_PROBE
bool runBrowserPanelProbe();
#endif

namespace {
#ifdef Q_OS_MACOS
quint64 memoryFootprint() {
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO,
                reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
    return 0;
  return info.phys_footprint;
}
#endif

class UrlCapture final : public QObject {
  Q_OBJECT
public:
  QUrl url;
  int requests = 0;
public slots:
  void capture(const QUrl &value) {
    url = value;
    ++requests;
  }
};

bool waitFor(const std::function<bool()> &condition, int timeoutMs) {
  if (condition())
    return true;
  QEventLoop loop;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
    if (condition())
      loop.quit();
  });
  poll.start(50);
  QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
  loop.exec();
  return condition();
}

bool runLoopbackStreaming(const QString &ffmpeg, UrlCapture &capture,
                          const QString &expectedText) {
  // Only the disposable profile is used. Neither OBS nor FFmpeg contacts
  // Twitch.
  const auto server = QStringLiteral("rtmp://127.0.0.1:19350/live");
  auto *settings = obs_data_create();
  obs_data_set_string(settings, "server", server.toUtf8().constData());
  obs_data_set_string(settings, "key", "streamshare_test");
  auto *service = obs_service_create("rtmp_custom", "stream-share-loopback",
                                     settings, nullptr);
  obs_data_release(settings);
  if (!service)
    return false;
  obs_frontend_set_streaming_service(service);
  obs_service_release(service);

  auto *profile = obs_frontend_get_profile_config();
  config_set_bool(profile, "Output", "Reconnect", true);
  config_set_uint(profile, "Output", "RetryDelay", 2);
  config_set_uint(profile, "Output", "MaxRetries", 10);
  QProcess receiver;
  auto receiverEnvironment = QProcessEnvironment::systemEnvironment();
  receiverEnvironment.remove(QStringLiteral("MallocStackLogging"));
  receiver.setProcessEnvironment(receiverEnvironment);
  const auto startReceiver = [&] {
    receiver.start(
        ffmpeg,
        {QStringLiteral("-nostdin"), QStringLiteral("-loglevel"),
         QStringLiteral("error"), QStringLiteral("-listen"),
         QStringLiteral("1"), QStringLiteral("-timeout"), QStringLiteral("20"),
         QStringLiteral("-i"), server + QStringLiteral("/streamshare_test"),
         QStringLiteral("-c"), QStringLiteral("copy"), QStringLiteral("-f"),
         QStringLiteral("null"), QStringLiteral("-")});
    if (!receiver.waitForStarted(3000))
      return false;
    // Wait for the actual listening socket. Starting the process alone does
    // not mean FFmpeg has finished opening its server.
    const bool listening = waitFor(
        [&] {
          if (receiver.state() != QProcess::Running)
            return false;
          QProcess socketCheck;
          socketCheck.start(QStringLiteral("/usr/sbin/lsof"),
                            {QStringLiteral("-a"), QStringLiteral("-p"),
                             QString::number(receiver.processId()),
                             QStringLiteral("-iTCP:19350"),
                             QStringLiteral("-sTCP:LISTEN"),
                             QStringLiteral("-t")});
          return socketCheck.waitForFinished(1000) &&
                 socketCheck.exitCode() == 0 &&
                 !socketCheck.readAllStandardOutput().trimmed().isEmpty();
        },
        5000);
    if (!listening)
      blog(LOG_WARNING, "[Stream Share smoke] RTMP listener not ready: %s",
           receiver.readAllStandardError().constData());
    return listening;
  };
  const auto stopReceiver = [&] {
    if (receiver.state() != QProcess::NotRunning) {
      receiver.kill();
      receiver.waitForFinished(3000);
    }
  };

  capture.requests = 0;
  if (!startReceiver()) {
    stopReceiver();
    blog(LOG_ERROR, "[Stream Share smoke] loopback receiver unavailable");
    return false;
  }
  obs_frontend_streaming_start();
  const bool started = waitFor(
      [&] { return obs_frontend_streaming_active() && capture.requests > 0; },
      15000);
  const bool initialPost =
      started && capture.requests == 1 &&
      capture.url.host() == QStringLiteral("x.com") &&
      QUrlQuery(capture.url)
              .queryItemValue(QStringLiteral("text"), QUrl::FullyDecoded) ==
          expectedText;
  blog(LOG_INFO, "[Stream Share smoke] initial streaming %s, X requests %d",
       initialPost ? "PASS" : "FAIL", capture.requests);

  auto *output = obs_frontend_get_streaming_output();
  bool reconnected = false;
  if (initialPost && output) {
    stopReceiver();
    const bool disconnected =
        waitFor([&] { return obs_output_reconnecting(output); }, 12000);
    if (disconnected && startReceiver()) {
      reconnected = waitFor(
          [&] {
            return obs_frontend_streaming_active() &&
                   obs_output_active(output) &&
                   !obs_output_reconnecting(output);
          },
          15000);
    }
    // Allow any queued frontend event and resulting URL request to be handled.
    if (reconnected)
      waitFor([&] { return capture.requests > 1; }, 2000);
    blog(LOG_INFO, "[Stream Share smoke] reconnection %s, X requests %d",
         reconnected ? "PASS" : "FAIL", capture.requests);
  }
  const bool deduplicated = reconnected && capture.requests == 1;
  obs_frontend_streaming_stop();
  const bool stopped =
      waitFor([&] { return !obs_frontend_streaming_active(); }, 10000);
  stopReceiver();
  if (output)
    obs_output_release(output);
  return initialPost && deduplicated && stopped;
}
} // namespace

void runObsSmoke(QWidget *widget) {
  // Run only with an explicitly isolated OBS configuration directory.
  const auto home = qEnvironmentVariable("STREAM_SHARE_SMOKE_HOME");
  char *configPath = obs_module_config_path("settings.ini");
  const auto path = QString::fromUtf8(configPath);
  bfree(configPath);
  const auto expected = QDir(home).filePath(QStringLiteral(
      "Library/Application "
      "Support/obs-studio/plugin_config/stream-share/settings.ini"));
  if (home.isEmpty() || QDir::cleanPath(path) != QDir::cleanPath(expected)) {
    blog(LOG_ERROR, "[Stream Share smoke] isolated configuration required");
    return;
  }

  int failures = 0;
  const auto check = [&failures](bool result, const char *label) {
    if (!result) {
      ++failures;
      blog(LOG_ERROR, "[Stream Share smoke] FAIL: %s", label);
    }
  };
  // The read-only candidate must reject an actual unlinked OBS profile.
  auto *profile = obs_frontend_get_profile_config();
  check(profile != nullptr, "active profile available via public frontend API");
  check(stream_share::twitchProfileLogin(profile).isEmpty(),
        "unlinked OBS profile has no automatic channel");
  auto *dock = qobject_cast<QDockWidget *>(widget->parentWidget());
  auto *channel = widget->findChild<QLineEdit *>(QStringLiteral("channel"));
  auto *title = widget->findChild<QLineEdit *>(QStringLiteral("title"));
  auto *characterCounter =
      widget->findChild<QLabel *>(QStringLiteral("characterCounter"));
  auto *extra = widget->findChild<QPlainTextEdit *>(QStringLiteral("extra"));
  auto *clearExtra =
      widget->findChild<QToolButton *>(QStringLiteral("clearExtra"));
  auto *warning = widget->findChild<QLabel *>(QStringLiteral("warning"));
  auto *share = widget->findChild<QPushButton *>(QStringLiteral("openPost"));
  auto *twitch = widget->findChild<QPushButton *>(QStringLiteral("openTwitch"));
  auto *autoOpen = widget->findChild<QCheckBox *>(QStringLiteral("autoOpen"));
  auto *status = widget->findChild<QLabel *>(QStringLiteral("status"));
  auto *refresh =
      widget->findChild<QPushButton *>(QStringLiteral("refreshMetadata"));
  auto *scroll =
      widget->findChild<QScrollArea *>(QStringLiteral("streamShareScroll"));
  auto *channelLabel =
      widget->findChild<QLabel *>(QStringLiteral("channelLabel"));
  auto *titleLabel = widget->findChild<QLabel *>(QStringLiteral("titleLabel"));
  auto *service = widget->findChild<QLabel *>(QStringLiteral("service"));
  auto *version = widget->findChild<QLabel *>(QStringLiteral("pluginVersion"));
  auto *main = qobject_cast<QMainWindow *>(
      static_cast<QWidget *>(obs_frontend_get_main_window()));
  if (!dock || !channel || !title || !extra || !warning || !share || !twitch ||
      !autoOpen || !status || !refresh || !scroll || !main || !channelLabel ||
      !titleLabel || !service || !clearExtra || !characterCounter || !version) {
    blog(LOG_ERROR, "[Stream Share smoke] FAIL: widgets missing");
    return;
  }

  const auto locale = QString::fromUtf8(obs_get_locale());
  const auto expectedLocale = qEnvironmentVariable("STREAM_SHARE_SMOKE_LOCALE");
  check(expectedLocale.isEmpty() || locale == expectedLocale,
        "OBS applied the requested language");
  const bool japanese = locale == QStringLiteral("ja-JP");
  check(
      share->text() == (japanese ? QStringLiteral("X 投稿画面を開く")
                                 : QStringLiteral("Open X post")) &&
          twitch->text() == (japanese ? QStringLiteral("Twitch を開く")
                                      : QStringLiteral("Open Twitch")) &&
          refresh->text() ==
              (japanese ? QStringLiteral("Twitch 配信情報を更新")
                        : QStringLiteral("Refresh Twitch information")) &&
          autoOpen->text() ==
              (japanese ? QStringLiteral("配信開始時に X を開く")
                        : QStringLiteral("Open X when streaming starts")) &&
          warning->text() ==
              (japanese
                   ? QStringLiteral("X の文字数上限を超える可能性があります。")
                   : QStringLiteral("Estimated X character limit exceeded.")),
      "localized Dock controls and warning");
  check(clearExtra->text() == QStringLiteral("×") &&
            clearExtra->toolTip() ==
                (japanese ? QStringLiteral("追加テキストをすべて消去")
                          : QStringLiteral("Clear extra text")) &&
            clearExtra->accessibleName() == clearExtra->toolTip(),
        "localized clear extra button");
  blog(LOG_INFO, "[Stream Share smoke] OBS locale %s, expected UI %s",
       locale.toUtf8().constData(), japanese ? "Japanese" : "English");

  const auto settleLayout = [] {
    QEventLoop loop;
    QTimer::singleShot(300, &loop, &QEventLoop::quit);
    loop.exec();
  };
  dock->setFloating(true);
  dock->show();
  settleLayout();
  dock->resize(320, 420);
  dock->move(100, 100);
  settleLayout();
  check(dock->isVisible() && widget->isVisible() && dock->isFloating(),
        "dock visible/floating");
  const bool reloadWarning =
      qEnvironmentVariableIsSet("STREAM_SHARE_SMOKE_RELOAD");
  auto *notice =
      widget->findChild<QWidget *>(QStringLiteral("compatibilityNotice"));
  const bool expectNotice = !stream_share::isCompatibleBrowserPanel(
                                stream_share::browserPanelVersion()) &&
                            !reloadWarning;
  check((notice != nullptr) == expectNotice,
        "compatibility notice appears only when needed and not dismissed");
  if (notice) {
    auto *dismiss = notice->findChild<QToolButton *>(
        QStringLiteral("dismissCompatibilityWarning"));
    check(dismiss && dismiss->text() ==
                         (japanese ? QStringLiteral("次回から表示しない")
                                   : QStringLiteral("Don't show again")),
          "localized compatibility dismissal");
    if (dismiss) {
      dismiss->click();
      check(notice->isHidden(), "compatibility warning dismissed");
      settleLayout();
    }
  }
  qunsetenv("STREAM_SHARE_SMOKE_INCOMPATIBLE_BROWSER");
  check(stream_share::isCompatibleBrowserPanel(
            stream_share::browserPanelVersion()),
        "real browser interface is supported after simulation");
  check(!widget->findChild<QCheckBox *>(QStringLiteral("confirmTitle")),
        "no title confirmation checkbox");
  check(widget->findChildren<QPushButton *>().size() == 3 &&
            !widget->findChild<QLabel *>(QStringLiteral("titleState")),
        "only the requested buttons and no separate title status label");
  check(share->geometry().center().y() == twitch->geometry().center().y() &&
            titleLabel->geometry().center().y() ==
                refresh->geometry().center().y() &&
            !scroll->isAncestorOf(service),
        "sharing buttons and title refresh use single rows, account in footer");
  check(!channelLabel->isHidden() && !channel->isHidden(),
        "manual channel visible for an unlinked profile");
  check(characterCounter->geometry().top() > extra->geometry().bottom() &&
            characterCounter->alignment().testFlag(Qt::AlignRight),
        "character counter below extra text and right aligned");
  check(version->text() == QStringLiteral("v" STREAM_SHARE_VERSION) &&
            version->geometry().left() > service->geometry().right() &&
            version->geometry().bottom() ==
                (status->isHidden() ? service : status)->geometry().bottom() &&
            !scroll->isAncestorOf(version),
        "plugin version is displayed at the bottom right of the footer");
  check(extra->minimumHeight() == extra->maximumHeight() &&
            extra->height() >= 3 * extra->fontMetrics().lineSpacing() &&
            extra->height() < 5 * extra->fontMetrics().lineSpacing(),
        "extra text editor is approximately three lines high");
  const auto clearInsideEditor = [&] {
    const QRect buttonRect(clearExtra->mapTo(extra, QPoint()),
                           clearExtra->size());
    const QRect viewportRect = extra->viewport()->geometry();
    return extra->isAncestorOf(clearExtra) &&
           extra->rect().contains(buttonRect) &&
           buttonRect.left() > viewportRect.right() &&
           buttonRect.top() >= viewportRect.top() &&
           buttonRect.top() <= viewportRect.top() + 4 &&
           extra->childAt(buttonRect.center()) == clearExtra;
  };
  check(clearInsideEditor(), "clear button inside top-right of text editor");
  dock->resize(400, 420);
  settleLayout();
  check(clearInsideEditor(), "clear button follows editor width");
  check(dock->width() >= 320 && dock->height() >= 420, "dock resized");
  check(dock->pos() == QPoint(100, 100), "floating dock moved");
  const auto shareVisible = [&] {
    return share->isVisible() &&
           widget->rect().contains(
               QRect(share->mapTo(widget, QPoint()), share->size())) &&
           version->isVisible() &&
           widget->rect().contains(
               QRect(version->mapTo(widget, QPoint()), version->size()));
  };
  dock->resize(320, 300);
  settleLayout();
  check(dock->height() <= 320 && shareVisible(),
        "compact floating dock keeps share action visible");
  // Check the geometry of the linked-account layout without changing OBS's
  // profile.
  const bool hadStatus = !status->isHidden();
  channelLabel->hide();
  channel->hide();
  status->hide();
  settleLayout();
  check(scroll->verticalScrollBar()->maximum() == 0 &&
            scroll->horizontalScrollBar()->maximum() == 0 && shareVisible() &&
            scroll->viewport()->rect().contains(
                QRect(clearExtra->mapTo(scroll->viewport(), QPoint()),
                      clearExtra->size())),
        "all linked-account fields fit a 320 by 300 dock");
  channelLabel->show();
  channel->show();
  status->setVisible(hadStatus);
  dock->resize(320, 230);
  settleLayout();
  check(scroll->verticalScrollBar()->maximum() > 0 && shareVisible(),
        "smaller dock can scroll without hiding share action");
  scroll->ensureWidgetVisible(extra);
  settleLayout();
  check(scroll->verticalScrollBar()->value() > 0 && shareVisible(),
        "extra text reachable without hiding share action");
  dock->setFloating(false);
  main->addDockWidget(Qt::BottomDockWidgetArea, dock);
  main->resizeDocks({dock}, {300}, Qt::Vertical);
  settleLayout();
  check(!dock->isFloating(), "dock reattached");
  check(dock->height() <= 330 && shareVisible(),
        "bottom dock fits compact footer");
  dock->hide();
  settleLayout();
  check(!dock->isVisible(), "dock hidden");
  dock->show();
  settleLayout();
  check(dock->isVisible(), "dock shown again");

  const QString sampleExtra = QStringLiteral("テスト\n#DJ 🎧 & 50%+");
  const QString sampleTitle = QStringLiteral("配信 🎵 & test");
  // The production reader must terminate cleanly when there is no Twitch link.
  stream_share::TwitchDockReader unavailable;
  QEventLoop unavailableLoop;
  bool unavailableReturned = false;
  QObject::connect(&unavailable, &stream_share::TwitchDockReader::finished,
                   &unavailableLoop,
                   [&](const QString &value, const QString &) {
                     unavailableReturned = value.isEmpty();
                     unavailableLoop.quit();
                   });
  unavailable.start(QStringLiteral("streamshare_test"));
  QTimer::singleShot(2000, &unavailableLoop, &QEventLoop::quit);
  unavailableLoop.exec();
  check(unavailableReturned && !unavailable.busy(),
        "no linked account returns unavailable");
  const bool reload = qEnvironmentVariableIsSet("STREAM_SHARE_SMOKE_RELOAD");
  if (reload) {
    check(channel->text() == QStringLiteral("streamshare_test"),
          "channel restored");
    check(extra->toPlainText() == sampleExtra, "extra restored");
    check(clearExtra->isEnabled(), "clear enabled for restored text");
    check(autoOpen->isChecked(), "auto-open restored");
    check(title->text().isEmpty(), "manual title not reused after restart");
  } else {
    check(!autoOpen->isChecked(), "default auto-open off");
    check(!clearExtra->isEnabled(), "clear disabled for empty extra text");
  }

  const auto counterText = [](int totalCount) {
    return QStringLiteral("%1/140").arg(totalCount);
  };
  if (reload)
    check(characterCounter->text() == counterText(16),
          "counter reflects restored extra text");
  title->clear();
  extra->clear();
  check(characterCounter->text() == counterText(0), "empty counter");
  title->insert(QString(140, QChar(0x3042)));
  title->insert(QStringLiteral("a"));
  check(title->text() == QString(140, QChar(0x3042)) &&
            characterCounter->text() == counterText(140),
        "140-character Japanese title enforced");
  title->clear();
  QString emojiTitle;
  for (int i = 0; i < 140; ++i)
    emojiTitle += QStringLiteral("🎧");
  title->insert(emojiTitle);
  title->insert(QStringLiteral("🎧"));
  check(title->text() == emojiTitle &&
            characterCounter->text() == counterText(140),
        "140-character emoji title enforced without splitting emoji");
  extra->setPlainText(QStringLiteral("追記\n🎧"));
  check(characterCounter->text() == counterText(144),
        "counter includes extra text, emoji and line breaks");
  clearExtra->click();
  check(characterCounter->text() == counterText(140),
        "clearing extra text updates counter");
  title->clear();
  check(characterCounter->text() == counterText(0),
        "clearing title resets counter");

  UrlCapture capture;
  QDesktopServices::setUrlHandler(QStringLiteral("https"), &capture, "capture");
  channel->clear();
  check(!refresh->isEnabled() && !share->isEnabled() && !twitch->isEnabled(),
        "all three actions unavailable without a Twitch account or channel");
  check(channel->placeholderText() ==
            (japanese ? QStringLiteral("ここにチャンネルIDを入力")
                      : QStringLiteral("Enter your Twitch username")),
        "localized manual channel placeholder");
  channel->setText(QStringLiteral("invalid/name"));
  title->setText(sampleTitle);
  share->click();
  twitch->click();
  check(capture.url.isEmpty() && !share->isEnabled() && !twitch->isEnabled() &&
            channel->toolTip() ==
                (japanese
                     ? QStringLiteral(
                           "有効な Twitch ログイン名を入力してください。")
                     : QStringLiteral("Enter a valid Twitch channel login.")),
        "invalid channel blocked with localized error");
  channel->setText(QStringLiteral("streamshare_test"));
  check(share->isEnabled() && twitch->isEnabled() && !refresh->isEnabled(),
        "valid manual channel enables sharing without Twitch linkage");
  title->clear();
  extra->clear();
  share->click();
  const QString viewingUrl =
      QStringLiteral("https://www.twitch.tv/streamshare_test");
  check(capture.requests == 1 && !share->isEnabled() &&
            capture.url.host() == QStringLiteral("x.com") &&
            QUrlQuery(capture.url)
                    .queryItemValue(QStringLiteral("text"),
                                    QUrl::FullyDecoded) == viewingUrl,
        "URL-only post with empty title and extra text");
  check(waitFor([&] { return share->isEnabled(); }, 4000),
        "share re-enabled after URL-only post");
  extra->setPlainText(sampleExtra);
  share->click();
  check(
      capture.requests == 2 &&
          QUrlQuery(capture.url)
                  .queryItemValue(QStringLiteral("text"), QUrl::FullyDecoded) ==
              sampleExtra + QStringLiteral("\n\n") + viewingUrl,
      "extra text and URL without title");
  check(waitFor([&] { return share->isEnabled(); }, 4000),
        "share re-enabled after extra-text-only post");
  title->setText(sampleTitle);
  refresh->click();
  check(title->text() == sampleTitle && !refresh->isEnabled(),
        "unlinked refresh unavailable and manual title preserved");
  capture.requests = 0;
  QElapsedTimer cooldownElapsed;
  cooldownElapsed.start();
  share->click();
  const QString expectedText =
      sampleTitle + QStringLiteral("\n\n") + sampleExtra +
      QStringLiteral("\n\nhttps://www.twitch.tv/streamshare_test");
  check(!share->isEnabled() && capture.requests == 1 &&
            capture.url.host() == QStringLiteral("x.com") &&
            QUrlQuery(capture.url)
                    .queryItemValue(QStringLiteral("text"),
                                    QUrl::FullyDecoded) == expectedText,
        "X button request and encoded text");
  for (int i = 0; i < 10; ++i)
    share->click();
  check(capture.requests == 1, "rapid X clicks ignored");
  twitch->click();
  check(!twitch->isEnabled() && capture.requests == 2 &&
            capture.url.toString() ==
                QStringLiteral("https://www.twitch.tv/streamshare_test"),
        "Twitch button request");
  for (int i = 0; i < 10; ++i)
    twitch->click();
  check(capture.requests == 2, "rapid Twitch clicks ignored");
  channel->clear();
  check(!share->isEnabled() && !twitch->isEnabled(),
        "clearing channel disables actions");
  channel->setText(QStringLiteral("streamshare_test"));
  check(!share->isEnabled() && !twitch->isEnabled(),
        "re-entering channel preserves cooldown");
  check(waitFor([&] { return share->isEnabled() && twitch->isEnabled(); },
                4000) &&
            cooldownElapsed.elapsed() >= 3000 && !refresh->isEnabled(),
        "browser buttons restored after three seconds while refresh stays "
        "disabled");
  share->click();
  twitch->click();
  check(capture.requests == 4, "both browser buttons usable after cooldown");
  const QString longExtra =
      sampleExtra + QStringLiteral("\n") + QString(280, QChar('a'));
  extra->setPlainText(longExtra);
  settleLayout();
  check(!warning->isHidden(), "long text warning");
  check(clearExtra->isEnabled(), "clear enabled for multiline text");
  check(extra->verticalScrollBar()->maximum() > 0 && clearInsideEditor(),
        "clear button stays inside editor alongside its scrollbar");
  clearExtra->click();
  check(extra->toPlainText().isEmpty() && !clearExtra->isEnabled() &&
            warning->isHidden(),
        "one click clears entire extra text and warning");
  QSettings clearedSettings(path, QSettings::IniFormat);
  check(clearedSettings.contains(QStringLiteral("extra")) &&
            clearedSettings.value(QStringLiteral("extra")).toString().isEmpty(),
        "cleared extra text persisted");
  extra->undo();
  check(extra->toPlainText() == longExtra && clearExtra->isEnabled(),
        "clear can be undone");
  extra->setPlainText(sampleExtra);
  settleLayout();
  check(clearInsideEditor(),
        "clear button stays inside editor after scrollbar hides");
  check(warning->isHidden(), "short text warning clears");

  // Simulate linking and unlinking the account in an isolated OBS profile.
  // A missing Dock during a pending read exercises its production timeout.
  check(
      waitFor([&] { return share->isEnabled() && twitch->isEnabled(); }, 4000),
      "browser buttons restored after second click");
  if (!stream_share::twitchServiceSelected()) {
    auto *serviceSettings = obs_data_create();
    obs_data_set_string(serviceSettings, "service", "Twitch");
    auto *testService = obs_service_create(
        "rtmp_common", "stream-share-cooldown", serviceSettings, nullptr);
    obs_data_release(serviceSettings);
    if (testService) {
      obs_frontend_set_streaming_service(testService);
      obs_service_release(testService);
    }
  }
  config_set_string(profile, "Auth", "Type", "Twitch");
  config_set_string(profile, "Twitch", "Name", "streamshare_test");
  qputenv("STREAM_SHARE_SMOKE_INCOMPATIBLE_BROWSER", "4");
  check(stream_share::twitchProfileCandidate().isEmpty(),
        "incompatible browser interface prevents automatic account retrieval");
  qunsetenv("STREAM_SHARE_SMOKE_INCOMPATIBLE_BROWSER");
  check(stream_share::twitchProfileCandidate() ==
                QStringLiteral("streamshare_test") &&
            stream_share::linkedTwitchLogin().isEmpty(),
        "disposable profile simulates waiting for Twitch Dock");
  channel->clear();
  QDockWidget simulatedTwitchDock(main);
  simulatedTwitchDock.setObjectName(QStringLiteral("twitchInfo"));
  check(waitFor(
            [&] {
              return refresh->isEnabled() && share->isEnabled() &&
                     twitch->isEnabled();
            },
            2500),
        "linked account enables all actions without a manual channel");
  check(channel->isHidden(), "linked account hides manual channel");
  channel->setText(QStringLiteral("streamshare_test"));
  refresh->click();
  int repeatedRefreshClicks = 0;
  const auto refreshCounter = QObject::connect(
      refresh, &QPushButton::clicked, widget, [&] { ++repeatedRefreshClicks; });
  for (int i = 0; i < 10; ++i)
    refresh->click();
  check(repeatedRefreshClicks == 0, "rapid refresh clicks ignored");
  QObject::disconnect(refreshCounter);
  simulatedTwitchDock.setObjectName(QStringLiteral("disconnectedTwitchInfo"));
  check(!refresh->isEnabled() && !share->isEnabled() && twitch->isEnabled(),
        "refresh and X disabled while metadata read is pending");
  check(!waitFor([&] { return refresh->isEnabled() || share->isEnabled(); },
                 3500),
        "pending metadata read keeps buttons disabled after cooldown");
  check(waitFor([&] { return share->isEnabled(); }, 15000),
        "X restored after metadata read times out");
  check(!refresh->isEnabled() && !channel->isHidden(),
        "refresh stays disabled after account disconnect");
  simulatedTwitchDock.setObjectName(QStringLiteral("twitchInfo"));
  check(waitFor([&] { return refresh->isEnabled(); }, 2500),
        "refresh restored when account reconnects");
  refresh->click();
  title->setText(sampleTitle + QStringLiteral(" "));
  title->setText(sampleTitle);
  check(!refresh->isEnabled() && share->isEnabled(),
        "cancelled read restores X but preserves refresh cooldown");
  check(waitFor([&] { return refresh->isEnabled(); }, 4000),
        "refresh restored after cancellation cooldown");
  config_remove_value(profile, "Auth", "Type");
  config_remove_value(profile, "Twitch", "Name");
  check(waitFor([&] { return !refresh->isEnabled() && !channel->isHidden(); },
                2500),
        "refresh disabled again after unlinking");
  if (qEnvironmentVariableIsSet("STREAM_SHARE_SMOKE_STRESS")) {
    // A separate registered Dock and a deliberate duplicate ID exercise the
    // same public API that other plugins use.
    QPointer<QWidget> neighbor = new QWidget;
    const bool neighborAdded = obs_frontend_add_dock_by_id(
        "stream-share-test-neighbor", "Neighbor test", neighbor);
    check(neighborAdded, "independent plugin Dock registered");
    if (!neighborAdded)
      delete neighbor.data();
    auto *duplicate = new QWidget;
    const bool duplicateAdded = obs_frontend_add_dock_by_id(
        "stream-share", "Duplicate test", duplicate);
    check(!duplicateAdded, "duplicate Dock ID rejected by OBS");
    if (!duplicateAdded)
      delete duplicate;

    int lateReadCallbacks = 0;
    const auto initialRequests = capture.requests;
    const auto originalChildren = widget->findChildren<QObject *>().size();
    for (int batch = 0; batch < 4; ++batch) {
      for (int i = 0; i < 100; ++i) {
        stream_share::TwitchDockReader reader;
        QObject::connect(&reader, &stream_share::TwitchDockReader::finished,
                         widget, [&] { ++lateReadCallbacks; });
        reader.start(QStringLiteral("streamshare_test"));
        reader.cancel();
        // Destruction while an asynchronous read is scheduled.
        reader.start(QStringLiteral("streamshare_test"));
        channel->setText(QStringLiteral("invalid/name"));
        share->click();
        twitch->click();
        channel->setText(QStringLiteral("streamshare_test"));
        title->setText(sampleTitle + QString::number(i));
        extra->setPlainText(sampleExtra + QString::number(i));
      }
      title->setText(sampleTitle);
      extra->setPlainText(sampleExtra);
      dock->hide();
      dock->show();
      settleLayout();
#ifdef Q_OS_MACOS
      blog(LOG_INFO, "[Stream Share smoke] stress batch %d footprint %llu KiB",
           batch + 1,
           static_cast<unsigned long long>(memoryFootprint() / 1024));
#endif
    }
    check(lateReadCallbacks == 0 && capture.requests == initialRequests,
          "cancelled and destroyed readers never generate a late request");
    check(widget->findChildren<QObject *>().size() == originalChildren,
          "no accumulated Dock child objects after 400 interaction cycles");
    check(neighbor && neighbor->parentWidget() &&
              neighbor->parentWidget() != widget,
          "independent Dock survives repeated Stream Share operations");
    if (neighborAdded)
      obs_frontend_remove_dock("stream-share-test-neighbor");
    check(neighbor.isNull(), "independent Dock released through frontend API");
    extra->setPlainText(QString(65536, QChar('a')));
    check(!warning->isHidden(), "large text input warns without crashing");
    clearExtra->click();
    check(extra->toPlainText().isEmpty(), "large text cleared");
    extra->setPlainText(sampleExtra);
  }
  autoOpen->setChecked(true);
  const auto ffmpeg = qEnvironmentVariable("STREAM_SHARE_SMOKE_RTMP_FFMPEG");
  if (!reload && !ffmpeg.isEmpty())
    check(runLoopbackStreaming(ffmpeg, capture, expectedText),
          "actual output start and reconnect browser request count");
  QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
  QSettings settings(path, QSettings::IniFormat);
  check(settings.value(QStringLiteral("channel")).toString() ==
                channel->text() &&
            settings.value(QStringLiteral("extra")).toString() == sampleExtra &&
            settings.value(QStringLiteral("autoOpen")).toBool(),
        "settings written");
  if (reload && qEnvironmentVariableIsSet("STREAM_SHARE_SMOKE_EXIT_PENDING")) {
    // Disposable profile only. Leave a read in progress at process exit.
    config_set_string(profile, "Auth", "Type", "Twitch");
    config_set_string(profile, "Twitch", "Name", "streamshare_test");
    simulatedTwitchDock.setObjectName(QStringLiteral("twitchInfo"));
    check(waitFor([&] { return refresh->isEnabled(); }, 2500),
          "refresh enabled for shutdown test");
    refresh->click();
    simulatedTwitchDock.setObjectName(QStringLiteral("disconnectedTwitchInfo"));
    check(!share->isEnabled(), "pending metadata read before shutdown");
  }
#ifdef STREAM_SHARE_PANEL_PROBE
  check(runBrowserPanelProbe(), "local browser panel title/form probe");
#endif
  if (failures == 0)
    blog(LOG_INFO, "[Stream Share smoke] PASS (reload=%d)", reload);
  else
    blog(LOG_ERROR, "[Stream Share smoke] FAIL (%d checks)", failures);
}

#include "obs_smoke.moc"
