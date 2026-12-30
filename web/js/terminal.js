// Terminal giả lập: hiểu tập con ANSI mà runtime 2oLang phát ra (SGR, di chuyển con trỏ, xoá màn hình, ẩn/hiện con trỏ)
// màu ANSI theo bảng GitHub; dùng biến CSS để tự đổi theo chủ đề sáng/tối
const PAL = ['var(--a0)','var(--a1)','var(--a2)','var(--a3)','var(--a4)','var(--a5)','var(--a6)','var(--a7)'];
const BRIGHT = ['var(--b0)','var(--b1)','var(--b2)','var(--b3)','var(--b4)','var(--b5)','var(--b6)','var(--b7)'];
const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

export class Terminal {
  constructor(el, opts = {}) {
    this.el = el;
    this.maxLines = opts.maxLines || 5000;
    this.cols = 80; this.rows = 24;
    this.dec = new TextDecoder('utf-8');
    this.onInputLine = null;
    this.reset();
    this._raf = 0;
    new ResizeObserver(() => this.measure()).observe(el);
    this.measure();
  }
  reset() {
    this.lines = [[]]; this.cy = 0; this.cx = 0; this.sy = 0;  // sy: dòng đầu của "màn hình" hiện tại
    this.fg = null; this.bold = false; this.curVisible = true; this.esc = null; this.pending = '';
    this.dec = new TextDecoder('utf-8');
    this.render();
  }
  measure() {
    const probe = document.createElement('span');
    probe.className = 'term-probe'; probe.textContent = 'MMMMMMMMMM';
    this.el.appendChild(probe);
    const w = probe.getBoundingClientRect().width / 10 || 8, h = probe.getBoundingClientRect().height || 16;
    probe.remove();
    const r = this.el.getBoundingClientRect();
    this.cols = Math.max(20, Math.floor((r.width - 16) / w));
    this.rows = Math.max(5, Math.floor((r.height - 8) / h));
  }
  // ---- ghi dữ liệu ----
  write(bytes) {
    const text = this.pending + this.dec.decode(bytes, { stream: true });
    this.pending = '';
    for (const ch of text) this.put(ch);
    this.schedule();
  }
  writeText(s) { for (const ch of s) this.put(ch); this.schedule(); }
  ensureLine(y) { while (this.lines.length <= y) this.lines.push([]); }
  put(ch) {
    if (this.esc !== null) { this.escChar(ch); return; }
    switch (ch) {
      case '\x1b': this.esc = ''; return;
      case '\n': this.cy++; this.cx = 0; this.ensureLine(this.cy); this.trim(); return;
      case '\r': this.cx = 0; return;
      case '\b': if (this.cx > 0) this.cx--; return;
      case '\t': { const n = 8 - (this.cx % 8); for (let i = 0; i < n; i++) this.putCell(' '); return; }
      case '\x07': return;
    }
    if (ch < ' ') return;
    this.putCell(ch);
  }
  putCell(ch) {
    if (this.cx >= this.cols) { this.cy++; this.cx = 0; this.ensureLine(this.cy); this.trim(); }
    this.ensureLine(this.cy);
    const L = this.lines[this.cy];
    while (L.length < this.cx) L.push({ c: ' ', fg: null, b: false });
    L[this.cx] = { c: ch, fg: this.fg, b: this.bold };
    this.cx++;
  }
  trim() {
    if (this.lines.length > this.maxLines) {
      const d = this.lines.length - this.maxLines;
      this.lines.splice(0, d); this.cy -= d; this.sy = Math.max(0, this.sy - d);
    }
    // "màn hình" là rows dòng cuối
    this.sy = Math.max(this.sy, this.cy - this.rows + 1);
  }
  escChar(ch) {
    if (this.esc === '' && ch !== '[') { this.esc = null; return; }  // chỉ hỗ trợ CSI
    this.esc += ch;
    if (this.esc.length > 1 && /[@-~]/.test(ch)) {
      const seq = this.esc.slice(1, -1), fin = ch;
      this.esc = null;
      this.csi(seq, fin);
    } else if (this.esc.length > 32) this.esc = null;
  }
  csi(seq, f) {
    const priv = seq.startsWith('?');
    const a = seq.replace(/^\?/, '').split(';').map((x) => (x === '' ? NaN : parseInt(x, 10)));
    const n = (i, d) => (Number.isNaN(a[i]) || a[i] === undefined ? d : a[i]);
    switch (f) {
      case 'm': this.sgr(a); break;
      case 'H': case 'f': this.cy = this.sy + n(0, 1) - 1; this.cx = n(1, 1) - 1; this.ensureLine(this.cy); break;
      case 'A': this.cy = Math.max(this.sy, this.cy - n(0, 1)); break;
      case 'B': this.cy += n(0, 1); this.ensureLine(this.cy); break;
      case 'C': this.cx += n(0, 1); break;
      case 'D': this.cx = Math.max(0, this.cx - n(0, 1)); break;
      case 'G': this.cx = n(0, 1) - 1; break;
      case 'K': { const L = this.lines[this.cy] || []; const m = n(0, 0); if (m === 0) L.length = Math.min(L.length, this.cx); else if (m === 2) L.length = 0; else for (let i = 0; i < this.cx && i < L.length; i++) L[i] = { c: ' ', fg: null, b: false }; break; }
      case 'J': {
        const m = n(0, 0);
        if (m === 2) { this.lines.length = this.sy; this.lines.push([]); this.cy = this.sy; this.cx = 0; }  // xoá màn hình (giữ lịch sử cuộn)
        else if (m === 3) { this.lines = [[]]; this.cy = 0; this.sy = 0; this.cx = 0; }
        else if (m === 0) { const L = this.lines[this.cy]; if (L) L.length = Math.min(L.length, this.cx); this.lines.length = this.cy + 1; }
        break;
      }
      case 'h': case 'l': if (priv && a[0] === 25) this.curVisible = f === 'h'; break;
      default: break;
    }
  }
  sgr(a) {
    if (!a.length || (a.length === 1 && Number.isNaN(a[0]))) a = [0];
    for (const v of a) {
      if (v === 0) { this.fg = null; this.bold = false; }
      else if (v === 1) this.bold = true;
      else if (v === 22) this.bold = false;
      else if (v >= 30 && v <= 37) this.fg = PAL[v - 30];
      else if (v === 39) this.fg = null;
      else if (v >= 90 && v <= 97) this.fg = BRIGHT[v - 90];
    }
  }
  // ---- vẽ ----
  schedule() { if (!this._raf) this._raf = requestAnimationFrame(() => { this._raf = 0; this.render(); }); }
  render() {
    const stick = this.el.scrollTop + this.el.clientHeight >= this.el.scrollHeight - 4;
    let html = '';
    const last = this.lines.length;
    for (let y = 0; y < last; y++) {
      const L = this.lines[y];
      let run = '', cur = null;
      const flush = () => { if (run) html += cur && (cur.fg || cur.b) ? `<span style="${cur.fg ? 'color:' + cur.fg + ';' : ''}${cur.b ? 'font-weight:700' : ''}">${esc(run)}</span>` : esc(run); run = ''; };
      for (let x = 0; x < L.length; x++) {
        const cell = L[x];
        if (!cur || cell.fg !== cur.fg || cell.b !== cur.b) { flush(); cur = cell; }
        run += cell.c;
      }
      flush();
      if (y === this.cy && this.curVisible) {
        const pad = Math.max(0, this.cx - L.length);
        html += ' '.repeat(pad) + '<span class="term-cursor"> </span>';
      }
      html += '\n';
    }
    this.el.innerHTML = html;
    if (stick) this.el.scrollTop = this.el.scrollHeight;
  }
  clearAll() { this.reset(); }
  text() { return this.lines.map((L) => L.map((c) => c.c).join('')).join('\n'); }
}

