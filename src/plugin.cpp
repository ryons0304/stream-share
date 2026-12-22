#include "share.hpp"
#include "twitch_dock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/bmem.h>

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QValidator>
#include <QtMath>

#ifdef STREAM_SHARE_OBS_SMOKE
void runObsSmoke(QWidget *widget);
#endif

#include <cstdint>
#include <memory>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("stream-share", "en-US")

namespace {
constexpr char dockId[] = "stream-share";

QString text(const char *key) {
  return QString::fromUtf8(obs_module_text(key));
}

class TitleValidator final : public QValidator {
public:
  using QValidator::QValidator;

  State validate(QString &input, int &) const override {
    return stream_share::characterCount(input) <=
                   stream_share::maxTitleCharacters
               ? Acceptable
               : Invalid;
  }
};

class CooldownButton final : public QPushButton {
public:
  CooldownButton(const QString &label, QWidget *parent)
      : QPushButton(label, parent) {
    cooldown_.setSingleShot(true);
    cooldown_.setTimerType(Qt::PreciseTimer);
    cooldown_.setInterval(3000);
    connect(&cooldown_, &QTimer::timeout, this, [this] { updateEnabled(); });
    connect(this, &QPushButton::clicked, this, [this] {
      cooldown_.start();
      updateEnabled();
    });
  }

  void setBusy(bool busy) {
    busy_ = busy;
    updateEnabled();
  }

  void setAvailable(bool available) {
    available_ = available;
    updateEnabled();
  }

private:
  void updateEnabled() {
    setEnabled(available_ && !busy_ && !cooldown_.isActive());
  }

