'use strict';
// the frames of several ports of examples/modbus_monitor.rb in one order of time (#32), for timeline.html
const DEFS = typeof require !== 'undefined' ? require('./regdefs.js') : { RegDefs, HartDefs, hartFrame, hartAnswer };

// s: an answer later than this after the end of the request is none (as in ekit-cam.c): r.t is the start of a frame, so the time the request takes
// on the line is added, 11 bits a byte (123 registers at 1200 bps: 2.3 s). QUIET more when no frame comes at all
const WAIT = 1, QUIET = 4, HART_WAIT = 4;     // HART: a request of 1200 bps alone can take 2.5 s
const late = (p, r) => r.hart ? HART_WAIT : WAIT + (p.baud ? r.hex.length / 2 * 11 / p.baud : 0);
class Timeline {
  constructor(keep = 2000) { this.keep = keep; this.ports = {}; this.rows = []; }   // keep: rows of each port
  port(name) { return this.ports[name] ||= { id: null, seq: 0, req: {}, known: new Map(), defs: new DEFS.RegDefs(''), hart: new DEFS.HartDefs('') }; }
  setDefs(name, text) { const p = this.port(name); p.defs = new DEFS.RegDefs(text); p.hart = new DEFS.HartDefs(text); }     // one file: [register] of a MODBUS port, [format] .. of a HART port

  // other definitions: the rows that are there get the names and values of them too
  again(name) {
    const p = this.port(name); p.known = new Map(); p.req = {};
    for (const r of this.rows) {
      if (r.port !== name) continue;
      if (r.lost) { p.req = {}; continue; }
      const n = this.row(name, p, [r.seq, r.date, r.kind, r.hex, r.t]);
      if (r.raw || !n.raw) { r.vals = n.vals; r.changed = n.changed; }       // else its request is not kept any more
    }
  }

