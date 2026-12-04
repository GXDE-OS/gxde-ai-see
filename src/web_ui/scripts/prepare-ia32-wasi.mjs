// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
import { readFileSync, writeFileSync } from 'node:fs'
import { createRequire } from 'node:module'
import { dirname, join } from 'node:path'

// Rolldown has no Linux ia32 native binding. Its WASI loader reserves 1 GiB
// initially, but Node 20 ia32 cannot create a Uint8Array of that length. Keep
// both initial memory and growth below that limit. This changes the installed
// build tool only; 64-bit builds retain its original memory settings.
if (process.platform === 'linux' && process.arch === 'ia32') {
  const require = createRequire(import.meta.url)
  const entry = require.resolve('@rolldown/binding-wasm32-wasi')
  const metadata = JSON.parse(readFileSync(join(dirname(entry), 'package.json'), 'utf8'))
  const original = `const __sharedMemory = new WebAssembly.Memory({
  initial: 16384,
  maximum: 65536,
  shared: true,
})`
  const patched = `const __sharedMemory = new WebAssembly.Memory({
  // GXDE AI See: 256 MiB initial / 512 MiB maximum on Linux ia32.
  initial: process.arch === 'ia32' ? 4096 : 16384,
  maximum: process.arch === 'ia32' ? 8192 : 65536,
  shared: true,
})`
  const source = readFileSync(entry, 'utf8')
  if (metadata.version !== '1.2.16') {
    throw new Error('Review the ia32 WASI memory fix before changing Rolldown 1.2.16')
  }
  if (!source.includes(patched)) {
    if (source.split(original).length !== 2) {
      throw new Error('Unexpected Rolldown WASI loader: review its ia32 memory settings')
    }
    writeFileSync(entry, source.replace(original, patched))
  }
  console.log('Prepared Rolldown WASI memory for Linux ia32 (256–512 MiB)')
}
