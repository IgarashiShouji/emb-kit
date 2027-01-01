'use strict';
// a sequence chart (SVG) of the rows of Timeline (#32), for timeline.html: for each port a life line of the master and
// one of each slave, an arrow for each frame, from the top to the bottom in the order of time
const SEQ = { left: 190, lane: 130, right: 16, head: 44, row: 24, vals: 17, chr: 7.4 };
const SEQ_CSS = 'text{font:13px ui-monospace,monospace;fill:#1c2126}.q-dim{fill:#626b74}.q-err{fill:#c0292b}.q-warn{fill:#a15c00}.q-chg{fill:#8a5a00;font-weight:700}' +
  '.q-line{stroke:#b9c0c7}.q-port{stroke:#d5d9dd}.q-arrow{stroke:#1c2126;stroke-width:1.4}.q-arrow.q-err{stroke:#c0292b}.q-arrow.q-warn{stroke:#a15c00}.q-tip{fill:#1c2126}.q-tip.q-err{fill:#c0292b}.q-tip.q-warn{fill:#a15c00}' +
  '.q-box{fill:#f1f3f5;stroke:#b9c0c7}.q-box.q-err{fill:#fdecec;stroke:#c0292b}.q-lost{stroke:#a15c00;stroke-dasharray:5 4}';
