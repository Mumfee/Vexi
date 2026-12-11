// Offline IndexedDB storage for saved flags, custom SVG emblems, and favorites

const DB_NAME = 'vexi_studio_db';
const DB_VERSION = 1;

let _dbPromise = null;

function openDb() {
  if (_dbPromise) return _dbPromise;
  _dbPromise = new Promise((resolve, reject) => {
    const req = indexedDB.open(DB_NAME, DB_VERSION);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains('flags')) {
        db.createObjectStore('flags', { keyPath: 'id' });
      }
      if (!db.objectStoreNames.contains('custom_emblems')) {
        db.createObjectStore('custom_emblems', { keyPath: 'stem' });
      }
      if (!db.objectStoreNames.contains('meta')) {
        db.createObjectStore('meta', { keyPath: 'key' });
      }
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
  return _dbPromise;
}

function txRun(storeName, mode, fn) {
  return openDb().then((db) => new Promise((resolve, reject) => {
    const tx = db.transaction(storeName, mode);
    const store = tx.objectStore(storeName);
    const res = fn(store);
    tx.oncomplete = () => resolve(res && 'result' in res ? res.result : res);
    tx.onerror = () => reject(tx.error);
  }));
}

// ---- Saved Flags ----

export async function listSavedFlags() {
  const all = await txRun('flags', 'readonly', (s) => s.getAll());
  return (all || []).sort((a, b) => (b.updatedAt || 0) - (a.updatedAt || 0));
}

export async function getSavedFlag(id) {
  return txRun('flags', 'readonly', (s) => s.get(id));
}

export async function putSavedFlag(record) {
  return txRun('flags', 'readwrite', (s) => s.put(record));
}

export async function deleteSavedFlag(id) {
  return txRun('flags', 'readwrite', (s) => s.delete(id));
}

// ---- Custom Emblems ----

export async function listCustomEmblems() {
  return (await txRun('custom_emblems', 'readonly', (s) => s.getAll())) || [];
}

export async function putCustomEmblem(record) {
  return txRun('custom_emblems', 'readwrite', (s) => s.put(record));
}

export async function deleteCustomEmblem(stem) {
  return txRun('custom_emblems', 'readwrite', (s) => s.delete(stem));
}

// ---- Favorites ----

export async function loadFavorites() {
  try {
    const rec = await txRun('meta', 'readonly', (s) => s.get('favorites'));
    return new Set(Array.isArray(rec?.value) ? rec.value : []);
  } catch {
    return new Set();
  }
}

export async function saveFavorites(favSet) {
  return txRun('meta', 'readwrite', (s) => s.put({ key: 'favorites', value: Array.from(favSet) }));
}

// ---- Asset Base Auto-Detection (works via serve.py, repo root /webapp/, or standalone dist) ----

let _assetBase = null;

export async function resolveAssetBase() {
  if (_assetBase !== null) return _assetBase;
  const candidates = ['./', '../'];
  for (const base of candidates) {
    try {
      const resp = await fetch(`${base}SVGs/svg_data.json`, { method: 'HEAD' });
      if (resp.ok) {
        _assetBase = base;
        return _assetBase;
      }
    } catch {
      // Try next candidate
    }
  }
  _assetBase = './';
  return _assetBase;
}