// Chuyển phím trình duyệt thành dãy byte như terminal xterm (dùng cho `input alt + f4`, `input ctrl + c` ...)
export function keyToBytes(e) {
  const mods = (e.shiftKey ? 1 : 0) | (e.altKey ? 2 : 0) | (e.ctrlKey ? 4 : 0);
  const m = 1 + mods, ESC = '\x1b';
  const k = e.key;
  const arrows = { ArrowUp: 'A', ArrowDown: 'B', ArrowRight: 'C', ArrowLeft: 'D', Home: 'H', End: 'F' };
  if (arrows[k]) return mods ? `${ESC}[1;${m}${arrows[k]}` : `${ESC}[${arrows[k]}`;
  if (k === 'Delete') return mods ? `${ESC}[3;${m}~` : `${ESC}[3~`;
  const f = /^F(\d+)$/.exec(k);
  if (f) {
    const n = +f[1];
    if (n >= 1 && n <= 4) return mods ? `${ESC}[1;${m}${'PQRS'[n - 1]}` : `${ESC}O${'PQRS'[n - 1]}`;
    const codes = [15, 17, 18, 19, 20, 21, 23, 24];
    if (n >= 5 && n <= 12) return mods ? `${ESC}[${codes[n - 5]};${m}~` : `${ESC}[${codes[n - 5]}~`;
    return null;
  }
  let base = null;
  if (k === 'Enter') base = '\r'; else if (k === 'Escape') base = ESC; else if (k === 'Tab') base = '\t';
  else if (k === ' ') base = ' '; else if (k === 'Backspace') base = '\x7f'; else if (k.length === 1) base = k;
  if (base === null) return null;
  let c = base;
  if (e.ctrlKey) { if (/[a-zA-Z]/.test(c)) c = String.fromCharCode(c.toLowerCase().charCodeAt(0) - 96); else return null; }
  else if (e.shiftKey && /[a-zA-Z]/.test(c)) c = c.toUpperCase();
  return (e.altKey ? ESC : '') + c;
}
