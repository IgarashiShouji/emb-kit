'use strict';
// the conditions of the camera pictures (#37): what ekit-cam says in cam/events.json ("rules", "types"), changed through "setting"
// (ekit-setting: "cam add LINE", "cam del LINE", "cam types LIST"). Uses $, el, line and names of timeline.html, pageLang of regdefs.js.
const CONDT = {
  ja:{
  open:'撮影の条件', title:'カメラの画像を残す条件', types:'通信の問題', crc:'CRC エラー、HART のチェックサムと途中切れ', exception:'例外応答', noanswer:'応答なし', none:'条件はまだありません。', del:'削除', add:'追加', shut:'閉じる', fresh:'条件を追加',
  hreg:'データの値（HART）', hall:'空欄：すべて', haddr:'アドレス（空欄：すべて）', hcmd:'コマンド（* ：すべて）', hpre:'要求データの先頭（16 進、省略可）', area:'場所', areas:{ D:'応答のデータ', S:'ステータス', Q:'要求のデータ' }, off:'何バイト目（0 から）',
  hintHart:'応答のデータは、ステータス 2 バイトの後を 0 バイト目とします。条件に入ったときに 1 回撮ります（機器とコマンドごと）。ビットは、最初から立っていても撮ります。', hintHartPat:'プリアンブルとチェックサムを除いた 16 進の文字列と比べます。例: ^0283C8（アドレス 3 へのコマンド 200 の要求）。空白と \\ と " は使えません。',
  reg:'レジスタの値', pat:'データの並び（正規表現）', all:'すべてのポート', defs:'レジスタ定義から選ぶ', addr:'アドレス', slave:'スレーブ', port:'ポート', kind:'種類', fmt:'形式', order:'バイトの並び', orders:{ '':'ビッグエンディアン', le:'リトルエンディアン', swap:'ワード入れ替え', 'le,swap':'バイト入れ替え', swap2:'32 ビットごとにワード入れ替え' }, name:'名前（省略可）', cond:'条件', mask:'マスク',
  ops:{ out:'範囲の外になった', '&':'ビットが立った', '>':'> より大きい', '>=':'≧ 以上', '<':'< より小さい', '<=':'≦ 以下', '==':'= 等しくなった', '!=':'≠ 等しくなくなった', change:'変化した' }, lo:'下限', hi:'上限', val:'値',
  now:v => `現在の値 ${v}`, never:'まだ読まれていません', met:n => `成立 ${n} 回`, fixed:'設定ファイルの条件', hits:(n, m) => `画面にある ${m} フレームのうち ${n} 個が一致`, bad:'正規表現が正しくありません', refused:'追加できません（書き方の誤り、または既にある条件）: ', busy:'変えています…',
  hintReg:'マスターが読み書きした値だけを調べます。条件に入ったときに 1 回撮ります。範囲の外には NaN も含みます。', hintPat:'CRC を除いた 16 進の文字列と比べます。例: ^0106012C（スレーブ 1、FC06、レジスタ 0x012C への書き込み）。空白と \\ と " は使えません。',
  all2:'この設定は、画面を見ているすべての人に共通です。問題の後の 30 秒間は、次の画像を撮りません。例外応答などが続く機器では、上のチェックを外してください。'
  },
  zh:{
  open:'拍摄条件', title:'保存相机图像的条件', types:'通信问题', crc:'CRC 错误、HART 校验和错误及不完整的帧', exception:'异常响应', noanswer:'无响应', none:'尚无条件。', del:'删除', add:'添加', shut:'关闭', fresh:'添加条件',
  hreg:'数据的值（HART）', hall:'空：全部', haddr:'地址（空：全部）', hcmd:'命令（*：全部）', hpre:'请求数据的开头（十六进制，可省略）', area:'位置', areas:{ D:'响应数据', S:'状态', Q:'请求数据' }, off:'第几个字节（从 0 开始）',
  hintHart:'响应数据从 2 个状态字节之后算作第 0 字节。条件开始成立时拍摄一次（按设备和命令分别判断）。位在第一次读取时已为 1 也会拍摄。', hintHartPat:'与不含前导码和校验和的十六进制字符串比较。例：^0283C8（对地址 3 的命令 200 的请求）。不能使用空格、\\ 和 "。',
  reg:'寄存器的值', pat:'帧数据（正则表达式）', all:'所有端口', defs:'从寄存器定义中选择', addr:'地址', slave:'从站', port:'端口', kind:'类型', fmt:'格式', order:'字节顺序', orders:{ '':'大端', le:'小端', swap:'字交换', 'le,swap':'字节交换', swap2:'每 32 位内字交换' }, name:'名称（可省略）', cond:'条件', mask:'掩码',
  ops:{ out:'超出范围', '&':'位变为 1', '>':'> 大于', '>=':'≧ 大于等于', '<':'< 小于', '<=':'≦ 小于等于', '==':'= 变为相等', '!=':'≠ 变为不等', change:'发生变化' }, lo:'下限', hi:'上限', val:'值',
  now:v => `当前值 ${v}`, never:'尚未被读取', met:n => `成立 ${n} 次`, fixed:'设置文件中的条件', hits:(n, m) => `画面上的 ${m} 帧中有 ${n} 帧匹配`, bad:'正则表达式不正确', refused:'无法添加（写法有误，或该条件已存在）：', busy:'正在更改…',
  hintReg:'仅检查主站读取或写入的值。条件开始成立时拍摄一次。NaN 也视为超出范围。', hintPat:'与不含 CRC 的十六进制字符串比较。例：^0106012C（从站 1，FC06，写入寄存器 0x012C）。不能使用空格、\\ 和 "。',
  all2:'此设置对所有使用本页面的人生效。发生问题后的 30 秒内不会再次拍摄。如果设备持续返回异常响应等，请取消上面的相应勾选。'
  },
  en:{
  open:'Picture conditions', title:'When pictures of the camera are kept', types:'problems of the line', crc:'CRC error, HART check byte and cut off', exception:'exception', noanswer:'no answer', none:'No conditions yet.', del:'Delete', add:'Add', shut:'Close', fresh:'New condition',
  hreg:'value in the data (HART)', hall:'empty: all', haddr:'address (empty: all)', hcmd:'command (*: all)', hpre:'start of the request data (hex, optional)', area:'place', areas:{ D:'response data', S:'status', Q:'request data' }, off:'byte (from 0)',
  hintHart:'Byte 0 of the response data is the one after the 2 status bytes. One picture series when the condition starts to be met, for each device and command. A bit counts also when it is on from the first value.', hintHartPat:'Compared with the hex digits of a frame without its preamble and check byte. Example: ^0283C8 (a request of command 200 to address 3). No blanks, \\ or ".',
  reg:'value of a register', pat:'bytes of a frame (regular expression)', all:'all ports', defs:'from the register definitions', addr:'address', slave:'slave', port:'port', kind:'kind', fmt:'format', order:'order of the bytes', orders:{ '':'big endian', le:'little endian', swap:'words swapped', 'le,swap':'bytes swapped', swap2:'words swapped in each 32 bits' }, name:'name (optional)', cond:'condition', mask:'mask',
  ops:{ out:'goes out of the range', '&':'a bit goes on', '>':'> greater', '>=':'≧ at least', '<':'< less', '<=':'≦ at most', '==':'= becomes equal', '!=':'≠ becomes different', change:'changes' }, lo:'low limit', hi:'high limit', val:'value',
  now:v => `value ${v}`, never:'not read yet', met:n => `met ${n} times`, fixed:'of the options file', hits:(n, m) => `${n} of the ${m} frames on the screen match`, bad:'not a regular expression', refused:'not added (not understood, or there already): ', busy:'changing…',
  hintReg:'Only values that the master reads or writes are seen. One picture series when the condition starts to be met. NaN is out of every range.', hintPat:'Compared with the hex digits of a frame without its CRC. Example: ^0106012C (slave 1, FC06, a write to register 0x012C). No blanks, \\ or ".',
  all2:'These settings are for everyone who uses this page. No new pictures for 30 s after a problem: when a device gives exceptions all the time, take the mark above off.'
  }
}, CT = CONDT[pageLang()];
const CFMT = { B:'B uint8', C:'C int8', W:'W uint16', S:'S int16', D:'D uint32', I:'I int32', F:'F float', Q:'Q uint64', J:'J int64', V:'V double' };
// how the bytes of the value (A: the highest) come on the line
const CORD = { 0:{ '':'A' }, 1:{ '':'AB', le:'BA' }, 2:{ '':'ABCD', le:'DCBA', swap:'CDAB', 'le,swap':'BADC' }, 4:{ '':'ABCDEFGH', le:'HGFEDCBA', swap:'GHEFCDAB', 'le,swap':'BADCFEHG', swap2:'CDABGHEF' } };
class Conditions {
  constructor() {
    this.key = ''; this.data = null; this.busy = false;
    const d = this.dlg = el('dialog'), f = {}, pick = (id, opts) => { const s = el('select'); s.append(...opts.map(([v, t]) => { const o = el('option', t); o.value = v; return o; })); s.title = s.ariaLabel = CT[id]; return f[id] = s; };
    const text = (id, cls, hint) => { const i = el('input', undefined, cls); i.placeholder = hint || CT[id]; i.title = i.ariaLabel = CT[id]; i.autocomplete = 'off'; i.spellcheck = false; return f[id] = i; };
    const box = (...c) => { const e = el('div'); e.append(...c); return e; };
    d.id = 'cond'; this.f = f;
    this.types = box(el('b', CT.types), ...['crc', 'exception', 'noanswer'].map(t => { const l = el('label'), c = el('input'); c.type = 'checkbox'; c.dataset.t = t; c.onchange = () => this.setTypes(); l.append(c, ' ' + CT[t]); return l; }));
    this.list = el('div'); this.list.id = 'cond-list'; this.err = el('p', '', 'err'); this.err.setAttribute('role', 'alert'); this.hint = el('p'); this.hits = el('span');
    const set = el('fieldset'), leg = el('legend', CT.fresh), what = pick('kindOf', [['R', CT.reg], ['P', CT.pat]]);
    what.ariaLabel = CT.fresh; what.title = '';
    this.regBox = el('div'); this.regBox.style.display = 'block';
    this.regBox.append(box(pick('defs', [['', CT.defs]])), box(pick('kind', [['HR', 'Holding Register'], ['IR', 'Input Register']]), el('span', CT.slave), text('slave', 'num', '1'), el('span', CT.addr), text('addr', 'num', '100 / 0x64'), el('span', CT.addr), text('haddr', 'num', CT.hall), el('span', 'CMD'), text('hcmd', 'num', '200 / *'), pick('area', Object.entries(CT.areas)), el('span', CT.off), text('off', 'num', '0'), text('hpre', 'num'), pick('fmt', Object.entries(CFMT)), pick('order', Object.entries(CT.orders))),
      box(pick('cond', Object.entries(CT.ops)), text('lo', 'num'), text('hi', 'num'), text('val', 'num'), text('mask', 'num', '0x8001')));
    this.bits = el('div'); this.bits.id = 'cond-bits'; this.regBox.append(this.bits);
    this.patBox = box(text('regex', 'wide', '^0106012C'), this.hits);
    this.go = el('button', CT.add); this.go.onclick = () => this.add();
    set.append(leg, box(what, pick('port', [])), this.regBox, this.patBox, box(text('name', 'wide'), this.go), this.hint);
    const shut = el('button', CT.shut); shut.onclick = () => d.close();
    d.append(el('h2', CT.title), this.types, this.list, set, this.err, el('p', CT.all2), shut); this.types.style.cssText = 'display:flex;flex-wrap:wrap;gap:4px 14px';
    document.body.append(d);
    f.haddr.style.width = '9em'; f.hcmd.style.width = '5em'; f.off.style.width = '4em'; f.hpre.style.width = '20em'; f.hcmd.value = '*'; f.off.value = '0';
    what.onchange = f.area.onchange = f.cond.onchange = f.fmt.onchange = f.port.onchange = () => this.form(); f.regex.oninput = () => this.test(); f.name.maxLength = 20;
    f.defs.onchange = () => this.fromDef(); f.mask.oninput = () => this.ticks();
    $('cond-open').textContent = CT.open; $('cond-open').onclick = () => { this.err.textContent = ''; this.form(); d.showModal(); };
  }
  // d: events.json, null: there is no camera; without "rules" it is an older ekit-cam
  update(d) {
    this.data = d && d.rules ? d : null; $('cond-open').hidden = !this.data;
    if (!this.data) return;
    const key = JSON.stringify([d.rules, d.types, this.busy]); if (key === this.key) return; this.key = key;
    this.types.querySelectorAll('input').forEach(c => { c.checked = d.types.split(',').includes(c.dataset.t); c.disabled = this.busy; });
    const focus = document.activeElement && document.activeElement.dataset.line;
    this.list.replaceChildren(...(d.rules.length ? d.rules.map(r => {
      const e = el('div'), m = /^(.) (\S+)(?: (.*))?$/.exec(r.line), b = el('button', CT.del);
      if (m[3]) e.append(el('b', m[3]));
      e.append(el('code', m[2].replace(/^\*,/, CT.all + ', ').replace(/,/, ', ')), el('span', [m[1] === 'R' && (r.value === '' ? CT.never : CT.now(r.value)), CT.met(r.met), r.fixed && CT.fixed].filter(Boolean).join('  ')));
      if (!r.fixed) { b.disabled = this.busy; b.dataset.line = r.line; b.onclick = () => this.send('cam del ' + r.line); e.append(b); }
      return e;
    }) : [el('p', CT.none)]));
    if (focus) { const b = [...this.list.querySelectorAll('button')].find(x => x.dataset.line === focus); if (b) b.focus(); }
  }
  hart() { return protos[this.f.port.value] === 'hart'; }
  form() {
    const f = this.f, reg = f.kindOf.value === 'R', op = f.cond.value, old = f.port.value, ps = [...names.filter(n => !reg || protos[n] !== 'unknown').map(n => [n, n]), ...(reg ? [] : [['*', CT.all]])];
    f.port.replaceChildren(...ps.map(([v, t]) => { const o = el('option', t); o.value = v; return o; })); if (ps.some(p => p[0] === old)) f.port.value = old;
    this.regBox.hidden = !reg; this.regBox.style.display = reg ? 'block' : 'none'; this.patBox.hidden = reg; const hart = this.hart();
    this.hint.textContent = reg ? (hart ? CT.hintHart : CT.hintReg) : f.port.value === '*' && Object.values(protos).includes('hart') ? CT.hintPat + ' HART: ' + CT.hintHartPat : hart ? CT.hintHartPat : CT.hintPat;
    f.kindOf.options[0].textContent = hart ? CT.hreg : CT.reg;
    // the fields of a register or those of a HART frame; 8 bit formats are for HART only
    for (const id of ['kind', 'slave', 'addr']) f[id].hidden = hart; for (const id of ['haddr', 'hcmd', 'area', 'off', 'hpre']) f[id].hidden = !hart;
    f.slave.previousElementSibling.hidden = f.addr.previousElementSibling.hidden = hart; for (const id of ['haddr', 'hcmd', 'off']) f[id].previousElementSibling.hidden = !hart;
    for (const o of f.fmt.options) if ('BC'.includes(o.value)) o.hidden = o.disabled = !hart;
    if (hart !== this.was) { this.was = hart; f.fmt.value = hart ? 'B' : 'W'; }
    const FM = f.fmt.value, ord = CORD['BC'.includes(FM) ? 0 : 'WS'.includes(FM) ? 1 : 'DIF'.includes(FM) ? 2 : 4];
    f.order.hidden = 'BC'.includes(FM);
    for (const o of f.order.options) { o.hidden = o.disabled = !(o.value in ord); if (!o.hidden) o.textContent = `${CT.orders[o.value]} (${ord[o.value]})`; }
    if (f.order.selectedOptions[0].disabled) f.order.value = f.order.value.startsWith('le') ? 'le' : ''; f.lo.hidden = f.hi.hidden = op !== 'out'; f.mask.hidden = this.bits.hidden = op !== '&'; f.val.hidden = ['out', '&', 'change'].includes(op);
    for (const o of f.cond.options) if (o.value === '&') o.disabled = !'BCWSDI'.includes(FM);
    if (op === '&' && !'BCWSDI'.includes(FM)) { f.cond.value = 'out'; this.form(); return; }
    const n = 'BC'.includes(FM) ? 8 : 'WS'.includes(FM) ? 16 : 32;
    if (this.bits.children.length !== n) this.bits.replaceChildren(...Array.from({ length:n }, (_, i) => { const l = el('label', String(n - 1 - i)), c = el('input'); c.type = 'checkbox'; c.dataset.bit = n - 1 - i; c.onchange = () => this.toMask(); l.append(c); return l; }));
    const items = reg && !hart ? this.items() : [];
    f.defs.hidden = !items.length; f.defs.replaceChildren(...[['', CT.defs], ...items.map((x, i) => [i, `${x.text}  ${x.fmt}`])].map(([v, t]) => { const o = el('option', t); o.value = v; return o; }));
    this.ticks(); this.test();
  }
  // the definitions of the port with one value that a condition can have
  items() {
    const out = [];
    for (const it of line.port(this.f.port.value).defs.items) {
      if (!/^[WSDIFQJVwsdifqjv]$/.test(it.fmt)) continue;
      const k = (it.kind || '').toUpperCase(), name = it.names[0] || '';
      out.push({ it, k, name, fmt:it.fmt, text:`${k}${it.slave ? ':S' + it.slave : ''}:${it.start} ${name}` });
    }
    return out;
  }
  fromDef() {
    const x = this.items()[Number(this.f.defs.value)], f = this.f; if (this.f.defs.value === '' || !x) return;
    const keep = f.defs.value; f.kind.value = x.k; if (x.it.slave) f.slave.value = x.it.slave; f.addr.value = x.it.start; f.name.value = x.name.slice(0, 20); const big = x.fmt.toUpperCase(), swap = x.it.n > 1 && x.it.swap || '';
    f.fmt.value = big; this.form(); f.order.value = [big === x.fmt ? '' : 'le', swap].filter(Boolean).join(); if (!f.order.value && swap) { this.err.textContent = `${x.fmt} ${swap}: -`; } this.form(); f.defs.value = keep;
  }
  toMask() { let m = 0; this.bits.querySelectorAll('input').forEach(c => { if (c.checked) m += 2 ** Number(c.dataset.bit); }); this.f.mask.value = m ? '0x' + m.toString(16).toUpperCase() : ''; }
  ticks() { const m = Number(this.f.mask.value) || 0; this.bits.querySelectorAll('input').forEach(c => { c.checked = Math.floor(m / 2 ** Number(c.dataset.bit)) % 2 === 1; }); }
  // the same rule as in ekit-cam: a match starts at a whole byte
  test() {
    const x = this.f.regex.value, p = this.f.port.value; if (!x) { this.hits.textContent = ''; return; }
    let re; try { re = new RegExp(x, 'ig'); } catch { this.hits.textContent = CT.bad; return; }
    const rows = line.rows.filter(r => r.hex && (p === '*' || r.port === p)), hit = h => { for (let m, i = 0; i <= h.length; i = m.index + 1) { re.lastIndex = i; m = re.exec(h); if (!m) return false; if (m.index % 2 === 0) return true; } return false; };
    this.hits.textContent = CT.hits(rows.filter(r => r.hart ? r.op && hit(r.hex.replace(/^(FF)+/, '').slice(0, -2)) : hit(r.hex.slice(0, -4))).length, rows.length);
  }
  add() {
    const f = this.f, v = id => f[id].value.trim(), name = v('name').replace(/["\\]/g, ''); let l;
    if (v('kindOf') === 'P') l = `P ${v('port')},${v('regex')}`;
    else {
      const op = v('cond'), c = op === 'out' ? `${v('lo')}..${v('hi')}` : op === '&' ? '&' + v('mask') : op === 'change' ? op : op + v('val');
      const place = this.hart() ? `HART:${v('haddr') ? 'A' + v('haddr').replace(/^A/i, '') + ':' : ''}C${v('hcmd') || '*'}${v('hpre') ? '/' + v('hpre').replace(/\s/g, '') : ''}:${v('area')}${v('off') || 0}` : `${v('kind')}:S${v('slave') || 1}:${v('addr')}`;
      l = `R ${v('port')},${place},${v('order').startsWith('le') ? v('fmt').toLowerCase() : v('fmt')}${v('order').replace(/^le,?/, '').replace(/^(?=.)/, ',')},${c}`;
    }
    if (/\s/.test(l.slice(2))) { this.err.textContent = `error: ${l}`; return; }
    this.send('cam add ' + l + (name ? ' ' + name : ''), () => { f.name.value = ''; });
  }
  setTypes() { this.send('cam types ' + ([...this.types.querySelectorAll('input')].filter(c => c.checked).map(c => c.dataset.t).join() || 'none')); }
  async send(body, done) {
    if (this.busy) return;
    this.busy = this.go.disabled = true; this.err.textContent = CT.busy; let text;
    try {
      const r = await fetch('setting', { method:'POST', headers:{ 'X-Ekit':'1', 'Content-Type':'text/plain' }, body, signal:AbortSignal.timeout ? AbortSignal.timeout(15000) : undefined });
      text = (await r.text()).trim(); if (r.ok && text.startsWith('ok')) text = ''; else if (!text.startsWith('error')) text = 'HTTP ' + r.status;
    } catch (x) { text = x.message; }
    if (!text && done) done();
    await new Promise(r => setTimeout(r, 600));                                  // ekit-cam looks at the file 4 times a second
    this.busy = this.go.disabled = false; this.err.textContent = text.replace(/^error: not understood, or there already: /, CT.refused); this.key = ''; cam.next = 0; await cam.poll().catch(() => {});
  }
}
