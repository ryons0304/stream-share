const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const header = fs.readFileSync(
  path.join(__dirname, '../src/twitch_title_script.hpp'), 'utf8');
const script = header.match(/R"JS\(([\s\S]*?)\)JS"/)[1];
const marker = 'STREAM_SHARE_DOCK_fixture:';

function titleField(value) {
  return {
    id: 'title',
    value,
    labels: [{ textContent: 'Title' }],
    getAttribute: () => null,
    getClientRects: () => [{}],
  };
}

function page(fields = [titleField('Fixture title')]) {
  const timers = [];
  const document = {
    title: 'Dashboard',
    querySelectorAll: (selector) => selector === 'textarea' ? fields : [],
    getElementById: () => null,
  };
  const location = {
    origin: 'https://dashboard.twitch.tv',
    pathname: '/popout/u/example/stream-manager/edit-stream-info',
  };
  return {
    document, location, timers,
    run(requestMarker = marker) {
      vm.runInNewContext(
        script.replace('%1', 'example').replace('%2', requestMarker), {
          document, location,
          setTimeout: (callback, delay) => timers.push({ callback, delay }),
        });
    },
  };
}

test('reads the title and restores the original page title', () => {
  const fixture = page([titleField('配信 🎧 & #test')]);
  fixture.run();
  const payload = fixture.document.title.slice(marker.length + 'title:'.length);
  assert.deepEqual(JSON.parse(decodeURIComponent(payload)),
    ['配信 🎧 & #test', 'Dashboard']);
  assert.equal(fixture.timers.length, 1);
  assert.equal(fixture.timers[0].delay, 250);
  fixture.timers[0].callback();
  assert.equal(fixture.document.title, 'Dashboard');
});

test('a second read does not capture a cancelled request marker', () => {
  const fixture = page();
  fixture.run();
  const first = fixture.document.title;
  fixture.run('STREAM_SHARE_DOCK_second:');
  assert.equal(fixture.document.title, first);
  assert.equal(fixture.timers.length, 1);
  fixture.timers[0].callback();
  assert.equal(fixture.document.title, 'Dashboard');
  fixture.run('STREAM_SHARE_DOCK_second:');
  assert.match(fixture.document.title, /^STREAM_SHARE_DOCK_second:title:/);
  fixture.timers[1].callback();
  assert.equal(fixture.document.title, 'Dashboard');
});

test('does not overwrite a title changed by the page during the read', () => {
  const fixture = page();
  fixture.run();
  fixture.document.title = 'New dashboard title';
  fixture.timers[0].callback();
  assert.equal(fixture.document.title, 'New dashboard title');
});

test('does not modify unrelated, ambiguous, or oversized pages', () => {
  const wrongOrigin = page();
  wrongOrigin.location.origin = 'https://example.com';
  const wrongChannel = page();
  wrongChannel.location.pathname = '/popout/u/another/stream-manager/edit-stream-info';
  const longPageTitle = page();
  longPageTitle.document.title = 'a'.repeat(1025);
  for (const fixture of [
    wrongOrigin, wrongChannel, longPageTitle, page([]), page([titleField('')]),
    page([titleField('a'.repeat(281))]), page([titleField('A'), titleField('B')]),
  ]) {
    const previous = fixture.document.title;
    fixture.run();
    assert.equal(fixture.document.title, previous);
    assert.equal(fixture.timers.length, 0);
  }
});
