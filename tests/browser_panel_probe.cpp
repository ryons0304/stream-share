#include <browser-panel.hpp>

#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>
#include <memory>

namespace {
class PanelSignals final : public QObject {
  Q_OBJECT
public:
  QString title;
  QString url;

public slots:
  void onTitle(const QString &value) { title = value; }
  void onUrl(const QString &value) { url = value; }
};

bool waitFor(const std::function<bool()> &condition) {
  if (condition())
    return true;
  QEventLoop loop;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
    if (condition())
      loop.quit();
  });
  poll.start(50);
  QTimer::singleShot(8000, &loop, &QEventLoop::quit);
  loop.exec();
  return condition();
}
} // namespace

// Only used by the isolated OBS smoke test. This page contains no account or
// service information and is never navigated to Twitch.
bool runBrowserPanelProbe() {
  const QTemporaryDir fixtureDir;
  if (!fixtureDir.isValid())
    return false;
  QFile fixture(fixtureDir.filePath(QStringLiteral("panel.html")));
  if (!fixture.open(QIODevice::WriteOnly) ||
      fixture.write(
          "<!doctype html><meta charset=utf-8><title>Fixture page</title>"
          "<label for=title>Title</label>"
          "<textarea id=title>Saved fixture title</textarea>") < 0)
    return false;
  fixture.close();

  const std::unique_ptr<QCef> cef(obs_browser_init_panel());
  if (!cef ||
      (!cef->init_browser() && !waitFor([&] { return cef->initialized(); }))) {
    blog(LOG_ERROR, "[Stream Share panel probe] browser panel unavailable");
    return false;
  }

  QWidget host;
  host.setWindowTitle(QStringLiteral("Stream Share local panel test"));
  host.resize(400, 220);
  QVBoxLayout layout(&host);
  const QUrl url = QUrl::fromLocalFile(fixture.fileName());
  auto *browser = cef->create_widget(&host, url.toEncoded().toStdString());
  if (!browser)
    return false;
  layout.addWidget(browser);
  PanelSignals capture;
  const auto titleConnection = QObject::connect(
      browser, SIGNAL(titleChanged(QString)), &capture, SLOT(onTitle(QString)));
  const auto urlConnection = QObject::connect(
      browser, SIGNAL(urlChanged(QString)), &capture, SLOT(onUrl(QString)));
  host.show();

  const bool pageTitle =
      titleConnection && urlConnection &&
      waitFor([&] { return capture.title == QStringLiteral("Fixture page"); });
  const bool urlObserved = QUrl(capture.url) == url;
  const bool hasUrlProperty =
      browser->metaObject()->indexOfProperty("url") >= 0;
  const bool hasTitleProperty =
      browser->metaObject()->indexOfProperty("title") >= 0;
  blog(LOG_INFO,
       "[Stream Share panel probe] document title=%s; URL signal=%s; Qt URL "
       "property=%s; Qt title property=%s",
       pageTitle ? "YES" : "NO", urlObserved ? "YES" : "NO",
       hasUrlProperty ? "YES" : "NO", hasTitleProperty ? "YES" : "NO");

  // A local fixture can deliberately use document.title as an output channel.
  // A form edit then changes that output without saving anything to a server.
  bool bridge = false;
  if (pageTitle) {
    browser->executeJavaScript(
        "document.title = document.getElementById('title').value;");
    const bool savedFixture = waitFor(
        [&] { return capture.title == QStringLiteral("Saved fixture title"); });
    browser->executeJavaScript(
        "document.getElementById('title').value = 'Unsaved fixture edit';"
        "document.title = document.getElementById('title').value;");
    const bool unsavedFixture = waitFor([&] {
      return capture.title == QStringLiteral("Unsaved fixture edit");
    });
    browser->executeJavaScript("document.title = 'Fixture page';");
    const bool restored = waitFor(
        [&] { return capture.title == QStringLiteral("Fixture page"); });
    bridge = savedFixture && unsavedFixture && restored;
    blog(LOG_INFO,
         "[Stream Share panel probe] local form bridge=%s; unsaved value "
         "observable=%s",
         bridge ? "YES" : "NO", unsavedFixture ? "YES" : "NO");
  }
  browser->closeBrowser();
  host.hide();
  return pageTitle && bridge;
}

#include "browser_panel_probe.moc"
