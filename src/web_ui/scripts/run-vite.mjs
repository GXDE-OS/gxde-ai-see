// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
import { createRequire } from 'node:module'
import { dirname, join } from 'node:path'
import { spawnSync } from 'node:child_process'

// Node 20 on these CPUs cannot execute Rolldown's SIMD-enabled WASI build,
// and Rolldown does not publish their native bindings. Rollup/esbuild do.
const compat = ['loong64', 'riscv64'].includes(process.arch)
  || process.env.GXDE_WEB_UI_COMPAT === '1'
const require = createRequire(import.meta.url)
const packageName = compat ? 'vite-compat' : 'vite'
const cli = join(dirname(require.resolve(`${packageName}/package.json`)), 'bin/vite.js')
if (compat) console.log(`Using Vite 7.3 compatibility build for ${process.arch}`)
const args = [...process.execArgv, cli, ...process.argv.slice(2)]
if (compat) args.push('--config', 'vite.compat.config.ts')
const result = spawnSync(process.execPath, args, { stdio: 'inherit' })
if (result.error) throw result.error
process.exitCode = result.status ?? 1
