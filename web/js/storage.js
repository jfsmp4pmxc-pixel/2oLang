// Lưu trữ bền vững: nhiều dự án + lịch sử phiên bản trong IndexedDB (dự phòng localStorage nếu IndexedDB không có)
const DB = '2olang-web', MAX_SNAP = 40;
let db = null, memSnaps = [];

function req(r) { return new Promise((ok, no) => { r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); }); }
export async function openStorage() {
  try {
    db = await new Promise((ok, no) => {
      const r = indexedDB.open(DB, 1);
      r.onupgradeneeded = () => {
        const d = r.result;
        d.createObjectStore('projects', { keyPath: 'id' });
        const h = d.createObjectStore('history', { keyPath: 'id', autoIncrement: true });
        h.createIndex('pf', ['pid', 'file']);
        h.createIndex('pid', 'pid');
      };
      r.onsuccess = () => ok(r.result);
      r.onerror = () => no(r.error);
      r.onblocked = () => no(new Error('blocked'));
    });
  } catch (_) { db = null; }
  try { if (navigator.storage && navigator.storage.persist) navigator.storage.persist(); } catch (_) {}
  return !!db;
}
export const persistent = () => !!db;
const tx = (stores, mode = 'readonly') => db.transaction(stores, mode);

const LS = 'p:';
export const store = {
  newId: () => 'p' + Date.now().toString(36) + Math.random().toString(36).slice(2, 6),
  async list() {
    let all;
    if (db) all = await req(tx('projects').objectStore('projects').getAll());
    else all = Object.keys(localStorage).filter((k) => k.startsWith(LS)).map((k) => JSON.parse(localStorage.getItem(k)));
    return all.sort((a, b) => b.updated - a.updated);
  },
  async get(id) {
    if (db) return (await req(tx('projects').objectStore('projects').get(id))) || null;
    const s = localStorage.getItem(LS + id); return s ? JSON.parse(s) : null;
  },
  async put(p) {
    if (db) { await req(tx('projects', 'readwrite').objectStore('projects').put(p)); return; }
    localStorage.setItem(LS + p.id, JSON.stringify(p));
  },
  async remove(id) {
    if (db) {
      await req(tx('projects', 'readwrite').objectStore('projects').delete(id));
      const t = tx('history', 'readwrite'), ix = t.objectStore('history').index('pid');
      const keys = await req(ix.getAllKeys(IDBKeyRange.only(id)));
      for (const k of keys) t.objectStore('history').delete(k);
    } else { localStorage.removeItem(LS + id); memSnaps = memSnaps.filter((s) => s.pid !== id); }
  },
  async snap(pid, file, text) {
    const rec = { pid, file, text, t: Date.now() };
    if (!db) { memSnaps.push({ ...rec, id: memSnaps.length + 1 }); return; }
    const t = tx('history', 'readwrite'), os = t.objectStore('history');
    os.add(rec);
    const keys = await req(os.index('pf').getAllKeys(IDBKeyRange.only([pid, file])));
    for (const k of keys.slice(0, Math.max(0, keys.length - MAX_SNAP))) os.delete(k);
  },
  async snaps(pid, file) {
    if (!db) return memSnaps.filter((s) => s.pid === pid && s.file === file).reverse();
    return (await req(tx('history').objectStore('history').index('pf').getAll(IDBKeyRange.only([pid, file])))).reverse();
  },
};
