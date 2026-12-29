// The page at http://pogo.local: a button for every screen, and buttons that
// stand in for the touch pad.
#pragma once

const char kWebPage[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Pogo</title>
<style>
  :root { --bg:#F0EEE6; --card:#FAF9F5; --ink:#141413; --soft:#6B6962; --line:#DAD7CB; --orange:#B4532F; --on:#F6D9CC; }
  @media (prefers-color-scheme: dark) {
    :root { --bg:#1B1B1A; --card:#262624; --ink:#F0EEE6; --soft:#A8A599; --line:#3E3D39; --orange:#E08A6B; --on:#57372B; }
  }
  * { box-sizing: border-box; }
  body { margin:0; font:16px/1.4 system-ui, sans-serif; background:var(--bg); color:var(--ink); }
  main { max-width:560px; margin:0 auto; padding:0 16px 40px; }
  header { position:sticky; top:0; background:var(--bg); padding:14px 0 10px; border-bottom:1px solid var(--line); z-index:1; }
  h1 { font-size:22px; margin:0; }
  #now { color:var(--soft); margin:2px 0 0; min-height:22px; }
  h2 { font-size:16px; margin:24px 0 2px; }
  p { color:var(--soft); font-size:14px; margin:0 0 10px; }
  .g { display:grid; grid-template-columns:repeat(auto-fill,minmax(150px,1fr)); gap:8px; margin-top:8px; }
  button { min-height:50px; padding:8px 12px; font:inherit; text-align:left; color:var(--ink); background:var(--card);
           border:1px solid var(--line); border-radius:12px; cursor:pointer; touch-action:manipulation; }
  button:active { transform:scale(.97); }
  button:focus-visible { outline:3px solid var(--orange); outline-offset:2px; }
  button.on { background:var(--on); border-color:var(--orange); }
  .big { width:100%; min-height:72px; font-size:19px; font-weight:600; text-align:center; margin-top:8px;
         user-select:none; -webkit-user-select:none; }
  dl { display:grid; grid-template-columns:1fr auto; gap:6px; margin:8px 0 0; }
  dt { color:var(--soft); } dd { margin:0; }
</style>
</head>
<body>
<main>
<header><h1>Pogo</h1><div id="now" role="status">Connecting...</div></header>

<h2>Try everything</h2>
<p>Shows every screen for 8 seconds, one after another.</p>
<button id="all" class="big">Play all screens</button>

<h2>Touch pad</h2>
<p>Works like the touch pad until you connect one.</p>
<button id="tap" class="big">Tap</button>
<div class="g" id="touch"></div>

<h2>When Claude works</h2>
<p>Examples for 12 seconds. Your real chats are not changed.</p>
<div class="g" id="claude"></div>

<h2>Everyday screens</h2>
<div class="g" id="day"></div>

<h2>During the day</h2>
<p>These take turns from 7:00 to 22:00 when nothing runs, 30 seconds each. The clocks show an example time here, all other numbers are real.</p>
<div class="g" id="daytime"></div>

<h2>At night</h2>
<p>These come by themselves from 22:00 to 7:00. Here they show an example time.</p>
<div class="g" id="night"></div>

<h2>Reminders and parties</h2>
<div class="g" id="alert"></div>

<h2>Do something</h2>
<div class="g" id="do"></div>

<div id="partsbox" hidden>
<h2>Parts check</h2>
<p>Pogo's screen says for each part if it is connected. It stays on after a restart until you switch it off.</p>
<button id="parts" class="big">Parts check: --</button>
</div>

<h2>New versions</h2>
<p>Pogo looks on GitHub every 6 hours. It only takes versions signed on your PC.</p>
<button id="upnow" class="big">Look for a new version now</button>
<div class="g"><button id="upauto">Install by itself: --</button></div>
<dl>
  <dt>On Pogo</dt><dd id="upver">--</dd>
  <dt>State</dt><dd id="upstate">--</dd>
</dl>

<h2>Your phone</h2>
<p>Show the QR code on Pogo, scan it with your phone and press the button there once. Then Pogo knows when you are home.</p>
<button id="qr" class="big">Show QR code</button>
<button id="mine" class="big">This is my phone</button>
<dl>
  <dt>Phone</dt><dd id="phhome">--</dd>
  <dt>Last signal</dt><dd id="phlast">--</dd>
  <dt>Pogo's address</dt><dd id="phaddr">--</dd>
  <dt>SD card</dt><dd id="sd">--</dd>
</dl>

<h2>Pogo now</h2>
<dl>
  <dt>Happiness</dt><dd id="happy">--</dd>
  <dt>Room</dt><dd id="room">--</dd>
  <dt>Petting streak</dt><dd id="streak">--</dd>
  <dt>Level</dt><dd id="level">--</dd>
</dl>
</main>
<script>
const $ = id => document.getElementById(id);
const card = n => '/show?card=' + n, demo = q => '/demo?' + q;
const groups = {
  touch: [['Long press: hearts','/press?n=long']],
  claude: [['Coding',demo('s=working&k=coding')],['Reading',demo('s=working&k=reading')],
    ['Searching',demo('s=working&k=searching')],['Designing',demo('s=working&k=designing')],
    ['Running in background',demo('s=background')],['Done',demo('s=done')],
    ['Needs you',demo('s=waiting')],['Problem',demo('s=error')],
    ['3 jobs',demo('s=working&n=3')],['8 jobs',demo('s=working&n=8')]],
  day: [['Sleeping + clock',card('sleep')],['Channel overview',card('channel')],['Subscriber goal',card('subs')],
    ['Claude limits',card('limits')],['Weather',card('weather')],['Sun and moon',card('sun')],
    ['Countdown',card('countdown')],['Pogo\'s level',card('level')],
    ['Focus timer',card('focus')],['Petting',card('pet')]],
  daytime: [['Tea in the morning',card('tea')],['The plant',card('plant')],['Momo time',card('momo')],
    ['The butterfly',card('butterfly')],['Music',card('music')],['A book before bed',card('book')],
    ['Funny moments',card('funny')],['Pogo\'s garden',card('garden')],['Subscriber fish',card('fish')],
    ['Building site',card('building')],['Rolling counter',card('counter')],['Full stadium',card('stadium')],
    ['Season tree',card('tree')],['Pogo\'s cat',card('cat')],['Trip to the Moon',card('moon')],['A bird visits',card('bird')],
    ['Room and outside',card('roomout')],['What to wear',card('wear')],['Warmest this week',card('roomweek')]],
  night: [['22:00 Evening sky',card('evening')],['0:00 Dreams',card('dreams')],['4:00 Fireflies',card('fireflies')],
    ['5:00 Morning is near',card('dawn')],['Still working: it is late',card('late')]],
  alert: [['Good morning',card('morning')],['Your day',card('day')],['Take a break',card('break')],
    ['Limit is low',card('low')],['Room too cold',card('cold')],
    ['Room too hot',card('hot')],['Video goal party',card('goal')],['Subscriber party',card('subsparty')],['Level up',card('levelup')],['Happy New Year',card('newyear')],['Limit is full again',card('limitfull')],['New subscriber',card('newsub')],
    ['Umbrella tomorrow',card('umbrella')],['Wi-Fi is gone',card('nowifi')],['Sunset soon',card('sunset')],
    ['Air too dry',card('dry')],['Foggy glass',card('fog')],['Window open?',card('window')],
    ['PC is gone',card('pcgone')],['PC is back',card('pcback')],
    ['Welcome home',card('welcome')]],
  do: [['Focus timer on / off','/focus?q=1','skip'],['Clear "done" or "needs you"','/clear?q=1','skip'],
    ['Test Home mode on / off','/home?q=1','skip']]
};
const list = [];
let playing = 0, hold = 0;
const say = (t, ms = 2500) => { $('now').textContent = t; hold = Date.now() + ms; };
async function call(url, button) {
  try {
    const r = await fetch(url, { method: 'POST' }), text = await r.text();
    if (!r.ok) throw 0;
    document.querySelectorAll('button.on:not(#upauto):not(#parts)').forEach(b => b.classList.remove('on'));
    if (button) button.classList.add('on');
    say(text === 'ok' ? 'Showing: ' + button.textContent : text);
    return true;
  } catch (e) { say('Pogo did not answer. Same Wi-Fi?'); return false; }
}
for (const [id, items] of Object.entries(groups)) for (const [name, url, skip] of items) {
  const b = document.createElement('button');
  b.textContent = name;
  b.onclick = () => { stop(); call(url, b); };
  $(id).append(b);
  if (!skip) list.push([url, b]);
}
$('tap').onclick = () => { stop(); call('/press?n=1', null); };
function stop() { playing++; $('all').textContent = 'Play all screens'; $('all').classList.remove('on'); }
$('all').onclick = async () => {
  const wasOn = $('all').textContent.startsWith('Stop');
  stop();
  if (wasOn) return;
  const me = playing;
  for (let i = 0; i < list.length; i++) {
    $('all').textContent = 'Stop (' + (i + 1) + ' of ' + list.length + ')';
    await call(list[i][0], list[i][1]);
    say(list[i][1].textContent + ' (' + (i + 1) + ' of ' + list.length + ')', 9000);
    await new Promise(r => setTimeout(r, 8000));
    if (me !== playing) return;
  }
  stop();
};
$('upnow').onclick = async () => { try { await fetch('/update?do=now', { method: 'POST' }); say('Looking on GitHub...'); } catch (e) { say('Pogo did not answer. Same Wi-Fi?'); } more(); };
$('upauto').onclick = async () => {
  try { await fetch('/update?auto=' + ($('upauto').classList.contains('on') ? 0 : 1), { method: 'POST' }); } catch (e) { say('Pogo did not answer. Same Wi-Fi?'); }
  more();
};
$('parts').onclick = async () => {
  try { await fetch('/parts?on=' + ($('parts').classList.contains('on') ? 0 : 1), { method: 'POST' }); } catch (e) { say('Pogo did not answer. Same Wi-Fi?'); }
  more();
};
$('qr').onclick = () => { stop(); call('/show?card=qr', $('qr')); };
$('mine').onclick = async () => { await call('/phone?e=mine', null); more(); };
const ago = s => s < 90 ? 'just now' : s < 5400 ? Math.round(s / 60) + ' min ago' : Math.round(s / 3600) + ' h ago';
async function more() {
  try {
    const u = await (await fetch('/update')).json(), p = await (await fetch('/phone')).json(), c = await (await fetch('/parts')).json();
    $('partsbox').hidden = !c.screen;
    $('parts').textContent = 'Parts check: ' + (c.on ? 'on' : 'off');
    $('parts').classList.toggle('on', c.on);
    $('upauto').textContent = 'Install by itself: ' + (u.auto ? 'on' : 'off');
    $('upauto').classList.toggle('on', u.auto);
    $('upver').textContent = 'Version ' + u.version;
    $('upstate').textContent = u.state + (u.newest > u.version && u.notes ? ' (' + u.newest + ': ' + u.notes + ')' : '');
    $('phhome').textContent = !p.known ? 'Not known yet' : p.home ? 'Home' : p.seenAgo === undefined ? 'Not seen yet' : 'Away, seen ' + ago(p.seenAgo);
    const last = [];
    if (p.call) last.push([0, 'Someone is calling']);
    if (p.battery !== undefined) last.push([p.batteryAgo, 'Battery ' + p.battery + '%']);
    if (p.app !== undefined) last.push([p.messageAgo, 'Message: ' + (p.app || 'phone')]);
    last.sort((a, b) => a[0] - b[0]);
    $('phlast').textContent = last.length ? last[0][1] + ', ' + ago(last[0][0]) : 'None yet';
    $('phaddr').textContent = p.address;
    $('sd').textContent = p.card ? p.cardMb + ' MB, ' + p.cardFree + ' MB free' + (p.cardDay ? ', saved ' + p.cardDay : '') : 'Not found';
  } catch (e) { /* the line at the top already says that Pogo is not answering */ }
}
more();
setInterval(more, 5000);
async function refresh() {
  try {
    const c = await (await fetch('/claude')).json(), s = await (await fetch('/stats.json')).json(),
          m = await (await fetch('/more.json')).json();
    if (Date.now() > hold) $('now').textContent = 'On screen: ' + (c.card !== 'none' ? c.card : c.text || c.show);
    $('happy').textContent = Math.round(s.happy) + ' of 100';
    $('room').textContent = (Number.isFinite(s.temp) ? s.temp.toFixed(1) + ' °C' : '--') + ', ' + (Number.isFinite(s.hum) ? Math.round(s.hum) + ' % humid' : '--');
    $('streak').textContent = s.streak + (s.streak === 1 ? ' day' : ' days');
    $('level').textContent = m.level + ' (' + m.jobs + ' jobs done)';
  } catch (e) { if (Date.now() > hold) $('now').textContent = 'Pogo is not answering. Same Wi-Fi?'; }
  setTimeout(refresh, 2500);
}
refresh();
</script>
</body>
</html>
)rawliteral";

// The page behind the QR code: one button.
const char kQrPage[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Connect to Pogo</title>
<style>
  :root { --bg:#F0EEE6; --card:#FAF9F5; --ink:#141413; --soft:#6B6962; --line:#DAD7CB; --orange:#B4532F; }
  @media (prefers-color-scheme: dark) { :root { --bg:#1B1B1A; --card:#262624; --ink:#F0EEE6; --soft:#A8A599; --line:#3E3D39; --orange:#E08A6B; } }
  * { box-sizing:border-box; }
  body { margin:0; font:18px/1.4 system-ui, sans-serif; background:var(--bg); color:var(--ink); }
  main { max-width:420px; margin:0 auto; padding:48px 20px; }
  h1 { font-size:28px; margin:0 0 8px; }
  p { color:var(--soft); margin:0 0 24px; }
  button { width:100%; min-height:80px; font:600 22px system-ui, sans-serif; color:var(--ink); background:var(--card);
           border:2px solid var(--orange); border-radius:16px; cursor:pointer; touch-action:manipulation; }
  button:active { transform:scale(.98); }
  button:focus-visible { outline:3px solid var(--orange); outline-offset:3px; }
  a { display:block; margin-top:20px; padding:12px 0; color:var(--orange); }
</style>
</head>
<body>
<main>
<h1 id="title">Hello, phone!</h1>
<p id="text" role="status">Press the button once. Then Pogo knows when you are home.</p>
<button id="mine">This is my phone</button>
<a href="/">All of Pogo's screens and buttons</a>
</main>
<script>
const $ = id => document.getElementById(id);
const show = (title, text) => { $('title').textContent = title; $('text').textContent = text; };
const look = async () => (await fetch('/phone')).json();
const yes = () => show('Connected!', 'Pogo knows this phone. There is nothing more to do.');
$('mine').onclick = async () => {
  try {
    const r = await fetch('/phone?e=mine', { method: 'POST' }), text = await r.text();
    if ((await look()).you) yes(); else show('Not yet', text);
  } catch (e) { show('Not yet', 'Pogo did not answer. Is your phone on the home Wi-Fi?'); }
};
look().then(p => {
  if (p.you) yes();
  else if (p.known) show('Hello, phone!', 'Pogo already knows another phone. Press the button to use this one instead.');
}).catch(() => {});
</script>
</body>
</html>
)rawliteral";