  QTimer cooldown_;
  bool busy_ = false;
  bool available_ = true;
};

class ExtraTextEdit final : public QPlainTextEdit {
public:
  explicit ExtraTextEdit(QWidget *parent)
      : QPlainTextEdit(parent), clearButton_(new QToolButton(this)) {
    clearButton_->setObjectName(QStringLiteral("clearExtra"));
    clearButton_->setText(QStringLiteral("×"));
    clearButton_->setAutoRaise(true);
    clearButton_->setToolTip(text("ClearExtra"));
    clearButton_->setAccessibleName(text("ClearExtra"));
    clearButton_->setFixedSize(clearButton_->sizeHint());
    setViewportMargins(0, 0, clearButton_->width() + 2 * buttonInset, 0);
    clearButton_->setEnabled(false);
    connect(clearButton_, &QToolButton::clicked, this, [this] {
      auto cursor = textCursor();
      cursor.select(QTextCursor::Document);
      cursor.removeSelectedText();
      setTextCursor(cursor);
      setFocus();
    });
    connect(this, &QPlainTextEdit::textChanged, this,
            [this] { clearButton_->setEnabled(!document()->isEmpty()); });
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QPlainTextEdit::resizeEvent(event);
    const auto area = viewport()->geometry();
    clearButton_->move(area.right() + 1 + buttonInset,
                       area.top() + buttonInset);
    clearButton_->raise();
  }

private:
  static constexpr int buttonInset = 2;
  QToolButton *clearButton_;
};

class ShareDock final : public QWidget {
public:
  ShareDock() : reader_(new stream_share::TwitchDockReader(this)) {
    setObjectName(QStringLiteral("streamShareContent"));
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setObjectName(QStringLiteral("streamShareScroll"));
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    auto *form = new QWidget;
    auto *layout = new QVBoxLayout(form);
    formLayout_ = layout;
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(4);
    channelLabel_ = new QLabel(text("ChannelLabel"), form);
    channelLabel_->setObjectName(QStringLiteral("channelLabel"));
    channel_ = new QLineEdit(form);
    channel_->setObjectName(QStringLiteral("channel"));
    channel_->setPlaceholderText(text("ChannelPlaceholder"));
    channelLabel_->setBuddy(channel_);
    layout->addWidget(channelLabel_);
    layout->addWidget(channel_);

    auto *titleLabel = new QLabel(text("TitleLabel"), form);
    titleLabel->setObjectName(QStringLiteral("titleLabel"));
    refresh_ = new CooldownButton(text("RefreshTwitch"), form);
    refresh_->setObjectName(QStringLiteral("refreshMetadata"));
    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(6);
    titleRow->addWidget(titleLabel);
    titleRow->addStretch();
    titleRow->addWidget(refresh_);
    title_ = new QLineEdit(form);
    title_->setObjectName(QStringLiteral("title"));
    title_->setPlaceholderText(text("TitlePlaceholder"));
    title_->setValidator(new TitleValidator(title_));
    titleLabel->setBuddy(title_);
    layout->addLayout(titleRow);
    layout->addWidget(title_);
    auto *extraLabel = new QLabel(text("ExtraLabel"), form);
    extra_ = new ExtraTextEdit(form);
    extra_->setObjectName(QStringLiteral("extra"));
    extra_->setFixedHeight(3 * extra_->fontMetrics().lineSpacing() +
                           2 * extra_->frameWidth() +
                           qCeil(2 * extra_->document()->documentMargin()));
    extraLabel->setBuddy(extra_);
    layout->addWidget(extraLabel);
    layout->addWidget(extra_);
    characterCounter_ = new QLabel(form);
    characterCounter_->setObjectName(QStringLiteral("characterCounter"));
    characterCounter_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(characterCounter_);
    layout->addStretch();
    scrollArea->setWidget(form);
    outerLayout->addWidget(scrollArea, 1);

    // Keep sharing controls accessible when the metadata form is scrolled.
    auto *actions = new QWidget(this);
    auto *actionLayout = new QVBoxLayout(actions);
    actionLayout->setContentsMargins(6, 2, 6, 4);
    actionLayout->setSpacing(4);
    warning_ = new QLabel(text("CharacterLimitWarning"), actions);
    warning_->setObjectName(QStringLiteral("warning"));
    warning_->setWordWrap(true);
    actionLayout->addWidget(warning_);
    share_ = new CooldownButton(text("OpenXPost"), actions);
    share_->setObjectName(QStringLiteral("openPost"));
    auto *links = new QHBoxLayout;
    links->setSpacing(6);
    open_ = new CooldownButton(text("OpenTwitch"), actions);
    open_->setObjectName(QStringLiteral("openTwitch"));
    links->addWidget(share_, 1);
    links->addWidget(open_, 1);
    actionLayout->addLayout(links);
    autoOpen_ = new QCheckBox(text("AutoOpenX"), actions);
    autoOpen_->setObjectName(QStringLiteral("autoOpen"));
    actionLayout->addWidget(autoOpen_);
    service_ = new QLabel(actions);
    service_->setObjectName(QStringLiteral("service"));
    service_->setWordWrap(true);
    service_->setTextFormat(Qt::PlainText);
    status_ = new QLabel(actions);
    status_->setObjectName(QStringLiteral("status"));
    status_->setWordWrap(true);
    status_->hide();
    auto *version =
        new QLabel(QStringLiteral("v" STREAM_SHARE_VERSION), actions);
    version->setObjectName(QStringLiteral("pluginVersion"));
    auto *footerInfo = new QVBoxLayout;
    footerInfo->setSpacing(actionLayout->spacing());
    footerInfo->addWidget(service_);
    footerInfo->addWidget(status_);
    auto *footer = new QHBoxLayout;
    footer->addLayout(footerInfo, 1);
    footer->addWidget(version, 0, Qt::AlignRight | Qt::AlignBottom);
    actionLayout->addLayout(footer);
    outerLayout->addWidget(actions);

    restoreSettings();
    updateTitleTooltip();
    updateWarning();
    connect(reader_, &stream_share::TwitchDockReader::finished, this,
            &ShareDock::metadataReceived);
    connect(refresh_, &QPushButton::clicked, this, &ShareDock::refreshMetadata);
    connect(share_, &QPushButton::clicked, this, [this] { openPost(false); });
    connect(open_, &QPushButton::clicked, this, [this] {
      const auto url = channelUrl();
      if (!url.isEmpty())
        openUrl(url);
    });
    connect(channel_, &QLineEdit::textChanged, this, [this] {
      cancelRead();
      if (titleChoice_.fromDock())
        clearTitle();
      refreshService();
      saveSettings();
    });
    connect(title_, &QLineEdit::textChanged, this,
            [this](const QString &value) {
              cancelRead();
              titleChoice_.setManual(value);
              updateTitleTooltip();
              updateWarning();
            });
    connect(extra_, &QPlainTextEdit::textChanged, this, [this] {
      updateWarning();
      saveSettings();
    });
    connect(autoOpen_, &QCheckBox::toggled, this, &ShareDock::saveSettings);
    // OBS exposes no dedicated event for changes to its Twitch account link.
    connect(&connectionTimer_, &QTimer::timeout, this,
            [this] { refreshService(); });
    connectionTimer_.start(1000);
  }

