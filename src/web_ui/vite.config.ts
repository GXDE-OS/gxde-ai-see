import react from '@vitejs/plugin-react'
import { defineConfig } from 'vite'
import { sharedConfig } from './vite.shared.ts'

// https://vite.dev/config/
export default defineConfig({
  ...sharedConfig,
  plugins: [react()],
})
