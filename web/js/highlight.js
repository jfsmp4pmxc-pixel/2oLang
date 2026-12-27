// Tô màu cú pháp 2oLang (theo từng dòng, nhớ trạng thái comment /* */)
export const KEYWORDS = ['global','var','entry','db','define','obj','class','public','private','msg','if','else','while','break','continue','return','exit','and','or','not','to','len','element','random','input','system','new','this'];
export const TYPES = ['int','float','string','drive','short','char','bool','double','long','void'];
export const LITERALS = ['true','false','nil'];
const KW = new Set(KEYWORDS), TY = new Set(TYPES), LI = new Set(LITERALS);
const COLORS = new Set(['black','red','green','yellow','blue','magenta','cyan','white','gray']);
export const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
const span = (c, t) => `<span class="t-${c}">${esc(t)}</span>`;

// trả về { html, inComment }
export function highlightLine(line, inComment) {
  let out = '', i = 0;
  const n = line.length;
  while (i < n) {
    if (inComment) {
      const e = line.indexOf('*/', i);
      if (e < 0) { out += span('com', line.slice(i)); return { html: out, inComment: true }; }
      out += span('com', line.slice(i, e + 2)); i = e + 2; inComment = false; continue;
    }
    const c = line[i];
    if (c === '/' && line[i + 1] === '/') { out += span('com', line.slice(i)); break; }
    if (c === '/' && line[i + 1] === '*') { inComment = true; out += span('com', '/*'); i += 2; continue; }
    if (c === '"') {
      let j = i + 1;
      while (j < n && line[j] !== '"') j += line[j] === '\\' ? 2 : 1;
      j = Math.min(n, j + 1);
      const s = line.slice(i, j);
      out += esc(s).replace(/\\(?:x[0-9a-fA-F]{1,2}|.)/g, (m) => `<span class="t-esc">${m}</span>`).replace(/^/, '<span class="t-str">') + '</span>';
      i = j; continue;
    }
    if (c === '#') { const m = /^#\s*import\b/.exec(line.slice(i)); if (m) { out += span('kw', m[0]); i += m[0].length; continue; } }
    if (/[0-9]/.test(c)) { const m = /^\d+(\.\d+)?/.exec(line.slice(i)); out += span('num', m[0]); i += m[0].length; continue; }
    if (/[A-Za-z_\u0080-\uffff]/.test(c)) {
      const m = /^[A-Za-z0-9_\u0080-\uffff]+/.exec(line.slice(i));
      const w = m[0];
      const rest = line.slice(i + w.length);
      const prev = out.replace(/<[^>]*>/g, '').replace(/&nbsp;/g, ' ').trimEnd();
      let cls = null;
      if (KW.has(w)) cls = 'kw';
      else if (TY.has(w)) cls = 'type';
      else if (LI.has(w)) cls = 'lit';
      else if (/(^|\s)(class|new)$/.test(prev) || /^\s+new\b/.test(rest) || /^[A-Z]/.test(w) && /\bobj\s+\w+\s*=\s*$/.test(prev + ' ')) cls = 'cls';
      else if (/^\s*\(/.test(rest)) cls = 'fn';
      else if (/(,|msg\s[^;]*,)\s*$/.test(prev) && COLORS.has(w)) cls = 'lit';
      out += cls ? span(cls, w) : esc(w);
      i += w.length; continue;
    }
    out += esc(c); i++;
  }
  return { html: out, inComment };
}

export function highlightAll(text) {
  const lines = text.split('\n');
  let ic = false;
  const res = new Array(lines.length);
  for (let k = 0; k < lines.length; k++) { const r = highlightLine(lines[k], ic); res[k] = r.html; ic = r.inComment; }
  return res;
}
