#include "share.hpp"

#include <QCoreApplication>
#include <QUrlQuery>
#include <iostream>

using namespace stream_share;

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  int failures = 0;
  const auto check = [&failures](bool result, const char *name) {
    if (!result) {
      std::cerr << "FAIL: " << name << '\n';
      ++failures;
    }
  };
  check(isCompatibleBrowserPanel(3), "supported OBS browser interface");
  check(!isCompatibleBrowserPanel(0) && !isCompatibleBrowserPanel(2) &&
            !isCompatibleBrowserPanel(4),
        "unavailable, older and newer browser interfaces rejected");
  const QVersionNumber minimumQt(6, 5, 3);
  check(!isCompatibleVersion(QVersionNumber(6, 5, 2), minimumQt) &&
            !isCompatibleVersion(QVersionNumber(6, 4, 9), minimumQt),
        "older Qt runtime rejected");
  check(isCompatibleVersion(QVersionNumber(6, 5, 3), minimumQt) &&
            isCompatibleVersion(QVersionNumber(6, 5, 4), minimumQt) &&
            isCompatibleVersion(QVersionNumber(6, 12, 0), minimumQt),
        "compatible Qt patch and minor versions accepted");
  check(!isCompatibleVersion(QVersionNumber(7, 0, 0), minimumQt),
        "unknown Qt major version rejected");
  const QUrl url = twitchUrl(QStringLiteral(" Example_123 "));
  check(url.toString() == QStringLiteral("https://www.twitch.tv/example_123"),
        "channel URL");
  for (const auto &bad :
       {QString(), QStringLiteral("foo/bar"), QStringLiteral("a?b"),
        QStringLiteral("https://twitch.tv/foo"), QStringLiteral("配信"),
        QString(26, QChar('a'))})
    check(twitchUrl(bad).isEmpty(), "invalid channel rejected");
  check(postText(QStringLiteral("Title"), {}, url) ==
            QStringLiteral("Title\n\nhttps://www.twitch.tv/example_123"),
        "empty extra omitted");
  check(postText({}, {}, url) == url.toString(), "URL only");
  check(postText(QStringLiteral(" \n "), QStringLiteral("Extra"), url) ==
            QStringLiteral("Extra\n\nhttps://www.twitch.tv/example_123"),
        "empty title omitted");
  check(postText(QStringLiteral("Title"), QStringLiteral(" \n "), url) ==
            postText(QStringLiteral("Title"), {}, url),
        "whitespace extra omitted");
  const QString title = QStringLiteral("配信 & DJ 🎧");
  check(characterCount(title) == 9 && characterCount({}) == 0,
        "Unicode character count including supplementary characters");
  check(characterCount(QString(140, QChar(0x3042))) == maxTitleCharacters,
        "Japanese title length boundary");
  const QString extra = QStringLiteral("今日も！\n#Vinyl + 50% & %23");
  const QString text = postText(title, extra, url);
  check(text == title + QStringLiteral("\n\n") + extra +
                    QStringLiteral("\n\n") + url.toString(),
        "post text order and characters");
  const QUrl intent = intentUrl(text);
  check(intent.isValid() && intent.host() == QStringLiteral("x.com") &&
            intent.path() == QStringLiteral("/intent/tweet") &&
            !intent.hasFragment(),
        "intent destination");
  check(QUrlQuery(intent).queryItemValue(QStringLiteral("text"),
                                         QUrl::FullyDecoded) == text,
        "decode intent exactly once");
  check(intent.toEncoded().contains("%2B") &&
            intent.toEncoded().contains("%2523"),
        "plus and literal percent");
  check(!possiblyOverLimit(QString(255, QChar('a')), {}),
        "280 weighted boundary");
  check(possiblyOverLimit(QString(256, QChar('a')), {}), "over limit");
  check(possiblyOverLimit(QString(130, QChar(0x3042)), {}),
        "CJK weighted length");
  TitleChoice selection;
  const QString first = QStringLiteral("test_channel");
  const QString second = QStringLiteral("other_channel");
  check(selection.canPostFor(first) && !selection.canPostFor({}),
        "empty manual title accepted only with a channel");
  selection.setDockValue(title, first);
  check(selection.fromDock() && selection.canPostFor(first) &&
            !selection.canPostFor(second),
        "Dock title accepted only for its channel");
  selection.setDockValue(title, first);
  check(selection.canPostFor(first), "matching refreshed value accepted");
  selection.setDockValue(QStringLiteral("Unsaved edit"), first);
  check(selection.canPostFor(first) &&
            selection.value() == QStringLiteral("Unsaved edit"),
        "latest Dock value replaces old title");
  selection.setDockValue(QStringLiteral("Unsaved edit"), second);
  check(selection.canPostFor(second) && !selection.canPostFor(first),
        "changed channel invalidates old association");
  selection.setDockValue(QString(), second);
  check(!selection.canPostFor(second), "empty Dock title blocked");
  selection.setManual(title);
  check(!selection.fromDock() && selection.canPostFor(second),
        "manual title accepted");
  selection.clear();
  check(selection.canPostFor(first), "cleared manual title accepted");
  StreamStartGate gate;
  check(!gate.started(false), "disabled");
  check(!gate.started(true), "same stream remains handled");
  gate.stopped();
  check(gate.started(true), "next stream enabled");
  check(!gate.started(true), "duplicate started event");
  StreamStartGate alreadyActive(true);
  check(!alreadyActive.started(true), "loaded while streaming");
  if (!failures)
    std::cout << "All Stream Share core tests passed\n";
  return failures ? 1 : 0;
}
