// 2oLang web: cầu nối JS cho compiler.wasm và runtime.wasm (dùng được trong Node, Worker và trình duyệt)
// SPDX-License-Identifier: GPL-3.0-or-later
const enc = new TextEncoder();
const dec = new TextDecoder('utf-8');

export class ExitSignal extends Error {
  constructor(code) { super('exit ' + code); this.code = code; }
}

// ---------------- compiler ----------------
export function createCompiler(wasmBytes) {
  const inst = new WebAssembly.Instance(new WebAssembly.Module(wasmBytes), {});
  const ex = inst.exports;
  const put = (bytes) => {
    const p = ex.c_alloc(bytes.length);
    new Uint8Array(ex.memory.buffer, p, bytes.length).set(bytes);
    return p;
  };
  return {
    // files: { "main.2o": "nguồn", "lib/x.2o": "..." }; main: tên file chính
    compile(files, main) {
      ex.c_begin();
      for (const [name, src] of Object.entries(files)) {
        const nb = enc.encode(name), sb = enc.encode(src);
        const np = put(nb), sp = put(sb);
        ex.c_add_file(np, nb.length, sp, sb.length);
      }
      const mb = enc.encode(main);
      const ok = ex.c_compile(put(mb), mb.length);
      if (ok) {
        const wasm = new Uint8Array(ex.memory.buffer, ex.c_wasm_ptr(), ex.c_wasm_len()).slice();
        return { ok: true, wasm, errors: [], total: 0 };
      }
      const text = dec.decode(new Uint8Array(ex.memory.buffer, ex.c_err_ptr(), ex.c_err_len()));
      const lines = text.split('\n');
      const total = parseInt(lines[0], 10) || 0;
      const errors = [];
      for (let i = 1; i < lines.length; i++) {
        if (!lines[i]) continue;
        const [file, line, col, ...rest] = lines[i].split('\t');
        errors.push({ file, line: +line, col: +col, msg: rest.join('\t') });
      }
      return { ok: false, wasm: null, errors, total };
    },
  };
}

// In lỗi giống bản native: file:dòng:cột: lỗi: ... kèm dòng mã và dấu ^
export function formatErrors(res, files) {
  let out = '';
  for (const e of res.errors) {
    out += `${e.file}:${e.line}:${e.col}: lỗi: ${e.msg}\n`;
    const src = files[e.file];
    if (src !== undefined && e.line > 0) {
      const line = src.split('\n')[e.line - 1];
      if (line !== undefined) {
        const chars = Array.from(line.replace(/\r$/, ''));
        let pad = '';
        for (let i = 0; i < chars.length && i < e.col - 1; i++) pad += chars[i] === '\t' ? '\t' : ' ';
        out += `  ${chars.join('')}\n  ${pad}^\n`;
      }
    }
  }
  if (res.total > res.errors.length) out += `... và ${res.total - res.errors.length} lỗi nữa (chỉ hiển thị ${res.errors.length} lỗi đầu)\n`;
  out += `\nTìm thấy ${res.total} lỗi, không tạo file đầu ra.\n`;
  return out;
}

// Quét #import để biết cần những file nào (compiler tự phân giải đường dẫn; JS chỉ cung cấp nội dung)
export function importsOf(src) {
  const out = [];
  const re = /^\s*#\s*import\s*(?:"([^"]*)"|<([A-Za-z0-9_]+)>)/gm;
  let m;
  while ((m = re.exec(src))) out.push(m[1] !== undefined ? { path: m[1] } : { lib: m[2] });
  return out;
}
export function dirOf(p) { const i = p.lastIndexOf('/'); return i < 0 ? '' : p.slice(0, i); }

// readFile(path) -> string | undefined. libs: { CioStyle: "..." }
export function collectFiles(mainName, readFile, libs) {
  const files = {};
  const visit = (name) => {
    if (name in files) return;
    const src = readFile(name);
    if (src === undefined) return;
    files[name] = src;
    for (const imp of importsOf(src)) {
      if (imp.lib) {
        const l = libs && libs[imp.lib];
        if (l !== undefined) files[`<Lib>/${imp.lib}.2o`] = l;
        continue;
      }
      const d = dirOf(name);
      const cand = imp.path.startsWith('/') ? imp.path : (d ? d + '/' : '') + imp.path;
      if (readFile(cand) !== undefined) visit(cand);
      else visit(imp.path);
    }
  };
  visit(mainName);
  for (const k of Object.keys(libs || {})) files[`<Lib>/${k}.2o`] = libs[k];  // để thông báo "Thư viện có sẵn" đầy đủ
  return files;
}

// ---------------- chạy chương trình ----------------
// host: { write(fd, Uint8Array), readLine() -> Uint8Array|null, readKey(n) -> Uint8Array|null,
//         cursorPos() -> [y,x], consoleSize() -> [y,x] }
export function loadRuntime(bytes) { return new WebAssembly.Module(bytes); }

export function runProgram(runtimeModule, userBytes, host) {
  let memory = null;
  const bytes = (p, n) => new Uint8Array(memory.buffer, p, n);
  const copyOut = (p, cap, data) => {
    const n = Math.min(data.length, cap);
    bytes(p, n).set(data.subarray(0, n));
    return n;
  };
  const env = {
    write: (fd, p, n) => host.write(fd, bytes(p, n).slice()),
    read_line: (p, cap) => { const d = host.readLine(); return d == null ? -1 : copyOut(p, cap, d); },
    read_key: (p, cap, n) => { const d = host.readKey(n); return d == null ? -1 : copyOut(p, cap, d); },
    cursor_pos: (p) => { const [y, x] = host.cursorPos(); new Uint32Array(memory.buffer, p, 2).set([y, x]); },
    console_size: (p) => { const [y, x] = host.consoleSize(); new Uint32Array(memory.buffer, p, 2).set([y, x]); },
    exit: (c) => { throw new ExitSignal(c); },
    random: Math.random,
    pow: Math.pow,
  };
  const rt = new WebAssembly.Instance(runtimeModule, { env });
  memory = rt.exports.memory;
  const imports = { rt: { ...rt.exports, mem: memory } };
  const user = new WebAssembly.Instance(new WebAssembly.Module(userBytes), imports);
  try {
    user.exports.start();
    rt.exports.rt_flush();
    return 0;
  } catch (e) {
    if (e instanceof ExitSignal) return e.code;
    const msg = e instanceof RangeError ? 'lỗi: tràn ngăn xếp (đệ quy quá sâu)' : 'lỗi: chương trình dừng bất thường (' + (e && e.message) + ')';
    try { rt.exports.rt_flush(); } catch (_) {}
    host.write(2, enc.encode(msg + '\n'));
    return 1;
  }
}