  void showCompatibilityWarning() {
    const int version = stream_share::browserPanelVersion();
    if (stream_share::isCompatibleBrowserPanel(version))
      return;

    const auto warningKey =
        QStringLiteral("browserCompatibilityWarningDismissed/") +
        QString::number(version);
    if (settings_ && settings_->value(warningKey, false).toBool())
      return;

    auto *notice = new QWidget(formLayout_->parentWidget());
    notice->setObjectName(QStringLiteral("compatibilityNotice"));
    auto *noticeLayout = new QVBoxLayout(notice);
    noticeLayout->setContentsMargins(0, 0, 0, 0);
    auto *message =
        new QLabel(version > 0 ? text("CompatibilityWarning").arg(version)
                               : text("BrowserCompatibilityUnavailable"),
                   notice);
    message->setWordWrap(true);
    noticeLayout->addWidget(message);
    auto *dismiss = new QToolButton(notice);
    dismiss->setObjectName(QStringLiteral("dismissCompatibilityWarning"));
    dismiss->setText(text("DismissCompatibilityWarning"));
    noticeLayout->addWidget(dismiss, 0, Qt::AlignRight);
    formLayout_->insertWidget(0, notice);
    connect(dismiss, &QToolButton::clicked, this, [this, notice, warningKey] {
      if (settings_) {
        settings_->setValue(warningKey, true);
        settings_->sync();
        if (settings_->status() != QSettings::NoError)
          setStatus(text("SettingsSaveFailed"));
      }
      notice->hide();
    });
  }

  void prepareShutdown() {
    shuttingDown_ = true;
    connectionTimer_.stop();
    if (reader_->busy())
      blog(LOG_INFO,
           "[Stream Share] Pending metadata request cancelled on shutdown");
    reader_->cancel();
    purpose_ = ReadPurpose::None;
    refresh_->setAvailable(false);
    share_->setAvailable(false);
    open_->setAvailable(false);
  }

  bool shuttingDown() const { return shuttingDown_; }

  QString refreshService() {
    if (shuttingDown_)
      return {};
    const QString login = stream_share::linkedTwitchLogin();
    QString message;
    if (login.isEmpty()) {
      message = stream_share::twitchServiceSelected()
                    ? text("TwitchNoAccount")
                    : text("TwitchServiceUnavailable");
    } else {
      message = text("LinkedAccount").arg(login);
    }
    if (service_->text() != message) {
      channelLabel_->setVisible(login.isEmpty());
      channel_->setVisible(login.isEmpty());
      refresh_->setAvailable(!login.isEmpty());
      service_->setText(message);
      if (titleChoice_.fromDock() && titleChoice_.channel() != login)
        clearTitle();
    }
    refresh_->setToolTip(login.isEmpty() ? autoTitleUnavailableMessage()
                                         : QString{});
    const bool validChannel =
        !stream_share::twitchUrl(login.isEmpty() ? channel_->text() : login)
             .isEmpty();
    share_->setAvailable(validChannel);
    open_->setAvailable(validChannel);
    channel_->setToolTip(!validChannel && !channel_->text().trimmed().isEmpty()
                             ? text("InvalidChannel")
                             : QString{});
    return login;
  }

  void refreshMetadata() {
    cancelRead();
    refreshService();
    const QString candidate = stream_share::twitchProfileCandidate();
    if (candidate.isEmpty()) {
      if (titleChoice_.fromDock())
        clearTitle();
      setStatus(autoTitleUnavailableMessage());
      return;
    }
    beginRead(candidate, ReadPurpose::Refresh);
  }

  void profileChanging() {
    cancelRead();
    clearTitle();
  }

  void streamingStarted() {
    if (gate_.started(autoOpen_->isChecked()))
      openPost(true);
  }
  void streamingStopped() {
    gate_.stopped();
    if (purpose_ == ReadPurpose::AutomaticPost)
      cancelRead();
  }
  void streamingInitialized() {
    gate_ = stream_share::StreamStartGate(obs_frontend_streaming_active());
  }

