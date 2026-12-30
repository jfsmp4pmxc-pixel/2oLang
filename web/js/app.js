// 2oLang Web — giao diện chính: dự án nhiều file, kiểm tra liên tục, chạy chương trình trong Worker
import { createCompiler, collectFiles, formatErrors } from './twoo.js';
import { CodeEditor } from './editor.js';
import { Terminal, keyToBytes } from './terminal.js';
import { EXAMPLES } from './examples.js';

const $ = (s) => document.querySelector(s);
const LIBS = ['CioStyle'];
const KEY = '2olang-web-project-v1';
const VERSION = '2026-12-30 · giao diện GitHub + cài đặt';
const SKEY = '2olang-settings';
const settings = Object.assign({ theme: 'auto', fontSize: 0, autoClose: true, autoComplete: true, liveCheck: true }, (() => { try { return JSON.parse(localStorage.getItem(SKEY)) || {}; } catch (_) { return {}; } })());

// ---------- cross-origin isolation (cần cho input tương tác) ----------
if (!crossOriginIsolated && 'serviceWorker' in navigator && window.isSecureContext && !sessionStorage.getItem('coi-tried')) {
  sessionStorage.setItem('coi-tried', '1');
  navigator.serviceWorker.register('coi-sw.js').then((reg) => {
    const go = () => location.reload();
    if (reg.active && !navigator.serviceWorker.controller) go();
    else navigator.serviceWorker.addEventListener('controllerchange', go, { once: true });
  }).catch(() => {});
}
const canBlock = typeof SharedArrayBuffer !== 'undefined' && crossOriginIsolated;

