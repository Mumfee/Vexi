// Vexi PWA Service Worker — Offline App Shell + On-Demand Emblem Caching

const CACHE_VERSION = 'vexi-pwa-v7';
const ASSET_CACHE = 'vexi-assets-v2';

const APP_SHELL = [
  './',
  './index.html',
  './manifest.webmanifest',
  './icon.svg',
  './apple-touch-icon.png',
  './icon-192.png',
  './icon-512.png',
  './css/styles.css',
  './js/app.js',
  './js/color_utils.js',
  './js/flag_data.js',
  './js/flag_generator.js',
  './js/storage.js',
  './js/workspace.js',
  './js/emblem_shelf.js',
  './js/inspector.js',
  './js/hub.js',
];

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches.open(CACHE_VERSION)
      .then((cache) => Promise.all(
        APP_SHELL.map((u) =>
          fetch(u, { cache: 'no-cache' })
            .then((resp) => (resp.ok ? cache.put(u, resp) : null))
            .catch(() => null)
        )
      ))
      .then(() => self.skipWaiting())
  );
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys()
      .then((keys) => Promise.all(
        keys
          .filter((k) => k !== CACHE_VERSION && k !== ASSET_CACHE)
          .map((k) => caches.delete(k))
      ))
      .then(() => self.clients.claim())
  );
});

self.addEventListener('fetch', (event) => {
  const req = event.request;
  if (req.method !== 'GET') return;

  const url = new URL(req.url);
  if (url.origin !== self.location.origin) return;

  // Cache-first for static emblem PNGs & SVGs (immutable 1,410-emblem pack)
  if (url.pathname.includes('/SVGs_pngs/') || url.pathname.includes('/SVGs/')) {
    event.respondWith(
      caches.open(ASSET_CACHE).then(async (cache) => {
        const cached = await cache.match(req);
        if (cached) return cached;
        const resp = await fetch(req);
        if (resp.ok) cache.put(req, resp.clone());
        return resp;
      })
    );
    return;
  }

  // Network-first (bypassing 10-min GitHub Pages HTTP cache) with offline fallback
  event.respondWith(
    fetch(req, { cache: 'no-cache' })
      .then((resp) => {
        if (resp.ok) {
          caches.open(CACHE_VERSION).then((c) => c.put(req, resp.clone()));
        }
        return resp;
      })
      .catch(() => caches.match(req))
  );
});
