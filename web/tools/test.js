#!/usr/bin/env node
// Chạy bộ test chung của 2oLang (tests/cases, tests/errors) qua đường Wasm. Chạy từ gốc repo: node web/tools/test.js
import fs from 'node:fs';
import path from 'node:path';
import { run } from './run.js';

let pass = 0, fail = 0;
const ok = (m) => { pass++; console.log('  ok   ' + m); };
const bad = (m, extra) => { fail++; console.log('  FAIL ' + m); if (extra) console.log(extra.split('\n').slice(0, 8).map((l) => '       ' + l).join('\n')); };

console.log('== chương trình chạy được');
for (const f of fs.readdirSync('tests/cases').filter((x) => x.endsWith('.2o')).sort()) {
  const name = f.slice(0, -3);
  const inp = fs.existsSync(`tests/cases/${name}.in`) ? fs.readFileSync(`tests/cases/${name}.in`, 'utf8') : '';
  const want = fs.readFileSync(`tests/cases/${name}.out`, 'utf8');
  const r = run(`tests/cases/${f}`, inp);
  if (!r.ok) { bad(name + ' biên dịch lỗi', r.stderr); continue; }
  // bản native chỉ in màu/xoá màn hình khi là TTY; bản web luôn in dãy ANSI cho terminal nên bỏ đi trước khi so
  const got = (r.stdout + r.stderr).replace(/\x1b\[[0-9;?]*[A-Za-z]/g, '');
  if (got === want) ok(name);
  else {
    const a = want.split('\n'), b = got.split('\n');
    let i = 0;
    while (i < a.length && a[i] === b[i]) i++;
    bad(name + ' đầu ra khác mong đợi', `dòng ${i + 1}:\n  mong đợi: ${JSON.stringify(a[i])}\n  nhận được: ${JSON.stringify(b[i])}`);
  }
}

console.log('== lỗi biên dịch phải được báo đúng');
for (const f of fs.readdirSync('tests/errors').filter((x) => x.endsWith('.2o')).sort()) {
  const name = f.slice(0, -3);
  const src = fs.readFileSync(`tests/errors/${f}`, 'utf8');
  const wants = [...src.matchAll(/^\/\/ ERROR: *(.*)$/gm)].map((m) => m[1]);
  const count = (src.match(/^\/\/ COUNT: *(\d+)/m) || [])[1];
  const r = run(`tests/errors/${f}`, '');
  if (!wants.length) { bad(name + ': thiếu dòng ERROR'); continue; }
  if (r.ok) { bad(name + ': lẽ ra phải báo lỗi'); continue; }
  const missing = wants.filter((w) => !r.stderr.includes(w));
  if (missing.length) { bad(name + ': thiếu thông báo: ' + missing.map((m) => '[' + m + ']').join(' '), r.stderr); continue; }
  if (count !== undefined && !r.stderr.includes(`Tìm thấy ${count} lỗi`)) { bad(name + `: số lỗi khác ${count}`, r.stderr); continue; }
  ok(name);
}
console.log('== ví dụ của trình soạn thảo web phải biên dịch được');
const { EXAMPLES } = await import('../js/examples.js');
const { createCompiler, collectFiles, formatErrors } = await import('../js/twoo.js');
const { loadLibs } = await import('./run.js');
const comp = createCompiler(fs.readFileSync(new URL('../dist/compiler.wasm', import.meta.url)));
for (const ex of EXAMPLES) {
  const files = collectFiles('main.2o', (n) => ex.files[n], loadLibs());
  const r = comp.compile(files, 'main.2o');
  if (r.ok) ok('ví dụ ' + ex.id); else bad('ví dụ ' + ex.id, formatErrors(r, files));
}
console.log(`\n${pass} đạt, ${fail} lỗi`);
process.exit(fail ? 1 : 0);