const xml = s => String(s).replace(/[\x00-\x08\x0b\x0c\x0e-\x1f]/g, '.').replace(/[&<>"]/g, c => ({ '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;' })[c]);
const wide = s => { let n = 0; for (const c of s) n += c.codePointAt(0) > 0x2e7f ? 2 : 1; return n; };
const fit = (s, n) => { if (wide(s) <= n) return s; let out = '', w = 0; for (const c of s) { w += wide(c); if (w > n - 1) break; out += c; } return out + '…'; };

// hex as lines of n characters, LINES at most
const LINES = 8;
const hexLines = (hex, n) => {
  const b = hex.match(/../g) || [], k = Math.max(1, Math.floor((n + 1) / 3)), out = [];
  for (let i = 0; i < b.length; i += k) out.push(b.slice(i, i + k).join(' '));
  return out.length > LINES ? [...out.slice(0, LINES - 1), `… ${b.length} bytes`] : out;
};

// all: the rows that give the life lines (so that they stay when the rows on the screen change)
function lanes(all, ports, width) {
  const slaves = Object.fromEntries(ports.map(p => [p, new Set()]));
  for (const r of all) if (r.op && slaves[r.port]) slaves[r.port].add(r.slave);
  const list = [];
  for (const p of ports) {
    const s = [...slaves[p]].sort((a, b) => typeof a !== typeof b ? (typeof a === 'number' ? -1 : 1) : a < b ? -1 : 1);     // HART: also 5 byte addresses (text)
    list.push({ port: p, slave: null, first: true, only: !s.length }, ...s.map(x => ({ port: p, slave: x })));
  }
  const step = Math.max(SEQ.lane, list.length ? (width - SEQ.left - SEQ.right) / list.length : 0);
  list.forEach((l, i) => { l.x = Math.round(SEQ.left + step * (i + 0.5)); l.from = Math.round(SEQ.left + step * i); l.to = Math.round(SEQ.left + step * (i + 1)); });
  return { list, width: Math.round(SEQ.left + step * list.length + SEQ.right) };
}
function seqHead(l, T) {
  const out = [];
  for (const p of new Set(l.list.map(x => x.port))) {
    const g = l.list.filter(x => x.port === p);
    out.push(`<text x="${(g[0].from + g[g.length - 1].to) / 2}" y="15" text-anchor="middle" font-weight="700">${xml(p)}</text>`);
  }
  for (const x of l.list) if (!x.only) out.push(`<text x="${x.x}" y="35" text-anchor="middle">${xml(x.slave === null ? T.master : T.slave + ' ' + x.slave)}</text>`);
  return out.join('');
}
// label(r): the text of a frame; delta(s): the time since the row before
function seqBody(rows, l, T, label, delta) {
  const out = [], at = (p, s) => l.list.find(x => x.port === p && x.slave === s);
  let y = 0, last = null;
  for (const r of rows) {
    const vals = r.vals && r.vals.length ? r.vals : null, hex = r.raw || r.err, m = at(r.port, null), g = l.list.filter(x => x.port === r.port), end = g[g.length - 1];
    if (!m) continue;
    const bytes = r.kind === 'data' ? hexLines(r.hex, Math.floor((end.to - m.from - 24) / SEQ.chr)) : null, h = SEQ.row + (bytes ? (bytes.length - 1) * SEQ.vals : vals || (hex && r.op) ? SEQ.vals : 0);
    const mid = y + SEQ.row - 6, cls = r.err ? ' q-err' : r.op === 'write' ? ' q-warn' : '';
    out.push(`<text x="8" y="${mid}">${xml(r.date.slice(11))}</text>`);
    if (last !== null) out.push(`<text x="${SEQ.left - 8}" y="${mid}" text-anchor="end" class="q-dim">${xml(delta(Math.max(0, r.t - last)))}</text>`);
    last = r.t;
    if (r.lost) {
      out.push(`<line x1="${m.from + 6}" x2="${end.to - 6}" y1="${mid + 4}" y2="${mid + 4}" class="q-lost"/><text x="${m.from + 10}" y="${mid - 1}" class="q-warn">${xml(T.lost(r.lost))}</text>`);
    } else if (r.op) {
      const s = at(r.port, r.slave), a = r.dir === '>' ? m : s, b = r.dir === '>' ? s : m, d = b.x > a.x ? 1 : -1, x = Math.min(a.x, b.x) + 8, room = Math.floor((end.to - 4 - x) / SEQ.chr);     // not into the next port
      const full = label(r) + (vals ? '\n' + vals.map(v => `${v.chg ? '* ' : ''}${v.name}: ${v.text}`).join('\n') : '') + '\n' + r.hex.replace(/../g, '$& ');
      out.push(`<g><title>${xml(full)}</title><line x1="${a.x}" x2="${b.x - 6 * d}" y1="${mid + 4}" y2="${mid + 4}" class="q-arrow${cls}"/><path d="M${b.x} ${mid + 4}l${-9 * d} -4v8z" class="q-tip${cls}"/>` +
        `<text x="${x}" y="${mid - 1}"${cls ? ` class="${cls.trim()}"` : ''}>${xml(fit(label(r), room))}</text>`);
      if (vals) {                        // the changed ones first, as many as there is room for
        const list = vals.some(v => v.chg) ? [...vals.filter(v => v.chg), ...vals.filter(v => !v.chg)] : vals, parts = [];
        let left = room, n = 0;
        for (const v of list) {
          const t = `${v.name}: ${v.text}`, w = wide(t) + 2;
          if (n && w > left - 8) break;
          parts.push(`<tspan${v.chg ? ' class="q-chg"' : ' class="q-dim"'}>${xml(fit(t, left))}</tspan>`); left -= w; n++;
        }
        out.push(`<text x="${x}" y="${mid + SEQ.vals + 1}" xml:space="preserve">${parts.join('  ')}${n < list.length ? `<tspan class="q-dim">  … ${n}/${list.length}</tspan>` : ''}</text>`);
      } else if (hex) out.push(`<text x="${x}" y="${mid + SEQ.vals + 1}" class="q-dim">${xml(fit(r.hex.replace(/../g, '$& '), room))}</text>`);
      out.push('</g>');
    } else {                             // no direction: a box over the lines of the port; another protocol: only the bytes
      const w = end.to - m.from - 12, hx = r.hex.replace(/../g, '$& ').trim(), t = bytes ? hx : `${label(r)}  ${hx}`, list = bytes || [fit(t, Math.floor((w - 12) / SEQ.chr))], c = cls ? ` class="${cls.trim()}"` : '';
      out.push(`<g><title>${xml(t)}</title><rect x="${m.from + 6}" y="${y + 3}" width="${w}" height="${h - 5}" rx="3" class="q-box${cls}"/>${list.map((x, i) => `<text x="${m.from + 12}" y="${mid + i * SEQ.vals}"${c}>${xml(x)}</text>`).join('')}</g>`);
    }
    y += h;
  }
  const back = l.list.map(x => (x.first && x.from > SEQ.left ? `<line x1="${x.from}" x2="${x.from}" y1="0" y2="${y + 8}" class="q-port"/>` : '') + `<line x1="${x.x}" x2="${x.x}" y1="0" y2="${y + 8}" class="q-line"/>`).join('');
  return { svg: back + out.join(''), height: y + 8 };
}
const svgOf = (w, h, inner, style = '') => `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}">${style}${inner}</svg>`;
// a file of its own: white, with its style
function seqFile(l, body, T) {
  const h = SEQ.head + body.height;
  return svgOf(l.width, h, `<rect width="${l.width}" height="${h}" fill="#fff"/>${seqHead(l, T)}<g transform="translate(0 ${SEQ.head})">${body.svg}</g>`, `<style>${SEQ_CSS}</style>`);
}
if (typeof module !== 'undefined') module.exports = { lanes, seqHead, seqBody, seqFile, svgOf, fit, SEQ };
