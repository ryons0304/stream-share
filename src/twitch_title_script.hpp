#ifndef STREAM_SHARE_TWITCH_TITLE_SCRIPT_HPP
#define STREAM_SHARE_TWITCH_TITLE_SCRIPT_HPP

#include <QString>

namespace stream_share {
// The caller provides a validated login and a unique alphanumeric marker.
// Read one visible title field and briefly use document.title as a return
// channel.
inline QString twitchTitleScript(const QString &login, const QString &marker) {
  return QStringLiteral(R"JS(
(() => {
  const expectedPath = '/popout/u/%1/stream-manager/edit-stream-info';
  if (location.origin !== 'https://dashboard.twitch.tv' ||
      location.pathname.replace(/\/$/, '').toLowerCase() !== expectedPath) return;
  const marker = '%2';
  const previous = document.title;
  // A cancelled request may still have a pending restoration timer.
  if (previous.startsWith('STREAM_SHARE_DOCK_') || previous.length > 1024) return;
  const publish = (payload) => {
    document.title = marker + payload;
    setTimeout(() => {
      if (document.title.startsWith(marker)) document.title = previous;
    }, 250);
  };
  const names = new Set(['title', 'stream title', 'タイトル', '配信タイトル']);
  const normalized = (s) => (s || '').trim().toLowerCase();
  const visible = (el) => el.getClientRects().length > 0 && !el.hidden;
  const fields = Array.from(document.querySelectorAll('textarea')).filter(visible);
  const labeled = (el) => {
    const labels = Array.from(el.labels || []).map(label => label.textContent);
    labels.push(el.getAttribute('aria-label'));
    for (const id of (el.getAttribute('aria-labelledby') || '').split(/\s+/)) {
      if (id) labels.push(document.getElementById(id)?.textContent);
    }
    if (labels.some(label => names.has(normalized(label)))) return true;
    const attributes = [el.id, el.name, el.getAttribute('data-a-target')];
    if (attributes.some(attr => /(^|[-_])(?:stream[-_])?title([-_]|$)/i.test(attr || ''))) return true;
    let group = el.parentElement;
    for (let depth = 0; group && depth < 5; ++depth, group = group.parentElement) {
      if (group.querySelectorAll('textarea').length !== 1) break;
      if (Array.from(group.querySelectorAll('label')).some(label => names.has(normalized(label.textContent)))) return true;
    }
    return false;
  };
  const candidates = fields.filter(labeled);
  if (candidates.length !== 1) return;
  const value = candidates[0].value;
  if (!value || value.length > 280) return;
  publish('title:' + encodeURIComponent(JSON.stringify([value, previous])));
})();
)JS")
      .arg(login, marker);
}
} // namespace stream_share

#endif // STREAM_SHARE_TWITCH_TITLE_SCRIPT_HPP