  void saveSettings() {
    if (!settings_)
      return;
    settings_->setValue(QStringLiteral("channel"), channel_->text());
    settings_->setValue(QStringLiteral("extra"), extra_->toPlainText());
    settings_->setValue(QStringLiteral("autoOpen"), autoOpen_->isChecked());
    settings_->sync();
    if (settings_->status() != QSettings::NoError)
      setStatus(text("SettingsSaveFailed"));
  }

private:
  enum class ReadPurpose : std::uint8_t {
    None,
    Refresh,
    ManualPost,
    AutomaticPost
  };

  QString autoTitleUnavailableMessage() const {
    return stream_share::isCompatibleBrowserPanel(
               stream_share::browserPanelVersion())
               ? text("AutoTitleUnavailable")
               : text("BrowserCompatibilityUnavailable");
  }

  void cancelRead() {
    reader_->cancel();
    purpose_ = ReadPurpose::None;
    setReading(false);
  }

  void setReading(bool reading) {
    refresh_->setBusy(reading);
    share_->setBusy(reading);
  }

  void clearTitle() {
    titleChoice_.clear();
    const QSignalBlocker blocker(title_);
    title_->clear();
    updateTitleTooltip();
    updateWarning();
  }

  void updateTitleTooltip() {
    title_->setToolTip(titleChoice_.fromDock() ? text("TitleTooltip")
                                               : QString{});
  }

  void setStatus(const QString &message) {
    status_->setText(message);
    status_->setVisible(!message.isEmpty());
  }

  void beginRead(const QString &login, ReadPurpose purpose) {
    purpose_ = purpose;
    setReading(true);
    setStatus(text("ReadingDock"));
    reader_->start(login);
  }

  void metadataReceived(const QString &value, const QString &login) {
    const ReadPurpose purpose = purpose_;
    purpose_ = ReadPurpose::None;
    setReading(false);
    if (purpose == ReadPurpose::None)
      return;
    const QUrl url = channelUrl();
    if (value.isEmpty() || url.isEmpty() || url.path().mid(1) != login) {
      if (titleChoice_.fromDock())
        clearTitle();
      setStatus(text("TitleUnavailable"));
      return;
    }
    titleChoice_.setDockValue(value, login);
    {
      const QSignalBlocker blocker(title_);
      title_->setText(value);
    }
    updateTitleTooltip();
    updateWarning();
    if ((purpose == ReadPurpose::ManualPost ||
         purpose == ReadPurpose::AutomaticPost) &&
        titleChoice_.canPostFor(login)) {
      if (purpose == ReadPurpose::AutomaticPost &&
          (!autoOpen_->isChecked() || !obs_frontend_streaming_active())) {
        setStatus(text("AutoOpenCancelled"));
        return;
      }
      openPostWithUrl(url);
      return;
    }
    setStatus({});
  }

  void restoreSettings() {
    char *path = obs_module_config_path("settings.ini");
    if (!path) {
      setStatus(text("SettingsPathUnavailable"));
      return;
    }
    const QString filename = QString::fromUtf8(path);
    bfree(path);
    if (!QDir().mkpath(QFileInfo(filename).absolutePath())) {
      setStatus(text("SettingsFolderFailed"));
      return;
    }
    settings_ = std::make_unique<QSettings>(filename, QSettings::IniFormat);
    channel_->setText(settings_->value(QStringLiteral("channel")).toString());
    extra_->setPlainText(settings_->value(QStringLiteral("extra")).toString());
    autoOpen_->setChecked(
        settings_->value(QStringLiteral("autoOpen"), false).toBool());
  }

  QUrl channelUrl() {
    const QString linked = refreshService();
    const auto url =
        stream_share::twitchUrl(linked.isEmpty() ? channel_->text() : linked);
    if (url.isEmpty())
      setStatus(text("InvalidChannel"));
    return url;
  }

  void updateWarning() {
    const auto title = title_->text();
    const auto extra = extra_->toPlainText();
    const auto totalCount = stream_share::characterCount(title) +
                            stream_share::characterCount(extra);
    characterCounter_->setText(text("CharacterCounter")
                                   .arg(totalCount)
                                   .arg(stream_share::maxTitleCharacters));
    warning_->setVisible(stream_share::possiblyOverLimit(title, extra));
  }

  void openPost(bool automatic) {
    const auto url = channelUrl();
    if (url.isEmpty())
      return;
    const QString login = url.path().mid(1);
    if (!titleChoice_.canPostFor(login)) {
      setStatus(text("RefreshCurrentTitle"));
      return;
    }
    if (titleChoice_.fromDock()) {
      if (reader_->busy())
        return;
      beginRead(login, automatic ? ReadPurpose::AutomaticPost
                                 : ReadPurpose::ManualPost);
      return;
    }
    openPostWithUrl(url);
  }

