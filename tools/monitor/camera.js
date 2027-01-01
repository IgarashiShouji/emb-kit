'use strict';
// the pictures of ekit-cam around a problem (#37), beside the time line: cam/events.json, cam/ID/event.json, cam/ID/NNNN.jpg.
// Uses $, el, get, stamp, show and T of timeline.html.
class Camera {
  constructor() {
    this.list = []; this.ev = null; this.i = 0; this.timer = 0; this.next = 0;
    for (const [id, t] of [['cam-shut', T.camShut], ['cam-prev', T.camPrev], ['cam-next', T.camNext], ['cam-ev', T.camEv], ['cam-pos', T.camPos]]) $(id).title = $(id).ariaLabel = t;
    $('cam-play').textContent = T.camPlay;
    $('cam-open').onclick = () => { const e = this.list[this.list.length - 1]; if (e) this.open(e, e.time); };
    $('cam-shut').onclick = () => { this.stop(); this.ev = null; $('cam').hidden = true; $('cam-img').removeAttribute('src'); this.mark(); };
    $('cam-ev').onchange = () => { const e = this.list.find(x => x.id === $('cam-ev').value); if (e) this.open(e, e.time); };
    $('cam-pos').oninput = () => { this.stop(); this.go(Number($('cam-pos').value)); };
    $('cam-prev').onclick = () => { this.stop(); this.go(this.i - 1); }; $('cam-next').onclick = () => { this.stop(); this.go(this.i + 1); };
    $('cam-play').onclick = () => this.timer ? this.stop() : this.play();
    $('cam-img').onerror = () => { if (this.ev) { this.stop(); $('cam-at').textContent = T.camGone; } };
  }
  at(t) { return this.list.find(e => t >= e.first && t <= e.last); }          // the event with pictures of this time
  met(r) { return this.list.some(e => e.port === r.port && Math.abs(e.time - r.t) < 1e-5); }   // the frame of an event: of a register value, no error
  name(e) { return `${stamp(e.time).slice(11)} ${e.port} ${e.kind.replace(/ +/g, ' ')}${e.more ? ` (${T.camMore(e.more)})` : ''}`; }
  // without a camera there is no events.json: asked again once a minute
  async poll() {
    if (Date.now() < this.next) return;
    const r = await get('cam/events.json', 'json'); conds.update(r && r.d); this.next = Date.now() + (r ? 2000 : 60000);
    const list = r ? r.d.events : [];
    if (list.length === this.list.length && list.every((e, i) => e.id === this.list[i].id)) return;
    this.list = list; $('cam-open').hidden = !list.length; $('cam-open').textContent = T.cam(list.length); this.options();
    if (rec) draw(true);
  }
  options() {
    const own = this.ev && !this.list.some(e => e.id === this.ev.id) ? [this.ev] : [];     // deleted meanwhile, still on the screen
    $('cam-ev').replaceChildren(...[...own, ...this.list].reverse().map(e => { const o = el('option', this.name(e)); o.value = e.id; return o; }));
    if (this.ev) $('cam-ev').value = this.ev.id;
  }
  // the event and the recording of the same time beside it; t: the time to start with
  async open(e, t) {
    this.stop(); const me = this.asked = (this.asked || 0) + 1, r = await get(`cam/${e.id}/event.json`, 'json').catch(() => null);
    if (me !== this.asked) return;
    $('cam').hidden = false;
    if (!r || !r.d.frames.length) { $('cam-at').textContent = T.camGone; return; }
    this.ev = r.d; $('cam-pos').max = r.d.frames.length - 1; this.options();
    if (!rec || rec.from > e.first || rec.from + rec.len < e.last) { $('len').value = '10'; await show(Math.floor(e.time - 5)); }
    const f = r.d.frames; let k = 0; f.forEach((x, i) => { if (Math.abs(x[1] - t) < Math.abs(f[k][1] - t)) k = i; });
    this.go(k); const row = document.querySelector('tr.now'); if (row) row.scrollIntoView({ block:'center' });
  }
  go(i) {
    if (!this.ev) return;
    const f = this.ev.frames; this.i = Math.max(0, Math.min(f.length - 1, i)); const [file, t] = f[this.i], d = t - this.ev.time;
    $('cam-img').src = `cam/${this.ev.id}/${file}`; $('cam-img').alt = file; $('cam-pos').value = this.i;
    $('cam-at').textContent = `${stamp(t).slice(11)}.${String(Math.floor(t * 1000) % 1000).padStart(3, '0')}  ${T.camAt} ${d < 0 ? '-' : '+'}${Math.abs(d).toFixed(3)} s  ${this.i + 1}/${f.length}`;
    for (const j of [this.i + 1, this.i + 2]) if (f[j]) new Image().src = `cam/${this.ev.id}/${f[j][0]}`;
    this.mark();
  }
  // the last frame of the line before the picture
  mark() {
    document.querySelectorAll('tr.now').forEach(r => r.classList.remove('now'));
    if (!this.ev || !rec) return;
    const t = this.ev.frames[this.i][1]; let row = null;
    for (const r of $('rows').children) { if (r.t > t) break; row = r; }
    if (row) { row.classList.add('now'); if (this.timer) row.scrollIntoView({ block:'nearest' }); }
  }
  play() {
    if (this.i >= this.ev.frames.length - 1) this.go(0);
    $('cam-play').textContent = T.camStop;
    const tick = () => {
      const f = this.ev.frames; if (this.i >= f.length - 1) { this.stop(); return; }
      this.timer = setTimeout(() => { this.go(this.i + 1); tick(); }, Math.max(20, 1000 * (f[this.i + 1][1] - f[this.i][1])));
    };
    tick();
  }
  stop() { clearTimeout(this.timer); this.timer = 0; $('cam-play').textContent = T.camPlay; }
}
