#include "twitch_profile.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QStringList>

#include <iostream>
#include <memory>

namespace {
using stream_share::twitchProfileLogin;
using Config = std::unique_ptr<config_t, decltype(&config_close)>;

Config openConfig(const QString &path) {
  config_t *config = nullptr;
  if (config_open(&config, path.toUtf8().constData(), CONFIG_OPEN_EXISTING) !=
      CONFIG_SUCCESS)
    return Config(nullptr, config_close);
  return Config(config, config_close);
}

bool checkFixture(const char *fixture, const QString &expected) {
  config_t *raw = nullptr;
  if (config_open_string(&raw, fixture) != CONFIG_SUCCESS)
    return false;
  const Config config(raw, config_close);
  return twitchProfileLogin(config.get()) == expected;
}

bool runFixtures() {
  const bool connected =
      checkFixture("[Auth]\nType=Twitch\n[Twitch]\nName=example_123\n",
                   QStringLiteral("example_123"));
  const bool disconnected = checkFixture("[Twitch]\nName=old_channel\n", {});
  const bool otherService =
      checkFixture("[Auth]\nType=YouTube\n[Twitch]\nName=old_channel\n", {});
  const bool missing = checkFixture("[Auth]\nType=Twitch\n", {});
  const bool invalid = checkFixture(
      "[Auth]\nType=Twitch\n[Twitch]\nName=https://example.com\n", {});
  const bool nullConfig = twitchProfileLogin(nullptr).isEmpty();
  const bool passed = connected && disconnected && otherService && missing &&
                      invalid && nullConfig;
  std::cout << "profile fixtures: " << (passed ? "PASS" : "FAIL") << '\n';
  return passed;
}

// Compare only with the login already displayed in OBS. Never print profile
// keys or values or enumerate the contents of user.ini/basic.ini.
bool verifyActiveProfile(const QDir &root, const QString &expectedLogin) {
  const Config user = openConfig(root.filePath(QStringLiteral("user.ini")));
  if (!user) {
    std::cerr << "Cannot open OBS user config (read-only)\n";
    return false;
  }
  const QString profileDir =
      QString::fromUtf8(config_get_string(user.get(), "Basic", "ProfileDir"));
  if (profileDir.isEmpty() || profileDir == QStringLiteral(".") ||
      profileDir == QStringLiteral("..") ||
      profileDir.contains(QLatin1Char('/')) ||
      profileDir.contains(QLatin1Char('\\'))) {
    std::cerr << "Active profile directory unavailable or invalid\n";
    return false;
  }
  const Config profile =
      openConfig(root.filePath(QStringLiteral("basic/profiles/") + profileDir +
                               QStringLiteral("/basic.ini")));
  if (!profile) {
    std::cerr << "Cannot open active profile (read-only)\n";
    return false;
  }
  const QString login = twitchProfileLogin(profile.get());
  if (login.isEmpty()) {
    std::cout << "Active profile: Twitch login unavailable\n";
    return false;
  }
  const QUrl expectedUrl = stream_share::twitchUrl(expectedLogin);
  const bool matches =
      !expectedUrl.isEmpty() && login == expectedUrl.path().mid(1);
  std::cout << "Active profile: valid Twitch login present; matches displayed "
               "channel: "
            << (matches ? "YES" : "NO") << '\n';
  return matches;
}
} // namespace

int main(int argc, char **argv) {
  const QCoreApplication app(argc, argv);
  const QStringList args = app.arguments();
  if (args.size() == 1)
    return runFixtures() ? 0 : 1;
  if (args.size() == 4 && args.at(1) == QStringLiteral("--verify-active"))
    return verifyActiveProfile(QDir(args.at(2)), args.at(3)) ? 0 : 1;
  std::cerr << "Usage: stream-share-profile-probe [--verify-active "
               "OBS_CONFIG_ROOT EXPECTED_LOGIN]\n";
  return 2;
}