// ---------- trạng thái dự án ----------
let project = loadProject();
function defaultProject() { const ex = EXAMPLES[0]; return { files: { ...ex.files }, order: Object.keys(ex.files), active: 'main.2o', main: 'main.2o', open: ['main.2o'] }; }
function loadProject() {
  try {
    const h = location.hash.match(/^#p=(.+)$/);
    if (h) { const p = JSON.parse(decodeURIComponent(escape(atob(h[1])))); if (p && p.files) return norm(p); }
  } catch (_) {}
  try { const s = localStorage.getItem(KEY); if (s) return norm(JSON.parse(s)); } catch (_) {}
  return defaultProject();
}
function norm(p) {
  p.order = (p.order || Object.keys(p.files)).filter((n) => n in p.files);
  for (const n of Object.keys(p.files)) if (!p.order.includes(n)) p.order.push(n);
  if (!p.order.length) return defaultProject();
  if (!(p.main in p.files)) p.main = p.order.includes('main.2o') ? 'main.2o' : p.order[0];
  if (!(p.active in p.files)) p.active = p.main;
  p.open = (p.open || [p.active]).filter((n) => n in p.files);
  if (!p.open.includes(p.active)) p.open.push(p.active);
  return p;
}
let saveT = 0;
function save() { clearTimeout(saveT); saveT = setTimeout(() => { try { localStorage.setItem(KEY, JSON.stringify(project)); } catch (_) {} }, 300); }

// ---------- khởi tạo thành phần ----------
const term = new Terminal($('#term'));
const editor = new CodeEditor($('#editor'), {
  fontSize: settings.fontSize || (matchMedia('(pointer: coarse)').matches ? 16 : 14),
  onChange: (t) => { project.files[project.active] = t; save(); scheduleCheck(); },
  onCursor: (l, c, sel, n) => { $('#st-pos').textContent = `Dòng ${l}, Cột ${c}`; $('#st-sel').textContent = sel ? `(${sel} ký tự được chọn)` : ''; $('#st-info').textContent = `${n} dòng`; },
});
let compiler = null, runtimeBytes = null, libs = {}, lastWasm = null;

async function boot() {
  const [cb, rb] = await Promise.all([fetch('dist/compiler.wasm').then((r) => r.arrayBuffer()), fetch('dist/runtime.wasm').then((r) => r.arrayBuffer())]);
  compiler = createCompiler(new Uint8Array(cb));
  runtimeBytes = new Uint8Array(rb);
  for (const l of LIBS) libs[l] = await fetch(`libs/${l}.2o`).then((r) => r.text());
  renderAll();
  check();
}

// ---------- file / tab ----------
function renderFiles() {
  const ul = $('#files'); ul.innerHTML = '';
  for (const n of project.order) {
    const li = document.createElement('li');
    li.className = n === project.active ? 'on' : '';
    li.innerHTML = `<span class="nm"></span>${n === project.main ? '<span class="main" title="File chính (chạy file này)">●</span>' : ''}<span class="act"><button data-a="main" title="Đặt làm file chính">▶</button><button data-a="ren" title="Đổi tên">✎</button><button data-a="del" title="Xoá">🗑</button></span>`;
    li.querySelector('.nm').textContent = n;
    li.onclick = (e) => {
      const a = e.target.dataset && e.target.dataset.a;
      if (a === 'main') { project.main = n; save(); renderFiles(); check(); }
      else if (a === 'ren') renameFile(n);
      else if (a === 'del') deleteFile(n);
      else openFile(n);
    };
    ul.appendChild(li);
  }
}
function renderTabs() {
  const t = $('#tabs'); t.innerHTML = '';
  for (const n of project.open) {
    const d = document.createElement('div');
    d.className = 'tab' + (n === project.active ? ' on' : '');
    const bad = (lastErrors || []).some((e) => e.file === n);
    d.innerHTML = `<span></span>${bad ? '<span class="dot">●</span>' : ''}<span class="x" title="Đóng tab">✕</span>`;
    d.firstChild.textContent = n;
    d.onclick = (e) => { if (e.target.classList.contains('x')) closeTab(n); else openFile(n); };
    t.appendChild(d);
  }
}
function openFile(n) {
  project.active = n;
  if (!project.open.includes(n)) project.open.push(n);
  editor.setText(project.files[n]);
  renderFiles(); renderTabs(); applyMarkers(); save();
  editor.focus();
}
function closeTab(n) {
  if (project.open.length <= 1) return;
  project.open = project.open.filter((x) => x !== n);
  if (project.active === n) openFile(project.open[project.open.length - 1]); else renderTabs();
}
function validName(n) { return /^[^\s\\:*?"<>|][^\\:*?"<>|]*$/.test(n) && !n.startsWith('/') && !n.includes('..'); }
function newFile(name) {
  name = name || prompt('Tên file mới (ví dụ: tien_ich.2o):', 'moi.2o');
  if (!name) return;
  if (!name.endsWith('.2o')) name += '.2o';
  if (!validName(name)) return alert('Tên file không hợp lệ.');
  if (name in project.files) return openFile(name);
  project.files[name] = '';
  project.order.push(name);
  openFile(name);
}
function renameFile(n) {
  const nn = prompt('Tên mới:', n);
  if (!nn || nn === n) return;
  if (!validName(nn) || nn in project.files) return alert('Tên không hợp lệ hoặc đã tồn tại.');
  project.files[nn] = project.files[n]; delete project.files[n];
  project.order = project.order.map((x) => (x === n ? nn : x));
  project.open = project.open.map((x) => (x === n ? nn : x));
  if (project.main === n) project.main = nn;
  if (project.active === n) project.active = nn;
  renderAll(); save(); check();
}
function deleteFile(n) {
  if (project.order.length <= 1) return alert('Dự án cần ít nhất một file.');
  if (!confirm(`Xoá ${n}?`)) return;
  delete project.files[n];
  project.order = project.order.filter((x) => x !== n);
  project.open = project.open.filter((x) => x !== n);
  if (project.main === n) project.main = project.order[0];
  if (project.active === n) project.active = project.open[0] || project.order[0];
  project = norm(project);
  renderAll(); save(); check();
}
function renderAll() { editor.setText(project.files[project.active]); renderFiles(); renderTabs(); applyMarkers(); }

// ---------- kiểm tra liên tục ----------
let checkT = 0, lastErrors = [], lastRes = null;
function scheduleCheck() { clearTimeout(checkT); if (!settings.liveCheck) return; checkT = setTimeout(check, 350); }
function compileProject() {
  const files = collectFiles(project.main, (p) => project.files[p], libs);
  const t0 = performance.now();
  const res = compiler.compile(files, project.main);
  res.ms = performance.now() - t0; res.files = files;
  return res;
}
function check() {
  if (!compiler) return;
  const res = compileProject();
  lastRes = res; lastErrors = res.errors;
  if (res.ok) lastWasm = res.wasm;
  const st = $('#cstat');
  if (res.ok) { st.className = 'cstat good'; st.textContent = `✓ không lỗi · ${res.wasm.length.toLocaleString('vi')} byte wasm · ${res.ms.toFixed(1)} ms`; }
  else { st.className = 'cstat bad'; st.textContent = `✗ ${res.total} lỗi`; }
  renderProblems(); applyMarkers(); renderTabs();
}
function applyMarkers() { editor.setMarkers(lastErrors.filter((e) => e.file === project.active).map((e) => ({ line: e.line, col: e.col, msg: e.msg }))); }
function renderProblems() {
  const p = $('#prob'), badge = $('#pcount');
  badge.hidden = !lastErrors.length; badge.textContent = lastRes ? lastRes.total : 0;
  if (!lastErrors.length) { p.innerHTML = '<div class="none">✓ Không có lỗi</div>'; return; }
  p.innerHTML = '';
  for (const e of lastErrors) {
    const d = document.createElement('div'); d.className = 'pi';
    d.innerHTML = '<div class="pm"></div><div class="pf"></div>';
    d.firstChild.textContent = e.msg; d.lastChild.textContent = `${e.file}:${e.line}:${e.col}`;
    d.onclick = () => { if (e.file in project.files) { openFile(e.file); editor.gotoLine(e.line, e.col); } };
    p.appendChild(d);
  }
}
document.querySelectorAll('.ot').forEach((b) => (b.onclick = () => {
  document.querySelectorAll('.ot').forEach((x) => x.classList.toggle('on', x === b));
  $('#term').hidden = b.dataset.p !== 'term'; $('#prob').hidden = b.dataset.p !== 'prob';
}));
function showPane(p) { document.querySelector(`.ot[data-p="${p}"]`).click(); }

// ---------- chạy chương trình ----------
let worker = null, ctl = null, dat = null, waiting = null;
const inline = $('#inline'), insend = $('#insend'), ineof = $('#ineof'), inbar = $('#inbar');
function setWait(kind) {
  waiting = kind;
  inline.disabled = insend.disabled = ineof.disabled = !kind;
  inbar.classList.toggle('key', kind === 'key');
  inline.placeholder = kind === 'line' ? 'Nhập một dòng rồi nhấn Enter…' : kind === 'key' ? 'Nhấn phím hoặc tổ hợp phím mà chương trình đang chờ…' : 'Chương trình chưa chờ nhập liệu';
  if (kind === 'line') inline.focus(); else if (kind === 'key') term.el.focus();
}
function reply(bytes) {  // trả dữ liệu cho worker đang chờ
  if (bytes === null) Atomics.store(ctl, 1, -1);
  else { dat.set(bytes.subarray(0, 4000)); Atomics.store(ctl, 1, Math.min(bytes.length, 4000)); }
  Atomics.store(ctl, 0, 1); Atomics.notify(ctl, 0);
  setWait(null);
}
inbar.onsubmit = (e) => {
  e.preventDefault();
  if (waiting !== 'line') return;
  const t = inline.value; inline.value = '';
  term.writeText(t + '\n');
  reply(new TextEncoder().encode(t));
};
ineof.onclick = () => { if (waiting === 'line') reply(null); else if (waiting === 'key') reply(null); };
document.addEventListener('keydown', (e) => {
  if (waiting !== 'key') return;
  if (['Shift', 'Control', 'Alt', 'Meta'].includes(e.key)) return;
  const b = keyToBytes(e);
  if (!b) return;
  e.preventDefault();
  reply(new TextEncoder().encode(b));
}, true);

function stopRun(msg) {
  if (worker) { worker.terminate(); worker = null; }
  setWait(null);
  $('#run').disabled = false; $('#stop').disabled = true;
  if (msg) term.writeText(msg);
}
function run() {
  if (!compiler) return;
  stopRun();
  const res = compileProject();
  lastRes = res; lastErrors = res.errors; renderProblems(); applyMarkers(); renderTabs();
  term.clearAll(); showPane('term');
  if (!res.ok) {
    $('#cstat').className = 'cstat bad'; $('#cstat').textContent = `✗ ${res.total} lỗi`;
    term.writeText('\x1b[31m' + formatErrors(res, res.files).replace(/\n/g, '\n') + '\x1b[0m');
    return;
  }
  lastWasm = res.wasm;
  $('#cstat').className = 'cstat good'; $('#cstat').textContent = `✓ ${res.wasm.length.toLocaleString('vi')} byte wasm · biên dịch ${res.ms.toFixed(1)} ms`;
  worker = new Worker('js/worker.js', { type: 'module' });
  let sab = null;
  if (canBlock) { sab = new SharedArrayBuffer(32 + 4096); ctl = new Int32Array(sab, 0, 8); dat = new Uint8Array(sab, 32); }
  $('#run').disabled = true; $('#stop').disabled = false;
  worker.onmessage = (ev) => {
    const m = ev.data;
    switch (m.type) {
      case 'out': term.write(m.fd === 2 ? new Uint8Array([27, 91, 51, 49, 109, ...m.data, 27, 91, 48, 109]) : m.data); break;
      case 'need-line': setWait('line'); break;
      case 'need-key': setWait('key'); break;
      case 'query-pos': term.render(); Atomics.store(ctl, 2, term.cy - term.sy + 1); Atomics.store(ctl, 3, term.cx + 1); Atomics.store(ctl, 0, 1); Atomics.notify(ctl, 0); break;
      case 'query-size': Atomics.store(ctl, 2, term.rows); Atomics.store(ctl, 3, term.cols); Atomics.store(ctl, 0, 1); Atomics.notify(ctl, 0); break;
      case 'done': {
        term.render();
        const last = term.lines[term.cy] || [];
        if (term.cx > 0 || last.length) term.writeText('\n');
        term.writeText(`\x1b[90m[kết thúc, mã thoát ${m.code}, ${m.ms.toFixed(0)} ms]\x1b[0m\n`);
        stopRun();
        break;
      }
    }
  };
  worker.onerror = (e) => stopRun(`\x1b[31mlỗi worker: ${e.message}\x1b[0m\n`);
  term.measure();
  worker.postMessage({ type: 'run', wasm: res.wasm, runtimeBytes, sab, stdin: canBlock ? null : $('#stdin').value, size: [term.rows, term.cols] });
}
$('#run').onclick = run;
$('#stop').onclick = () => stopRun('\n\x1b[90m[đã dừng]\x1b[0m\n');
$('#clear').onclick = () => term.clearAll();
$('#stdinbox').hidden = canBlock;
if (!canBlock) { inline.placeholder = 'Nhập tương tác cần trang "cross-origin isolated" (xem README)'; }
document.addEventListener('keydown', (e) => {
  if ((e.ctrlKey || e.metaKey) && e.key === 'Enter') { e.preventDefault(); run(); }
  else if (e.key === 'F5' && !e.ctrlKey) { e.preventDefault(); run(); }
});

// ---------- các nút khác ----------
const sel = $('#examples');
for (const ex of EXAMPLES) { const o = document.createElement('option'); o.value = ex.id; o.textContent = ex.title; sel.appendChild(o); }
sel.onchange = () => {
  const ex = EXAMPLES.find((x) => x.id === sel.value); sel.value = '';
  if (!ex) return;
  if (!confirm('Thay dự án hiện tại bằng ví dụ này? (mã hiện tại sẽ mất)')) return;
  project = norm({ files: { ...ex.files }, order: Object.keys(ex.files), main: 'main.2o', active: 'main.2o', open: ['main.2o'] });
  history.replaceState(null, '', location.pathname);
  renderAll(); save(); check();
};
$('#newfile').onclick = () => newFile();
$('#upload').onclick = () => $('#filein').click();
$('#filein').onchange = async (e) => { for (const f of e.target.files) newFileWith(f.name, await f.text()); e.target.value = ''; };
function newFileWith(name, text) {
  if (!validName(name)) return;
  if (!(name in project.files)) project.order.push(name);
  project.files[name] = text.replace(/\r\n?/g, '\n');
  openFile(name); check();
}
document.body.addEventListener('dragover', (e) => e.preventDefault());
document.body.addEventListener('drop', async (e) => { e.preventDefault(); for (const f of e.dataTransfer.files) if (f.name.endsWith('.2o')) newFileWith(f.name, await f.text()); });
$('#dlwasm').onclick = () => {
  if (!lastWasm) return alert('Chưa có bản biên dịch hợp lệ.');
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([lastWasm], { type: 'application/wasm' }));
  a.download = project.main.replace(/\.2o$/, '') + '.wasm'; a.click();
};
$('#share').onclick = async () => {
  const link = location.origin + location.pathname + '#p=' + btoa(unescape(encodeURIComponent(JSON.stringify(project))));
  try { await navigator.clipboard.writeText(link); $('#share').textContent = '✓ Đã chép'; } catch (_) { prompt('Sao chép liên kết:', link); }
  setTimeout(() => ($('#share').textContent = '🔗 Chia sẻ'), 1500);
};
function applyTheme() {
  const t = settings.theme === 'auto' ? (matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark') : settings.theme;
  document.documentElement.dataset.theme = t;
  try { localStorage.setItem('2olang-theme', settings.theme); } catch (_) {}
}
function saveSettings() { try { localStorage.setItem(SKEY, JSON.stringify(settings)); } catch (_) {} }
$('#theme').onclick = () => { settings.theme = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark'; saveSettings(); applyTheme(); };
matchMedia('(prefers-color-scheme: light)').addEventListener('change', () => { if (settings.theme === 'auto') applyTheme(); });
applyTheme();
editor.cfg.autoClose = settings.autoClose; editor.cfg.autoComplete = settings.autoComplete;
$('#settings').onclick = () => {
  const b = $('#sbody');
  b.innerHTML = `<h3>Cài đặt</h3><table>
  <tr><td>Giao diện</td><td><select id="s-theme"><option value="auto">Theo hệ thống</option><option value="light">GitHub Light</option><option value="dark">GitHub Dark</option></select></td></tr>
  <tr><td>Cỡ chữ editor</td><td><input id="s-fs" type="number" min="9" max="32" style="width:70px"> px</td></tr>
  <tr><td>Tự đóng ngoặc / nháy</td><td><input id="s-ac" type="checkbox"></td></tr>
  <tr><td>Gợi ý mã</td><td><input id="s-comp" type="checkbox"></td></tr>
  <tr><td>Kiểm tra lỗi khi gõ</td><td><input id="s-live" type="checkbox"></td></tr>
  <tr><td>Tải lại bản mới</td><td><button id="s-reset" class="btn" type="button">Xoá bộ nhớ đệm &amp; tải lại</button></td></tr></table>
  <p style="color:var(--dim);font-size:12px">Phiên bản: ${VERSION}<br>Nhập tương tác (SharedArrayBuffer): ${canBlock ? 'bật' : 'tắt'}</p>`;
  $('#s-theme').value = settings.theme; $('#s-fs').value = editor.fontSize;
  $('#s-ac').checked = settings.autoClose; $('#s-comp').checked = settings.autoComplete; $('#s-live').checked = settings.liveCheck;
  $('#s-theme').onchange = (e) => { settings.theme = e.target.value; saveSettings(); applyTheme(); };
  $('#s-fs').onchange = (e) => { const v = Math.max(9, Math.min(32, +e.target.value || 14)); settings.fontSize = v; editor.setFont(v); saveSettings(); };
  $('#s-ac').onchange = (e) => { settings.autoClose = editor.cfg.autoClose = e.target.checked; saveSettings(); };
  $('#s-comp').onchange = (e) => { settings.autoComplete = editor.cfg.autoComplete = e.target.checked; saveSettings(); };
  $('#s-live').onchange = (e) => { settings.liveCheck = e.target.checked; saveSettings(); if (e.target.checked) check(); };
  $('#s-reset').onclick = async () => {
    try { for (const r of await navigator.serviceWorker.getRegistrations()) await r.unregister(); for (const k of await caches.keys()) await caches.delete(k); } catch (_) {}
    sessionStorage.removeItem('coi-tried'); location.reload();
  };
  $('#sdlg').showModal();
};
$('#help').onclick = () => {
  $('#dlgbody').innerHTML = `<h3>Phím tắt</h3><table>
  <tr><td><kbd>Ctrl</kbd>+<kbd>Enter</kbd> / <kbd>F5</kbd></td><td>Biên dịch và chạy</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>F</kbd> / <kbd>Ctrl</kbd>+<kbd>H</kbd></td><td>Tìm / Tìm và thay</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>G</kbd></td><td>Đến dòng</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>/</kbd></td><td>Bật/tắt comment</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>D</kbd></td><td>Nhân đôi dòng</td></tr>
  <tr><td><kbd>Alt</kbd>+<kbd>↑</kbd>/<kbd>↓</kbd></td><td>Di chuyển dòng</td></tr>
  <tr><td><kbd>Tab</kbd> / <kbd>Shift</kbd>+<kbd>Tab</kbd></td><td>Thụt / bỏ thụt lề</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>Space</kbd></td><td>Gợi ý mã</td></tr>
  <tr><td><kbd>Ctrl</kbd>+<kbd>+</kbd>/<kbd>-</kbd></td><td>Cỡ chữ</td></tr></table>
  <p>Mã được biên dịch ngay trong trình duyệt thành WebAssembly (bộ biên dịch cũng là Wasm). Số nguyên dùng 48 bit (vượt quá sẽ chuyển thành số thực).</p>`;
  $('#dlg').showModal();
};
// thanh chia
(() => {
  const sp = $('#split'), out = document.querySelector('.out');
  sp.onpointerdown = (e) => {
    sp.setPointerCapture(e.pointerId);
    sp.onpointermove = (ev) => { const w = document.body.clientWidth - ev.clientX; out.style.width = Math.max(260, Math.min(w, document.body.clientWidth - 360)) + 'px'; };
    sp.onpointerup = () => { sp.onpointermove = null; term.measure(); };
  };
})();
window.addEventListener('beforeunload', () => { try { localStorage.setItem(KEY, JSON.stringify(project)); } catch (_) {} });
window.__app = { get project() { return project; }, run, check, term, editor };
boot();
