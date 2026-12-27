#!/usr/bin/env node
// Chạy một file .2o qua compiler.wasm + runtime.wasm:  node web/tools/run.js file.2o [stdin.txt]
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createCompiler, collectFiles, formatErrors, loadRuntime, runProgram } from '../js/twoo.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const dist = path.join(here, '..', 'dist');
const libDir = path.join(here, '..', '..', 'Lib');

export function loadLibs() {
  const libs = {};
  if (fs.existsSync(libDir)) for (const f of fs.readdirSync(libDir)) if (f.endsWith('.2o')) libs[f.slice(0, -3)] = fs.readFileSync(path.join(libDir, f), 'utf8');
  return libs;
}

export function run(file, stdinText = '', { quiet = false } = {}) {
  const compiler = createCompiler(fs.readFileSync(path.join(dist, 'compiler.wasm')));
  const readFile = (p) => { try { return fs.readFileSync(p, 'utf8'); } catch { return undefined; } };
  const files = collectFiles(file, readFile, loadLibs());
  const res = compiler.compile(files, file);
  if (!res.ok) return { ok: false, stderr: formatErrors(res, files), stdout: '', code: 1 };
  const stdin = Buffer.from(stdinText, 'utf8');
  let pos = 0;
  let stdout = Buffer.alloc(0), stderr = Buffer.alloc(0);
  const host = {
    write: (fd, b) => { if (fd === 2) stderr = Buffer.concat([stderr, b]); else stdout = Buffer.concat([stdout, b]); },
    readLine: () => {
      if (pos >= stdin.length) return null;
      let e = stdin.indexOf(10, pos);
      const line = e < 0 ? stdin.subarray(pos) : stdin.subarray(pos, e);
      pos = e < 0 ? stdin.length : e + 1;
      return new Uint8Array(line.subarray(0, 4095));
    },
    readKey: (n) => { if (pos >= stdin.length) return null; const b = stdin.subarray(pos, pos + n); pos += b.length; return new Uint8Array(b); },
    cursorPos: () => [0, 0],
    consoleSize: () => [0, 0],
  };
  const code = runProgram(loadRuntime(fs.readFileSync(path.join(dist, 'runtime.wasm'))), res.wasm, host);
  return { ok: true, stdout: stdout.toString('utf8'), stderr: stderr.toString('utf8'), code, wasmSize: res.wasm.length };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const [, , file, stdinFile] = process.argv;
  const r = run(file, stdinFile ? fs.readFileSync(stdinFile, 'utf8') : '');
  process.stdout.write(r.stdout);
  process.stderr.write(r.stderr);
  process.exit(r.code);
}
