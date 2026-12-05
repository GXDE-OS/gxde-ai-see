import { defineConfig } from 'vite-compat'
import { sharedConfig } from './vite.shared.ts'

export default defineConfig({
  ...sharedConfig,
  // Match the automatic React JSX runtime used by the primary build. Vite 7's
  // esbuild handles TSX directly; the Vite 8 React plugin is not loaded here.
  esbuild: { jsx: 'automatic' },
})
