'use strict';
// the register definitions of examples/modbus_monitor.rb (-d FILE) for the web page: the same lines, the same text
// the language of both pages: the one chosen here before (kept in this browser), else that of the browser
const LANGS = { ja:'日本語', en:'English', zh:'中文' };
function pageLang() {
  let l = null; try { l = localStorage.getItem('ekit-lang'); } catch { /* none kept */ }
  return l in LANGS ? l : ['ja', 'zh'].find(x => (navigator.language || '').toLowerCase().startsWith(x)) || 'en';
}
function langSelect() {
  const s = document.createElement('select'); s.id = 'lang'; s.title = s.ariaLabel = 'Language / 言語 / 语言';
  for (const k in LANGS) { const o = document.createElement('option'); o.value = k; o.textContent = LANGS[k]; o.lang = k === 'zh' ? 'zh-CN' : k; s.append(o); }
  s.value = pageLang(); s.onchange = () => { try { localStorage.setItem('ekit-lang', s.value); } catch { /* not kept */ } location.reload(); };
  return s;
}
const REG_SIZE = { c:1, b:1, s:2, S:2, w:2, W:2, i:4, I:4, d:4, D:4, f:4, F:4, j:8, J:8, q:8, Q:8, v:8, V:8 };

// printf('%.<p>g')
function fmtG(v, p) {
  if (Number.isNaN(v)) return 'NaN';
  if (!Number.isFinite(v)) return v < 0 ? '-Infinity' : 'Infinity';
  if (v === 0) return Object.is(v, -0) ? '-0' : '0';
  const [m, e] = v.toExponential(p - 1).split('e'), x = Number(e), cut = s => s.includes('.') ? s.replace(/\.?0+$/, '') : s;
  if (x < -4 || x >= p) return cut(m) + 'e' + (x < 0 ? '-' : '+') + String(Math.abs(x)).padStart(2, '0');
  return cut(v.toFixed(Math.min(p - 1 - x, 100)));
}

// one block of registers: its value(s) in one format
class RegItem {
  constructor(o) { Object.assign(this, o); this.last = this.start + this.n - 1; }
  get addr() { return this.n === 1 ? String(this.start) : `${this.start}-${this.last}`; }
  get tag() { return this.swap ? `${this.fmt} ${this.swap}` : this.fmt; }
  text(words) {                          // words: 'XXXX' each
    let w = words.slice();
    if (this.n > 1 && this.swap === 'swap') w.reverse();
    if (this.n > 1 && this.swap === 'swap2') w = w.flatMap((x, i) => i % 2 ? [x, w[i - 1]] : i + 1 === w.length ? [x] : []);
    const b = Uint8Array.from(w.join('').match(/../g), h => parseInt(h, 16)), d = new DataView(b.buffer);
    let at = 0;
    const vals = this.fmt.match(/[aAhH]\d+|[a-zA-Z]/g).map(l => {
      const t = l[0], len = l.length > 1 ? Number(l.slice(1)) : REG_SIZE[t], p = at, le = t === t.toLowerCase();
      at += len;
      switch (t.toLowerCase()) {
      case 'c': return String(d.getInt8(p));
      case 'b': return String(d.getUint8(p));
      case 's': return String(d.getInt16(p, le));
      case 'w': return String(d.getUint16(p, le));
      case 'i': return String(d.getInt32(p, le));
      case 'd': return String(d.getUint32(p, le));
      case 'j': return String(d.getBigInt64(p, le));
      case 'q': return String(d.getBigUint64(p, le));
      case 'f': return fmtG(d.getFloat32(p, le), 7);
      case 'v': return fmtG(d.getFloat64(p, le), 15);
      }
      const part = b.slice(p, p + len);  // a, h: as they are; A, H: the bytes in the reverse order
      if (!le) part.reverse();
      if (t === 'h' || t === 'H') return Array.from(part, x => x.toString(16).toUpperCase().padStart(2, '0')).join('');
      const text = part.slice(0, part.includes(0) ? part.indexOf(0) : len).map(x => x < 0x20 || x === 0x7F ? 0x2E : x);
      try { return '"' + new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(text) + '"'; }
      catch { return '"' + String.fromCharCode(...text.map(x => x > 0x7F ? 0x2E : x)) + '"'; }
    });
    if (vals.length === 1) return this.names[0] ? `${this.names[0]}: ${vals[0]}` : vals[0];
    return vals.map((v, k) => this.names[k] ? `${this.names[k]}=${v}` : v).join(', ');
  }
}