  void openPostWithUrl(const QUrl &url) {
    openUrl(stream_share::intentUrl(stream_share::postText(
        titleChoice_.value(), extra_->toPlainText(), url)));
  }

  void openUrl(const QUrl &url) {
    if (shuttingDown_)
      return;
    const bool opened = QDesktopServices::openUrl(url);
    setStatus(opened ? text("BrowserRequested") : text("BrowserError"));
  }

  QVBoxLayout *formLayout_ = nullptr;
  QLabel *service_ = nullptr;
  QLabel *channelLabel_ = nullptr;
  QLineEdit *channel_ = nullptr;
  QLineEdit *title_ = nullptr;
  CooldownButton *refresh_ = nullptr;
  CooldownButton *share_ = nullptr;
  CooldownButton *open_ = nullptr;
  QPlainTextEdit *extra_ = nullptr;
  QLabel *characterCounter_ = nullptr;
  QLabel *warning_ = nullptr;
  QCheckBox *autoOpen_ = nullptr;
  QLabel *status_ = nullptr;
  std::unique_ptr<QSettings> settings_;
  stream_share::StreamStartGate gate_;
  stream_share::TitleChoice titleChoice_;
  stream_share::TwitchDockReader *reader_;
  ReadPurpose purpose_ = ReadPurpose::None;
  QTimer connectionTimer_;
  bool shuttingDown_ = false;
};

QPointer<ShareDock> dock;
bool callbackRegistered = false;

void frontendEvent(enum obs_frontend_event event, void *);

bool removeDock() {
  if (callbackRegistered) {
    obs_frontend_remove_event_callback(frontendEvent, nullptr);
    callbackRegistered = false;
  }
  if (dock) {
    dock->prepareShutdown();
    obs_frontend_remove_dock(dockId);
  }
  const bool removed = dock.isNull();
  dock.clear();
  return removed;
}

void frontendEvent(enum obs_frontend_event event, void *) {
  if (event == OBS_FRONTEND_EVENT_EXIT) {
    if (removeDock())
      blog(LOG_INFO, "[Stream Share] Dock removed on exit");
    else
      blog(LOG_WARNING, "[Stream Share] Dock was not destroyed on exit");
  } else if (dock && !dock->shuttingDown()) {
    switch (event) {
    case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
      dock->prepareShutdown();
      break;
    case OBS_FRONTEND_EVENT_FINISHED_LOADING:
      dock->streamingInitialized();
      dock->showCompatibilityWarning();
      dock->refreshMetadata();
#ifdef STREAM_SHARE_OBS_SMOKE
      QTimer::singleShot(0, dock, [] {
        if (dock)
          runObsSmoke(dock);
      });
#endif
      break;
    case OBS_FRONTEND_EVENT_PROFILE_CHANGING:
      dock->profileChanging();
      break;
    case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
      dock->refreshMetadata();
      break;
    case OBS_FRONTEND_EVENT_STREAMING_STARTED:
      dock->streamingStarted();
      break;
    case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
      dock->streamingStopped();
      break;
    default:
      break;
    }
  }
}
} // namespace

bool obs_module_load() {
  if (!stream_share::supportedHost()) {
    blog(LOG_WARNING,
         "[Stream Share] Unsupported OBS or Qt environment (OBS %s, Qt %s; "
         "built against OBS %d.%d.%d, Qt %s)",
         obs_get_version_string(), qVersion(), LIBOBS_API_MAJOR_VER,
         LIBOBS_API_MINOR_VER, LIBOBS_API_PATCH_VER, QT_VERSION_STR);
    return false;
  }
  if (!obs_frontend_get_main_window()) {
    blog(LOG_WARNING, "[Stream Share] OBS main window unavailable");
    return false;
  }
  auto *widget = new ShareDock;
  if (!obs_frontend_add_dock_by_id(dockId, "Stream Share", widget)) {
    delete widget;
    return false;
  }
  dock = widget;
  widget->refreshService();
  obs_frontend_add_event_callback(frontendEvent, nullptr);
  callbackRegistered = true;
  blog(LOG_INFO, "[Stream Share] Dock registered");
  return true;
}

void obs_module_unload() {
  if (callbackRegistered)
    removeDock();
}
