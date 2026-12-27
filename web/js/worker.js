// Worker chạy chương trình 2oLang đã biên dịch. Nhập liệu chặn bằng SharedArrayBuffer + Atomics.wait (nếu có).
import { loadRuntime, runProgram } from './twoo.js';

self.onmessage = async (ev) => {
  const m = ev.data;
  if (m.type !== 'run') return;
  const { wasm, runtimeBytes, sab, stdin, size } = m;
  const ctl = sab ? new Int32Array(sab, 0, 8) : null;       // [0]=cờ sẵn sàng, [1]=độ dài (-1: EOF), [2]=y, [3]=x
  const dat = sab ? new Uint8Array(sab, 32) : null;
  const enc = new TextEncoder();
  let stdinBuf = stdin != null ? enc.encode(stdin) : new Uint8Array(0), spos = 0;
  const post = (msg) => self.postMessage(msg);
  const ask = (msg) => {  // gửi yêu cầu rồi chờ luồng chính trả lời
    Atomics.store(ctl, 0, 0);
    post(msg);
    Atomics.wait(ctl, 0, 0);
  };
  const host = {
    write: (fd, b) => post({ type: 'out', fd, data: b }),
    readLine: () => {
      if (ctl) {
        ask({ type: 'need-line' });
        const n = Atomics.load(ctl, 1);
        return n < 0 ? null : dat.slice(0, Math.min(n, 4095));
      }
      if (spos >= stdinBuf.length) return null;
      let e = stdinBuf.indexOf(10, spos);
      const line = e < 0 ? stdinBuf.subarray(spos) : stdinBuf.subarray(spos, e);
      spos = e < 0 ? stdinBuf.length : e + 1;
      return line.slice(0, 4095);
    },
    readKey: (n) => {
      if (ctl) {
        ask({ type: 'need-key', n });
        const len = Atomics.load(ctl, 1);
        return len < 0 ? null : dat.slice(0, len);
      }
      if (spos >= stdinBuf.length) return null;
      const b = stdinBuf.slice(spos, spos + n); spos += b.length; return b;
    },
    cursorPos: () => { if (!ctl) return [0, 0]; ask({ type: 'query-pos' }); return [Atomics.load(ctl, 2), Atomics.load(ctl, 3)]; },
    consoleSize: () => { if (!ctl) return size || [24, 80]; ask({ type: 'query-size' }); return [Atomics.load(ctl, 2), Atomics.load(ctl, 3)]; },
  };
  const t0 = performance.now();
  const code = runProgram(loadRuntime(runtimeBytes), wasm, host);
  post({ type: 'done', code, ms: performance.now() - t0 });
};
