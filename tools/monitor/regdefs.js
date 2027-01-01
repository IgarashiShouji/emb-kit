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

// the parts of a HART frame (#29) that is whole; slave: the polling address (a number) or the 5 byte address (hex); bytes as hex
function hartFrame(kind, hex) {
  const b = hex.replace(/^(FF)+/, '').match(/../g) || [], n = i => parseInt(b[i], 16), long = n(0) & 0x80, at = 1 + (long ? 5 : 1) + (n(0) >> 5 & 3), first = n(1) & 0x3f;
  const data = b.slice(at + 2, -1), status = kind === 'request' ? [] : data.splice(0, 2);
  return { kind, slave: long ? first.toString(16).toUpperCase().padStart(2, '0') + b.slice(2, 6).join('') : first, second: !(n(1) & 0x80), cmd: n(at), status, data };
}

// the definitions of scripts/hart.rb (ekit hart decode -c FILE): the same lines, the same text
class HartDefs {
  constructor(text) {
    this.formats = new Map(); this.unit = {}; this.status = {}; this.response = {}; this.float = {}; this.errors = [];
    let section = null;
    (text || '').replace(/^\uFEFF/, '').split(/\r?\n/).forEach((raw, i) => {
      const line = raw.replace(/#.*/, '').trim(), m = /^\[(.*)\]$/.exec(line); let err = null;
      if (!line) return;
      if (m) { section = m[1].trim().toLowerCase(); if (!['register', 'format', 'unit', 'status', 'response', 'float'].includes(section)) err = 'the section: [format] [unit] [status] [response] [float]'; }
      else if (section !== 'register') err = this.add(section, line);
      if (err) this.errors.push({ line: i + 1, message: err, text: line });
    });
  }
  add(section, line) {                   // returns the error or null
    let m;
    if (section === 'format') {
      if (!(m = /^((?:[0-9a-f]{2})+)\s*:\s*(.*)$/i.exec(line))) return 'COMMAND (hex): FORMAT [ / FORMAT of the request]';
      const parts = [[]]; for (const w of m[2].split(/\s+/)) if (w === '/') parts.push([]); else if (w) parts[parts.length - 1].push(w);
      if (parts.length > 2) return 'one "/" at most';
      const f = parts.map(p => this.format(p)), bad = f.find(x => typeof x === 'string'); if (bad) return bad;
      this.formats.set(m[1].toUpperCase(), f);
    } else if (section === 'unit' || section === 'response') {
      if (!(m = /^(?:([0-9a-f]{2}):)?([0-9a-f]{2})\s*:\s*(.+)$/i.exec(line))) return '[XX:]XX (hex): TEXT';
      this[section][`${(m[1] || (section === 'unit' ? '00' : '')).toUpperCase()}:${m[2].toUpperCase()}`] = m[3];
    } else if (section === 'status') {
      if (!(m = /^([0-7])\s*:\s*(.+)$/.exec(line))) return 'BIT (0 .. 7): TEXT';
      this.status[m[1]] = m[2];
    } else if (section === 'float') {
      if (!(m = /^([0-9a-f]{8})\s*:\s*(.+)$/i.exec(line))) return 'XXXXXXXX (hex): TEXT';
      this.float[m[1].toUpperCase()] = m[2];
    } else return 'a section first: [format] ..';
    return null;
  }
  format(words) {                        // [{ piece, size, div, name }] or the error
    const out = [];
    for (const w of words) {
      const i = w.indexOf('='), names = i < 0 ? [] : w.slice(i + 1).split(','), n = out.length; let rest = i < 0 ? w : w.slice(0, i);
      while (names.length && !names[names.length - 1]) names.pop();
      while (rest) {
        const m = /^(%[cuSD]|%[Ah]\d+|[aAhH]\d+|[cbsSwWiIdDfFjJqQvV])(?:\/(\d+))?/.exec(rest); if (!m) return `the format: ${rest}`;
        const p = m[1], size = /\d/.test(p) ? Number(p.replace(/\D+/, '')) : p === '%D' ? 3 : p[0] === '%' ? 1 : REG_SIZE[p], div = m[2] === undefined ? null : Number(m[2]);
        if (size < 1 || size > 255 || (p.startsWith('%h') && size > 4) || (p.startsWith('%A') && size % 3)) return `the format: ${p}: the number of bytes`;
        if (div !== null && (div < 1 || !/^(%h\d+|[cbsSwWiIdDjJqQ])$/.test(p))) return `the format: ${m[0]}: integers can be divided, by 1 or more`;
        out.push({ piece: p, size, div, name: null }); rest = rest.slice(m[0].length);
      }
      if (out.length - n < names.length) return `the format: ${w}: more names than values`;
      if (out.length === n) return `the format: ${w}: a name without a value`;
      names.forEach((s, k) => { if (s) out[n + k].name = s; });
    }
    return out;
  }
  bits(v) { return Object.keys(this.status).length ? [7, 6, 5, 4, 3, 2, 1, 0].filter(i => v >> i & 1).map(i => this.status[i] || `bit ${i}`) : []; }
  // request: the data of the request, null: not seen; the key of the format or undefined
  key(f, request) {
    const cmd = f.cmd.toString(16).toUpperCase().padStart(2, '0'), keys = [...this.formats.keys()];
    if (f.kind === 'burst' || (!request && !keys.some(k => k.length > 2 && k.startsWith(cmd)))) return keys.find(k => k === cmd);
    if (!request) return undefined;
    const all = cmd + request.join(''); return keys.filter(k => all.startsWith(k)).sort((a, b) => b.length - a.length)[0];
  }
  // the status and the data of a frame of hartFrame: [{ name, text, id, hex, at }]; id: the same for the same value of other frames; at: its first byte, D0 ..
  values(f, request) {
    const out = [], ask = f.kind === 'request', key = this.key(f, ask ? f.data : request), fmt = (this.formats.get(key) || [])[ask ? 1 : 0], area = ask ? 'Q' : 'D';
    if (f.status.length) {
      const code = f.status[0], name = this.response[`${f.cmd.toString(16).toUpperCase().padStart(2, '0')}:${code}`] || this.response[`:${code}`];
      const names = [...(name ? [name] : []), ...(f.status.length > 1 ? this.bits(parseInt(f.status[1], 16)) : [])];
      out.push({ name: 'status', text: f.status.join(' ') + (names.length ? ` (${names.join(', ')})` : ''), id: 'status', hex: f.status.join(' ') });
    }
    if (!f.data.length) return out;
    if (!fmt || !fmt.length) { out.push({ name: 'data', text: f.data.join(' '), id: 'data', hex: f.data.join(' '), at: area + 0 }); return out; }
    let at = 0, cls = '00';
    for (const p of fmt) {
      if (f.data.length < at + p.size) break;
      const b = f.data.slice(at, at + p.size); if (p.piece === '%c') cls = b[0];
      out.push({ name: p.name || area + at, text: this.value(p, b, cls), id: `${key} ${at}`, hex: b.join(' '), at: area + at }); at += p.size;
    }
    if (at < f.data.length) out.push({ name: area + at, text: f.data.slice(at).join(' '), id: `${key} ${at}`, hex: f.data.slice(at).join(' '), at: area + at });
    return out;
  }
  value(p, b, cls) {
    const hex = b.join(''), n = b.map(x => parseInt(x, 16)); let v;
    switch (p.piece.slice(0, 2)) {
    case '%c': return `0x${hex}`;
    case '%u': return this.unit[`${cls}:${hex}`] || this.unit[`00:${hex}`] || `0x${hex} (unknown)`;
    case '%S': { const s = this.bits(n[0]); return `0x${hex}` + (s.length ? ` (${s.join(', ')})` : ''); }
    case '%D': return n[0] < 1 || n[0] > 31 || n[1] < 1 || n[1] > 12 ? hex : `${1900 + n[2]}-${String(n[1]).padStart(2, '0')}-${String(n[0]).padStart(2, '0')}`;
    case '%A': {
      let s = ''; for (let i = 0; i < n.length; i += 3) for (const c of [n[i] >> 2, (n[i] & 3) << 4 | n[i + 1] >> 4, (n[i + 1] & 15) << 2 | n[i + 2] >> 6, n[i + 2] & 63]) s += String.fromCharCode(c < 32 ? c + 64 : c);
      return `"${s.replace(/ +$/, '')}"`;
    }
    case '%h': v = String(n.reduce((x, c) => x * 256 + c, 0)); break;
    default: {
      const t = p.piece === 'f' ? b.slice().reverse().join('') : p.piece === 'F' ? hex : ''; if (this.float[t]) return this.float[t];
      v = new RegItem({ start: 0, n: 1, fmt: p.piece, names: [] }).text([hex]);
    }
    }
    return p.div ? fmtG(Number(v) / p.div, 15) : v;
  }
  frames(frames) {                       // as of RegDefs
    let req = null;
    return frames.map(([, , kind, hex]) => {
      const k = kind.slice(5); if (k === 'noise') return '';
      if (!['request', 'response', 'burst'].includes(k)) { req = null; return ''; }
      const f = hartFrame(k, hex), q = k === 'response' && hartAnswer(req, f) ? req.data : null;
      if (k === 'request') req = f; else if (k === 'response') req = null;
      return this.values(f, q).map(v => `${v.name}: ${v.text}`).join('  ');
    });
  }
}
// the commands on a HART loop and their last values (the register page): one entry for each address, command and key of the format
class HartCommands {
  constructor(defs) { this.defs = defs; this.list = new Map(); this.seq = 0; this.req = null; }
  // the frames of NAME.json: those that are new
  take(frames) {
    for (const [seq, date, kind, hex] of frames) {
      if (seq <= this.seq) continue;
      if (seq > this.seq + 1) this.req = null;
      this.seq = seq;
      const k = kind.startsWith('HART ') ? kind.slice(5) : ''; if (k === 'noise') continue;
      if (!['request', 'response', 'burst'].includes(k)) { this.req = null; continue; }
      const f = hartFrame(k, hex), ask = k === 'request', q = k === 'response' && hartAnswer(this.req, f) ? this.req.data : null;
      if (ask) this.req = f; else if (k === 'response') this.req = null;
      const key = this.defs.key(f, ask ? f.data : q), cmd = f.cmd.toString(16).toUpperCase().padStart(2, '0');
      if (k === 'response' && !q && !key && [...this.defs.formats.keys()].some(x => x.startsWith(cmd))) continue;      // which of its formats is not known
      const id = [f.slave, f.cmd, key || ''].join(' '), e = this.list.get(id) || { id, slave: f.slave, cmd: f.cmd, sub: (key || cmd).slice(2), ask: [], ans: [], date: '' }, part = ask ? 'ask' : 'ans', old = new Map(e[part].map(v => [v.id, v.hex]));
      e[part] = this.defs.values(f, q).map(v => ({ ...v, chg: old.has(v.id) && old.get(v.id) !== v.hex }));
      e.date = date; this.list.set(id, e);
    }
  }
  sorted() { const s = e => String(e.slave).padStart(10, '0'); return [...this.list.values()].sort((a, b) => s(a) < s(b) ? -1 : s(a) > s(b) ? 1 : a.cmd - b.cmd || (a.sub < b.sub ? -1 : 1)); }
}
const hartAnswer = (q, f) => !!q && q.cmd === f.cmd && q.slave === f.slave && q.second === f.second;     // f: the response to q?
if (typeof module !== 'undefined') module.exports = { RegDefs, HartDefs, HartCommands, hartFrame, hartAnswer };