class RegDefs {
  constructor(text) {
    this.items = []; this.errors = []; this.cache = {};
    let section = null;
    (text || '').replace(/^\uFEFF/, '').split(/\r?\n/).forEach((raw, i) => {
      const line = raw.replace(/#.*/, '').trim(), m = /^\[(.*)\]$/.exec(line);
      if (!line) return;
      if (m) { section = m[1].trim().toLowerCase(); return; }
      if (section !== null && section !== 'register') return;
      const err = this.add(line);
      if (err) this.errors.push({ line: i + 1, message: err, text: line });
    });
  }
  add(line) {                            // returns the error or null; a line with an error gives nothing
    const words = line.split(/\s+/), m = /^(IR|HR)(?::S(\d+))?:(0x[0-9a-f]+|\d+)$/i.exec(words[0]), out = [], names = [];
    if (words.length < 2) return 'KIND[:SLAVE]:ADDRESS FORMAT [NAME, ...] [swap | swap2]';
    if (!m) return 'the register: IR:ADDRESS, HR:ADDRESS, HR:S2:ADDRESS';
    if (!/^([cbsSwWiIdDfFjJqQvV]|[aAhH]\d+)+$/.test(words[1])) return 'the format: letters of bin2format';
    let swap = null, addr = Number(m[3]), part = '', size = 0;
    if (/^\d/.test(m[3]) && !/^0x/i.test(m[3])) addr = parseInt(m[3], 10);
    for (const w of words.slice(2).join(' ').split(/\s*,\s*|\s+/)) {
      if (w === 'swap' || w === 'swap2') swap = w; else if (w) names.push(w);
    }
    for (const l of words[1].match(/[aAhH]\d+|[a-zA-Z]/g)) {
      const len = l.length > 1 ? Number(l.slice(1)) : REG_SIZE[l];
      if (!len) return `the format: ${l} has no bytes`;
      part += l; size += len;
      if (size % 2) continue;
      const n = size / 2;
      if (addr + n - 1 > 0xFFFF) return 'a value past the register 65535';
      out.push(new RegItem({ kind: m[1].toLowerCase(), slave: m[2] === undefined ? null : Number(m[2]), start: addr, n, fmt: part,
                             names: names.splice(0, part.match(/[a-zA-Z]/g).length), swap }));
      addr += n; part = ''; size = 0;
    }
    if (part) return `the format: ${part} is not a whole register (b and c: two in a register)`;
    this.items.push(...out);
    return null;
  }
  map(kind, slave) {                     // first register => RegItem; a later line wins where they overlap
    return this.cache[kind + slave] ||= (() => {
      const used = [], map = new Map();
      for (const it of this.items.filter(x => x.kind === kind && (x.slave === null || x.slave === slave)).reverse()) {
        if (used.some(u => it.start <= u.last && u.start <= it.last)) continue;
        used.push(it); map.set(it.start, it);
      }
      return map;
    })();
  }
  split(kind, slave, start, words) {     // [[first register, RegItem or null, words], ...]
    const map = this.map(kind, slave), out = [];
    for (let i = 0; i < words.length;) {
      const it = map.get(start + i), n = it && i + it.n <= words.length ? it.n : 1;
      out.push([start + i, it && i + it.n <= words.length ? it : null, words.slice(i, i + n)]);
      i += n;
    }
    return out;
  }
  text(kind, slave, start, words) {
    return this.split(kind, slave, start, words).filter(p => p[1]).map(([, it, w]) => `${it.addr} ${it.text(w)}`).join('  ');
  }
  frames(frames) {                       // the values in each of the frames [seq, date, kind, hex]; '' for none
    let req = {};
    return frames.map(([, , kind, hex]) => {
      if (kind === 'CRC error' || kind === 'short') { req = {}; return ''; }   // a request can be in it: the next response may belong to that one
      const n = (i, len) => parseInt(hex.substr(i * 2, len * 2), 16), slave = n(0, 1), words = (i, c) => hex.substr(i * 2, c * 4).match(/.{4}/g) || [];
      if (/^request/.test(kind)) { req[slave] = [n(1, 1), n(2, 2), n(4, 2)]; return ''; }
      if (/^response FC0[34]/.test(kind)) {
        const q = req[slave]; delete req[slave];
        return q && q[0] === n(1, 1) && n(2, 1) === q[2] * 2 ? this.text(q[0] === 3 ? 'hr' : 'ir', slave, q[1], words(3, q[2])) : '';
      }
      if (/^write +FC06/.test(kind)) return this.text('hr', slave, n(2, 2), words(4, 1));
      if (/^write +FC10/.test(kind)) return this.text('hr', slave, n(2, 2), words(7, n(4, 2)));
      return '';
    });
  }
}
if (typeof module !== 'undefined') module.exports = { RegDefs };
