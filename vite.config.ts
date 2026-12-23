import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'

// core.js と core.wasm は対で動く。2つの中身から作ったハッシュを URL に付け、
// どちらかが変われば両方とも新しい URL で取り直されるようにする。
const wasmHash = createHash('sha256')
  .update(readFileSync(new URL('./public/wasm/core.js', import.meta.url)))
  .update(readFileSync(new URL('./public/wasm/core.wasm', import.meta.url)))
  .digest('hex')
  .slice(0, 12)

// https://vite.dev/config/
export default defineConfig({
  plugins: [react()],
  define: { __WASM_HASH__: JSON.stringify(wasmHash) },
})
