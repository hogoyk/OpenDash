// Cross-origin isolation for static hosts that cannot set response headers (GitHub Pages): every same-origin response
// gets COOP / COEP / CORP, so the page has SharedArrayBuffer (the wasm threads). Registered by shell_opendash.html.
self.addEventListener('install', function() { self.skipWaiting(); });
self.addEventListener('activate', function(e) { e.waitUntil(self.clients.claim()); });
self.addEventListener('fetch', function(e) {
  var r = e.request;
  if (r.cache === 'only-if-cached' && r.mode !== 'same-origin') return;
  if (new URL(r.url).origin !== self.location.origin) return;   // (cross-origin: as is)
  e.respondWith(fetch(r).then(function(res) {
    if (res.status === 0) return res;
    var h = new Headers(res.headers);
    h.set('Cross-Origin-Opener-Policy', 'same-origin');
    h.set('Cross-Origin-Embedder-Policy', 'require-corp');
    h.set('Cross-Origin-Resource-Policy', 'same-origin');
    return new Response(res.body, { status: res.status, statusText: res.statusText, headers: h });
  }));
});
