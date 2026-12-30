// Trình soạn thảo mã tự viết: textarea + lớp tô màu, số dòng, đánh dấu lỗi, tìm/thay, gợi ý, tự thụt lề, ghép ngoặc
import { highlightAll, KEYWORDS, TYPES, LITERALS, esc } from './highlight.js';

const PAIRS = { '(': ')', '[': ']', '{': '}', '"': '"' };
const CLOSERS = new Set([')', ']', '}']);
const SNIPPETS = [
  ['if', 'if ($0) {\n    \n}'], ['ifelse', 'if ($0) {\n    \n} else {\n    \n}'], ['while', 'while ($0) {\n    \n}'],
  ['define', 'define $0() {\n    \n}'], ['entry', 'entry {\n    $0\n}'], ['class', 'class $0 {\n    public {\n        \n    }\n}'],
  ['obj', 'obj $0 {\n    public {\n        \n    }\n}'], ['global', 'global {\n    $0\n}'], ['var', 'var {\n    $0\n}'],
];

export class CodeEditor {
  constructor(root, opts = {}) {
    this.root = root; this.opts = opts;
    root.classList.add('ed');
    root.innerHTML = `
      <div class="ed-gutter"><div class="ed-gutter-in"></div></div>
      <div class="ed-body"><div class="ed-inner">
        <div class="ed-ov"></div><pre class="ed-hl" aria-hidden="true"></pre>
        <textarea class="ed-ta" spellcheck="false" autocapitalize="off" autocomplete="off" autocorrect="off" wrap="off"></textarea>
      </div></div>
      <div class="ed-find" hidden>
        <input class="f-q" placeholder="Tìm" spellcheck="false"><span class="f-cnt"></span>
        <button class="f-prev" title="Trước (Shift+Enter)">↑</button><button class="f-next" title="Sau (Enter)">↓</button>
        <button class="f-case" title="Phân biệt hoa thường">Aa</button><button class="f-re" title="Biểu thức chính quy">.*</button>
        <button class="f-close" title="Đóng (Esc)">✕</button>
        <input class="f-r" placeholder="Thay bằng" spellcheck="false"><button class="f-rep">Thay</button><button class="f-all">Thay hết</button>
      </div>
      <div class="ed-ac" hidden></div>`;
    this.gutter = root.querySelector('.ed-gutter-in'); this.body = root.querySelector('.ed-body');
    this.ov = root.querySelector('.ed-ov'); this.hl = root.querySelector('.ed-hl'); this.ta = root.querySelector('.ed-ta');
    this.find = root.querySelector('.ed-find'); this.acEl = root.querySelector('.ed-ac');
    this.markers = []; this.fq = { text: '', cs: false, re: false }; this.acItems = []; this.acSel = 0;
    this.cfg = { autoClose: true, autoComplete: true };
    this.fontSize = opts.fontSize || 14;
    this.setFont(this.fontSize);
    this.ta.addEventListener('input', () => this.changed());
    this.ta.addEventListener('keydown', (e) => this.keydown(e));
    this.ta.addEventListener('keyup', () => this.cursorMoved());
    this.ta.addEventListener('click', () => { this.hideAc(); this.cursorMoved(); });
    this.ta.addEventListener('blur', () => setTimeout(() => this.hideAc(), 150));
    this.ta.addEventListener('paste', (e) => { const t = e.clipboardData.getData('text'); if (t.includes('\t') || t.includes('\r')) { e.preventDefault(); this.insert(t.replace(/\r\n?/g, '\n').replace(/\t/g, '    ')); } });
    this.body.addEventListener('scroll', () => { this.gutter.style.transform = `translateY(${-this.body.scrollTop}px)`; });
    this.ta.addEventListener('scroll', () => { this.ta.scrollTop = 0; this.ta.scrollLeft = 0; });
    this.initFind();
    new ResizeObserver(() => this.layout()).observe(this.body);
    this.render();
  }
  // ---------- cơ bản ----------
  get value() { return this.ta.value; }
  setText(t) { this.ta.value = t.replace(/\r\n?/g, '\n').replace(/\t/g, '    '); this.render(); this.cursorMoved(); }
  getText() { return this.ta.value; }
  focus() { this.ta.focus(); }
  setFont(px) {
    this.fontSize = Math.max(9, Math.min(32, px));
    this.root.style.setProperty('--ed-fs', this.fontSize + 'px');
    const p = document.createElement('span'); p.className = 'ed-probe'; p.textContent = 'M'.repeat(20);
    this.root.appendChild(p);
    const r = p.getBoundingClientRect();
    this.cw = r.width / 20 || 8; this.lh = r.height || 20;
    p.remove();
    this.render();
  }
  changed() { this.render(); this.cursorMoved(); this.opts.onChange && this.opts.onChange(this.ta.value); this.maybeAc(); }
  cursorMoved() {
    const { line, col } = this.posOf(this.ta.selectionStart);
    this.drawOverlay();
    this.opts.onCursor && this.opts.onCursor(line, col, Math.abs(this.ta.selectionEnd - this.ta.selectionStart), this.ta.value.split('\n').length);
  }
  posOf(off) {
    const before = this.ta.value.slice(0, off);
    const line = before.split('\n').length;
    return { line, col: off - (before.lastIndexOf('\n') + 1) + 1 };
  }
  offsetOf(line, col) {
    const L = this.ta.value.split('\n');
    let o = 0;
    for (let i = 0; i < Math.min(line - 1, L.length); i++) o += L[i].length + 1;
    return o + Math.min(col - 1, (L[line - 1] || '').length);
  }
  insert(text) {
    this.ta.focus();
    if (!document.execCommand || !document.execCommand('insertText', false, text)) {
      const s = this.ta.selectionStart, e = this.ta.selectionEnd;
      this.ta.setRangeText(text, s, e, 'end'); this.changed();
    }
  }
  replaceRange(s, e, text, selS, selE) {
    this.ta.setSelectionRange(s, e);
    this.insert(text);
    if (selS !== undefined) this.ta.setSelectionRange(selS, selE === undefined ? selS : selE);
    this.cursorMoved();
  }
  gotoLine(line, col = 1) {
    const o = this.offsetOf(line, col);
    this.ta.focus(); this.ta.setSelectionRange(o, o);
    const y = (line - 1) * this.lh;
    if (y < this.body.scrollTop + 10 || y > this.body.scrollTop + this.body.clientHeight - this.lh * 3) this.body.scrollTop = Math.max(0, y - this.body.clientHeight / 3);
    this.cursorMoved();
  }
  setMarkers(m) { this.markers = m; this.drawOverlay(); this.renderGutter(); }
  // ---------- vẽ ----------
  render() {
    const text = this.ta.value;
    const lines = highlightAll(text);
    this.hl.innerHTML = lines.map((h) => `<div class="ln">${h || ' '}</div>`).join('') ;
    this.nLines = lines.length;
    this.maxLen = text.split('\n').reduce((m, l) => Math.max(m, l.length), 0);
    this.layout();
    this.renderGutter();
    this.drawOverlay();
  }
  layout() {
    const inner = this.ta.parentElement;
    inner.style.height = Math.max(this.body.clientHeight, this.nLines * this.lh + this.lh * 3) + 'px';
    inner.style.width = Math.max(this.body.clientWidth, this.maxLen * this.cw + 80) + 'px';
  }
  renderGutter() {
    const errLines = new Set(this.markers.map((m) => m.line));
    let h = '';
    for (let i = 1; i <= this.nLines; i++) h += `<div class="gl${errLines.has(i) ? ' gerr' : ''}">${i}</div>`;
    this.gutter.innerHTML = h;
    const w = String(this.nLines).length;
    this.root.querySelector('.ed-gutter').style.width = (Math.max(3, w) * this.cw + 28) + 'px';
  }
  box(cls, line, col, len, title) {
    return `<div class="${cls}" style="top:${(line - 1) * this.lh}px;left:${(col - 1) * this.cw}px;width:${Math.max(1, len) * this.cw}px;height:${this.lh}px"${title ? ` title="${esc(title)}"` : ''}></div>`;
  }
  drawOverlay() {
    const v = this.ta.value, s = this.ta.selectionStart;
    const { line } = this.posOf(s);
    let h = `<div class="cur-line" style="top:${(line - 1) * this.lh}px;height:${this.lh}px"></div>`;
    const L = v.split('\n');
    for (const m of this.markers) {
      const t = L[m.line - 1] || '';
      let c = Math.min(m.col, t.length + 1), end = c;
      while (end <= t.length && /[A-Za-z0-9_\u0080-\uffff]/.test(t[end - 1])) end++;
      if (end === c) end = Math.min(t.length + 1, c + 1);
      h += this.box('squig', m.line, c, Math.max(1, end - c), m.msg);
    }
    // ghép ngoặc
    if (this.ta.selectionStart === this.ta.selectionEnd) {
      for (const o of [s - 1, s]) {
        const ch = v[o];
        if (!ch) continue;
        const pair = this.matchBracket(v, o);
        if (pair !== null) {
          for (const k of [o, pair]) { const p = this.posOf(k); h += this.box('bm', p.line, p.col, 1); }
          break;
        }
      }
    }
    // kết quả tìm kiếm
    if (!this.find.hidden && this.fq.text) {
      for (const [i, m] of this.matches().entries()) {
        const p = this.posOf(m.index);
        const ml = m[0].split('\n');
        if (ml.length === 1) h += this.box(i === this.curMatch ? 'fm fm-cur' : 'fm', p.line, p.col, m[0].length);
      }
    }
    this.ov.innerHTML = h;
  }
  matchBracket(v, o) {
    const open = '([{', close = ')]}';
    const ch = v[o];
    let i = open.indexOf(ch), dir = 1;
    if (i < 0) { i = close.indexOf(ch); dir = -1; if (i < 0) return null; }
    const a = ch, b = dir === 1 ? close[i] : open[i];
    let depth = 0;
    for (let k = o; k >= 0 && k < v.length; k += dir) {
      const c = v[k];
      if (c === '"' ) { // bỏ qua chuỗi trên cùng dòng
        let j = k + dir; while (j >= 0 && j < v.length && v[j] !== '"' && v[j] !== '\n') j += dir;
        if (v[j] === '"') k = j; continue;
      }
      if (c === a) depth++;
      else if (c === b) { depth--; if (depth === 0) return k; }
    }
    return null;
  }
  // ---------- bàn phím ----------
  lineBounds(s, e) {
    const v = this.ta.value;
    const ls = v.lastIndexOf('\n', s - 1) + 1;
    let le = v.indexOf('\n', e > s && v[e - 1] === '\n' ? e - 1 : e);
    if (le < 0) le = v.length;
    return [ls, le];
  }
  keydown(e) {
    const ta = this.ta, v = ta.value, s = ta.selectionStart, en = ta.selectionEnd;
    const ctrl = e.ctrlKey || e.metaKey;
    if (!this.acEl.hidden) {
      if (e.key === 'ArrowDown') { e.preventDefault(); this.acSel = (this.acSel + 1) % this.acItems.length; this.drawAc(); return; }
      if (e.key === 'ArrowUp') { e.preventDefault(); this.acSel = (this.acSel - 1 + this.acItems.length) % this.acItems.length; this.drawAc(); return; }
      if (e.key === 'Enter' || e.key === 'Tab') { e.preventDefault(); this.acceptAc(); return; }
      if (e.key === 'Escape') { e.preventDefault(); this.hideAc(); return; }
    }
    if (ctrl && !e.shiftKey && !e.altKey) {
      const k = e.key.toLowerCase();
      if (k === 'f' || k === 'h') { e.preventDefault(); this.openFind(k === 'h'); return; }
      if (k === 'g') { e.preventDefault(); const n = parseInt(prompt('Đến dòng:'), 10); if (n > 0) this.gotoLine(n); return; }
      if (k === 'd') { e.preventDefault(); const [ls, le] = this.lineBounds(s, en); const blk = v.slice(ls, le); this.replaceRange(le, le, '\n' + blk, le + 1 + (s - ls), le + 1 + (en - ls)); return; }
      if (k === '/') { e.preventDefault(); this.toggleComment(); return; }
      if (k === ']') { e.preventDefault(); this.indentSel(false); return; }
      if (k === '[') { e.preventDefault(); this.indentSel(true); return; }
      if (k === '=' || k === '+') { e.preventDefault(); this.setFont(this.fontSize + 1); return; }
      if (k === '-') { e.preventDefault(); this.setFont(this.fontSize - 1); return; }
      if (k === ' ') { e.preventDefault(); this.maybeAc(true); return; }
    }
    if (e.altKey && (e.key === 'ArrowUp' || e.key === 'ArrowDown')) { e.preventDefault(); this.moveLines(e.key === 'ArrowUp' ? -1 : 1); return; }
    if (e.key === 'Tab') {
      e.preventDefault();
      if (s !== en || e.shiftKey) this.indentSel(e.shiftKey);
      else this.insert('    '.slice(0, 4 - ((s - (v.lastIndexOf('\n', s - 1) + 1)) % 4)));
      return;
    }
    if (e.key === 'Enter' && !ctrl && !e.shiftKey) {
      e.preventDefault();
      const ls = v.lastIndexOf('\n', s - 1) + 1;
      const cur = v.slice(ls, s);
      const ind = /^ */.exec(cur)[0];
      const prev = v[s - 1], next = v[en];
      if (prev === '{' && next === '}') {
        const txt = '\n' + ind + '    \n' + ind;
        this.replaceRange(s, en, txt, s + 1 + ind.length + 4);
      } else if (prev === '{' || /\{\s*$/.test(cur)) this.insert('\n' + ind + '    ');
      else this.insert('\n' + ind);
      return;
    }
    if (!ctrl && !e.altKey && this.cfg.autoClose) {
      if (PAIRS[e.key] !== undefined) {
        const cl = PAIRS[e.key];
        if (e.key === '"' && v[s] === '"' && s === en) { e.preventDefault(); ta.setSelectionRange(s + 1, s + 1); this.cursorMoved(); return; }
        if (s !== en) { e.preventDefault(); const sel = v.slice(s, en); this.replaceRange(s, en, e.key + sel + cl, s + 1, s + 1 + sel.length); return; }
        const nextCh = v[s];
        const wordBefore = /[A-Za-z0-9_]/.test(v[s - 1] || '');
        if (e.key === '"' && (wordBefore || (nextCh && /[A-Za-z0-9_"]/.test(nextCh)))) return;
        if (!nextCh || /[\s)\]};,]/.test(nextCh)) { e.preventDefault(); this.insert(e.key + cl); ta.setSelectionRange(s + 1, s + 1); this.cursorMoved(); return; }
      }
      if (CLOSERS.has(e.key) && v[s] === e.key && s === en) { e.preventDefault(); ta.setSelectionRange(s + 1, s + 1); this.cursorMoved(); return; }
      if (e.key === 'Backspace' && s === en && s > 0 && PAIRS[v[s - 1]] === v[s]) { e.preventDefault(); this.replaceRange(s - 1, s + 1, ''); return; }
      if (e.key === '}' && s === en) {  // giảm thụt lề khi gõ } ở dòng chỉ có khoảng trắng
        const ls = v.lastIndexOf('\n', s - 1) + 1;
        const cur = v.slice(ls, s);
        if (/^ +$/.test(cur) && cur.length >= 4) { e.preventDefault(); this.replaceRange(ls, s, cur.slice(4) + '}'); return; }
      }
    }
    if (e.key === 'Escape' && !this.find.hidden) { this.closeFind(); }
  }
  indentSel(out) {
    const v = this.ta.value, s = this.ta.selectionStart, e = this.ta.selectionEnd;
    const [ls, le] = this.lineBounds(s, e);
    const lines = v.slice(ls, le).split('\n');
    const res = lines.map((l) => (out ? l.replace(/^ {1,4}/, '') : (l.length ? '    ' + l : l)));
    const nt = res.join('\n');
    const d0 = res[0].length - lines[0].length, dAll = nt.length - (le - ls);
    this.replaceRange(ls, le, nt, Math.max(ls, s + d0), e + dAll);
  }
  toggleComment() {
    const v = this.ta.value, s = this.ta.selectionStart, e = this.ta.selectionEnd;
    const [ls, le] = this.lineBounds(s, e);
    const lines = v.slice(ls, le).split('\n');
    const all = lines.filter((l) => l.trim()).every((l) => /^\s*\/\//.test(l));
    const res = lines.map((l) => (!l.trim() ? l : all ? l.replace(/^(\s*)\/\/ ?/, '$1') : l.replace(/^(\s*)/, '$1// ')));
    const nt = res.join('\n');
    this.replaceRange(ls, le, nt, ls, ls + nt.length);
  }
  moveLines(dir) {
    const v = this.ta.value, s = this.ta.selectionStart, e = this.ta.selectionEnd;
    const [ls, le] = this.lineBounds(s, e);
    if (dir < 0 && ls === 0) return;
    if (dir > 0 && le >= v.length) return;
    const blk = v.slice(ls, le);
    if (dir < 0) {
      const ps = v.lastIndexOf('\n', ls - 2) + 1;
      const prev = v.slice(ps, ls - 1);
      this.replaceRange(ps, le, blk + '\n' + prev, s - (prev.length + 1), e - (prev.length + 1));
    } else {
      let ne = v.indexOf('\n', le + 1); if (ne < 0) ne = v.length;
      const next = v.slice(le + 1, ne);
      this.replaceRange(ls, ne, next + '\n' + blk, s + next.length + 1, e + next.length + 1);
    }
  }
  // ---------- gợi ý ----------
  wordAt() {
    const v = this.ta.value, s = this.ta.selectionStart;
    let b = s;
    while (b > 0 && /[A-Za-z0-9_\u0080-\uffff]/.test(v[b - 1])) b--;
    return { start: b, word: v.slice(b, s) };
  }
  maybeAc(force) {
    if (!this.cfg.autoComplete && !force) return this.hideAc();
    if (this.ta.selectionStart !== this.ta.selectionEnd) return this.hideAc();
    const { word } = this.wordAt();
    if (!force && word.length < 2) return this.hideAc();
    const seen = new Set(), items = [];
    const add = (label, kind, ins) => { if (!seen.has(label + kind) && label.toLowerCase().startsWith(word.toLowerCase()) && label !== word) { seen.add(label + kind); items.push({ label, kind, ins: ins || label }); } };
    for (const [n, body] of SNIPPETS) add(n, 'snippet', body);
    for (const k of KEYWORDS) add(k, 'từ khoá');
    for (const k of TYPES) add(k, 'kiểu');
    for (const k of LITERALS) add(k, 'hằng');
    for (const w of new Set(this.ta.value.match(/[A-Za-z_\u0080-\uffff][A-Za-z0-9_\u0080-\uffff]{2,}/g) || [])) add(w, 'từ trong file');
    if (!items.length) return this.hideAc();
    this.acItems = items.slice(0, 8); this.acSel = 0; this.drawAc();
  }
  drawAc() {
    const p = this.posOf(this.wordAt().start);
    this.acEl.hidden = false;
    this.acEl.innerHTML = this.acItems.map((it, i) => `<div class="ac-i${i === this.acSel ? ' sel' : ''}" data-i="${i}"><b>${esc(it.label)}</b><i>${it.kind}</i></div>`).join('');
    const top = p.line * this.lh - this.body.scrollTop + 2, left = (p.col - 1) * this.cw - this.body.scrollLeft + this.root.querySelector('.ed-gutter').offsetWidth + 8;
    this.acEl.style.top = top + 'px'; this.acEl.style.left = Math.max(4, left) + 'px';
    this.acEl.onmousedown = (ev) => { const d = ev.target.closest('.ac-i'); if (d) { ev.preventDefault(); this.acSel = +d.dataset.i; this.acceptAc(); } };
  }
  hideAc() { this.acEl.hidden = true; }
  acceptAc() {
    const it = this.acItems[this.acSel];
    this.hideAc();
    if (!it) return;
    const { start } = this.wordAt(), s = this.ta.selectionStart;
    const li = it.ins.indexOf('$0');
    let txt = it.ins.replace('$0', '');
    if (it.kind === 'snippet') {  // giữ thụt lề của dòng hiện tại
      const v = this.ta.value, ls = v.lastIndexOf('\n', start - 1) + 1, ind = /^ */.exec(v.slice(ls, start))[0];
      txt = txt.replace(/\n/g, '\n' + ind);
      this.replaceRange(start, s, txt, start + (li < 0 ? txt.length : li + (it.ins.slice(0, li).split('\n').length - 1) * ind.length));
    } else this.replaceRange(start, s, txt, start + txt.length);
  }
  // ---------- tìm / thay ----------
  initFind() {
    const q = (s) => this.find.querySelector(s);
    const upd = () => { this.fq.text = q('.f-q').value; this.curMatch = -1; this.drawOverlay(); this.updCount(); };
    q('.f-q').addEventListener('input', () => { upd(); this.jump(1, true); });
    q('.f-q').addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); this.jump(e.shiftKey ? -1 : 1); } if (e.key === 'Escape') this.closeFind(); });
    q('.f-r').addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); this.replaceOne(); } if (e.key === 'Escape') this.closeFind(); });
    q('.f-next').onclick = () => this.jump(1); q('.f-prev').onclick = () => this.jump(-1);
    q('.f-case').onclick = (e) => { this.fq.cs = !this.fq.cs; e.target.classList.toggle('on', this.fq.cs); upd(); };
    q('.f-re').onclick = (e) => { this.fq.re = !this.fq.re; e.target.classList.toggle('on', this.fq.re); upd(); };
    q('.f-close').onclick = () => this.closeFind();
    q('.f-rep').onclick = () => this.replaceOne(); q('.f-all').onclick = () => this.replaceAll();
    this.curMatch = -1;
  }
  openFind(replace) {
    this.find.hidden = false;
    this.find.classList.toggle('with-r', !!replace);
    const sel = this.ta.value.slice(this.ta.selectionStart, this.ta.selectionEnd);
    const qi = this.find.querySelector('.f-q');
    if (sel && !sel.includes('\n')) { qi.value = sel; this.fq.text = sel; }
    qi.focus(); qi.select(); this.drawOverlay(); this.updCount();
  }
  closeFind() { this.find.hidden = true; this.drawOverlay(); this.ta.focus(); }
  matches() {
    if (!this.fq.text) return [];
    let re;
    try { re = new RegExp(this.fq.re ? this.fq.text : this.fq.text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), this.fq.cs ? 'g' : 'gi'); } catch { return []; }
    const out = [];
    for (const m of this.ta.value.matchAll(re)) { if (!m[0].length) continue; out.push(m); if (out.length > 5000) break; }
    return out;
  }
  updCount() { const n = this.matches().length; this.find.querySelector('.f-cnt').textContent = this.fq.text ? (n ? `${Math.max(0, this.curMatch) + 1}/${n}` : 'không có') : ''; }
  jump(dir, fromCursor) {
    const ms = this.matches();
    if (!ms.length) { this.curMatch = -1; this.updCount(); return; }
    const pos = fromCursor ? this.ta.selectionStart : (dir > 0 ? this.ta.selectionEnd : this.ta.selectionStart - 1);
    let idx;
    if (dir > 0) { idx = ms.findIndex((m) => m.index >= pos); if (idx < 0) idx = 0; }
    else { idx = -1; for (let i = ms.length - 1; i >= 0; i--) if (ms[i].index <= pos) { idx = i; break; } if (idx < 0) idx = ms.length - 1; }
    this.curMatch = idx;
    const m = ms[idx];
    this.ta.setSelectionRange(m.index, m.index + m[0].length);
    const p = this.posOf(m.index), y = (p.line - 1) * this.lh;
    if (y < this.body.scrollTop || y > this.body.scrollTop + this.body.clientHeight - this.lh * 2) this.body.scrollTop = Math.max(0, y - this.body.clientHeight / 3);
    this.drawOverlay(); this.updCount();
  }
  replaceOne() {
    const ms = this.matches(), s = this.ta.selectionStart, e = this.ta.selectionEnd;
    const m = ms.find((x) => x.index === s && x[0].length === e - s);
    if (!m) { this.jump(1); return; }
    const r = this.find.querySelector('.f-r').value;
    this.ta.focus();
    this.replaceRange(s, e, this.fq.re ? m[0].replace(new RegExp(this.fq.text, this.fq.cs ? '' : 'i'), r) : r, s + r.length);
    this.jump(1, true);
  }
  replaceAll() {
    const ms = this.matches();
    if (!ms.length) return;
    const r = this.find.querySelector('.f-r').value;
    let re;
    try { re = new RegExp(this.fq.re ? this.fq.text : this.fq.text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), this.fq.cs ? 'g' : 'gi'); } catch { return; }
    const nv = this.ta.value.replace(re, this.fq.re ? r : () => r);
    this.ta.focus(); this.ta.setSelectionRange(0, this.ta.value.length); this.insert(nv);
    this.updCount();
  }
}