  // the data of a port (NAME.json): takes its new frames; returns how many
  add(name, d) {
    const p = this.port(name), id = d.pid + ':' + d.start, fresh = p.id === null;
    if (p.id !== id) { p.id = id; p.seq = 0; p.req = {}; p.open = null; }
    p.baud = +(/^\d+/.exec(d.setting || '') || [0])[0];            // 0: not known (a recording from before 1.00.50)
    const list = d.frames.filter(f => f[0] > p.seq);
    if (!list.length) { this.quiet(name, d.epoch); return 0; }
    // the file has the last 200 frames only: frames that were gone before they were read are told
    for (const f of list) {
      const lost = f[0] - p.seq - 1;
      if (lost > 0 && (p.seq > 0 || !fresh)) { this.rows.push({ port: name, t: this.time(f), seq: f[0] - 1, date: f[1], lost }); p.req = {}; p.open = null; }
      const r = this.row(name, p, f); this.answer(p, r); this.rows.push(r);
      p.seq = f[0];
    }
    this.rows.sort((a, b) => a.t - b.t || (a.port === b.port ? a.seq - b.seq : a.port < b.port ? -1 : 1));
    let over = this.rows.reduce((n, r) => n + (r.port === name), 0) - this.keep;
    if (over > 0) this.rows = this.rows.filter(r => r.port !== name || over-- <= 0);
    return list.length;
  }
  // is r the answer to the request before it (p.open)? A request without one: noans. Not known: a damaged frame in between; none is due: slave 0
  answer(p, r) {
    if (r.op === 'burst' || r.hart === 'noise') return;        // HART: sent without a request; a wrong byte where the carrier starts
    const o = p.open, ask = r.op === 'request' || r.op === 'write';
    if (o && (ask || (r.op && r.slave === o.slave && r.t - o.t > late(p, o)))) o.noans = o.err = true;
    // the echo of a write FC06 that was joined with the frame before it (a CRC error) looks like the write
    p.open = ask && (r.hart || r.slave !== 0) && !(p.tail && r.hex === p.tail) ? r : null;
    p.tail = r.err && !r.op && r.hex.length > 16 ? r.hex.slice(-16) : '';
  }
  // no frame came up to now (s)
  quiet(name, now) { const p = this.port(name), o = p.open; if (o && now > o.t + late(p, o) + QUIET) { o.noans = o.err = true; p.open = null; } }
  // the text of a file of --rec (NAME.SECONDS.jsonl); the last line can be cut off: it is being written
  addRecord(name, text) {
    let id = this.port(name).run || { pid: 0, start: 0 }, frames = [], n = 0;
    const flush = () => { if (frames.length) n += this.add(name, { ...id, frames }); frames = []; };
    for (const l of text.split('\n')) {
      let x; try { x = JSON.parse(l); } catch { continue; }
      if (Array.isArray(x)) frames.push(x); else { flush(); id = this.port(name).run = x; }
    }
    flush();
    return n;
  }
  // rows as CSV (with a mark for UTF-8): time in us, port, kind, hex, values; * before a changed value
  static csv(rows) {
    const q = s => `"${String(s).replace(/"/g, '""')}"`;
    return '\uFEFF' + [['time', 'port', 'kind', 'hex', 'values'], ...rows.map(r => [r.date.slice(0, 19) + '.' + String(Math.floor(r.t * 1e6 + 0.5) % 1e6).padStart(6, '0'), r.port,
      r.lost ? `lost ${r.lost}` : r.kind + (r.noans ? ' (no answer)' : ''), r.hex || '', (r.vals || []).map(v => `${v.chg ? '*' : ''}${v.name}: ${v.text}`).join('  ')])].map(l => l.map(q).join(',')).join('\r\n') + '\r\n';
  }
  time(f) { return f[4] ?? Date.parse(f[1].replace(/\//g, '-').replace(' ', 'T')) / 1000; }   // [4]: from 1.00.24

  // dir: '>' a request, '<' a response, '' not known; vals: [{ name, text, chg }]
  row(name, p, f) {
    const [seq, date, kind, hex] = f, n = (i, len) => parseInt(hex.substr(i * 2, len * 2), 16);
    const words = (i, c) => hex.substr(i * 2, c * 4).match(/.{4}/g) || [];
    const r = { port: name, t: this.time(f), seq, date, kind, hex, dir: '', op: '', vals: [], err: false, raw: false };
    if (kind.startsWith('HART ')) return this.hart(r, p);
    const m = /^(request|response|write|exception) +FC(\w\w)/.exec(kind);
    if (!m) {                            // damaged: a request can be in it (two frames joined), the next response may belong to that one
      r.raw = true; r.err = kind === 'CRC error'; if (r.err || kind === 'short') p.req = {};
      return r;
    }
    const fc = parseInt(m[2], 16), slave = n(0, 1);
    r.slave = slave; r.fc = m[2]; r.op = m[1]; r.dir = m[1] === 'request' || m[1] === 'write' ? '>' : '<';
    if (m[1] === 'exception') { r.err = true; r.code = n(2, 1); delete p.req[slave]; }
    else if (m[1] === 'request') { p.req[slave] = [fc, n(2, 2), n(4, 2)]; this.range(r, fc, n(2, 2), n(4, 2)); }
    else if (m[1] === 'write') {
      const c = fc === 16 ? n(4, 2) : 1;
      this.range(r, fc, n(2, 2), c); r.vals = this.values(p, 'hr', slave, n(2, 2), words(fc === 16 ? 7 : 4, c));
    } else if (fc === 3 || fc === 4) {
      const q = p.req[slave]; delete p.req[slave];
      if (q && q[0] === fc && n(2, 1) === q[2] * 2) { this.range(r, fc, q[1], q[2]); r.vals = this.values(p, r.reg, slave, q[1], words(3, q[2])); }
      else r.raw = true;                 // its request was not seen: the registers are not known
    } else this.range(r, fc, n(2, 2), fc === 16 ? n(4, 2) : 1);
    r.changed = r.vals.some(v => v.chg);
    return r;
  }
  // a frame of a HART loop (#29): status and data as the definitions say, else as hex
  hart(r, p) {
    r.hart = r.kind.slice(5);
    if (!['request', 'response', 'burst'].includes(r.hart)) { r.raw = true; r.err = r.hart !== 'noise'; if (r.err) p.req = {}; return r; }
    const f = DEFS.hartFrame(r.hart, r.hex), q = p.req.hart;
    r.slave = f.slave; r.second = f.second; r.cmd = f.cmd; r.op = r.hart; r.dir = r.op === 'request' ? '>' : '<';
    if (r.op === 'request') p.req.hart = f; else if (r.op === 'response') delete p.req.hart;
    r.vals = p.hart.values(f, r.op === 'response' && DEFS.hartAnswer(q, f) ? q.data : null).map(v => {
      const k = `hart ${r.slave} ${r.dir}${r.cmd} ${v.id}`, old = p.known.get(k); p.known.set(k, v.text);
      return { name: v.name, text: v.text, at: v.at, chg: old !== undefined && old !== v.text };
    });
    r.changed = r.vals.some(v => v.chg);
    return r;
  }
  range(r, fc, start, count) { r.reg = fc === 4 ? 'ir' : 'hr'; r.start = start; r.count = count; }
  // changed: the registers are not those that were seen last on this port (read or written)
  values(p, reg, slave, start, words) {
    const chg = words.map((w, i) => { const k = `${reg}${slave}:${start + i}`, old = p.known.get(k); p.known.set(k, w); return old !== undefined && old !== w; });
    return p.defs.split(reg, slave, start, words).map(([a, it, w]) => ({ name: it ? it.addr : String(a), text: it ? it.text(w) : String(parseInt(w[0], 16)),
      chg: w.some((_, k) => chg[a - start + k]) }));
  }

  // the rows whose order does not change any more, called after the data of the ports was added: frames up to the time
  // that every port has reached, and all that were there at the call before (a port can be quiet)
  settled(ports) {
    const last = ports.map(p => this.rows.reduce((t, r) => r.port === p && !r.old ? Math.max(t, r.t) : t, -Infinity));
    const safe = ports.length > 1 ? Math.min(...last) : Infinity, out = this.rows.filter(r => r.old || r.t <= safe);
    this.rows.forEach(r => { r.old = true; });
    return out;
  }
  // the last max rows of the ports shown; only: those with a changed value, an error or lost frames
  view(shown, only = false, max = Infinity) {
    const out = [];
    for (let i = this.rows.length - 1; i >= 0 && out.length < max; i--) {
      const r = this.rows[i];
      if (shown.includes(r.port) && (!only || r.changed || r.err || r.lost)) out.push(r);
    }
    return out.reverse();
  }
}
if (typeof module !== 'undefined') module.exports = { Timeline };
