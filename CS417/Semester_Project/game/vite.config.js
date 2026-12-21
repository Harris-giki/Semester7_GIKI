import { defineConfig } from 'vite';

// SharedArrayBuffer (needed by the pthreads WebAssembly engine) only exists on
// cross-origin isolated pages, so the dev and preview servers send the same
// COOP/COEP headers as vercel.json does in production.
const isolation = {
  'Cross-Origin-Opener-Policy': 'same-origin',
  'Cross-Origin-Embedder-Policy': 'require-corp',
};

export default defineConfig({
  server: { headers: isolation },
  preview: { headers: isolation },
  build: { target: 'es2022', chunkSizeWarningLimit: 1500 },
});
