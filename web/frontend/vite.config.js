import react from '@vitejs/plugin-react'
import { defineConfig } from 'vite'

// /api calls go to the Spring Boot backend, so the browser sees one origin (no CORS setup needed).
export default defineConfig({
  plugins: [react()],
  server: {
    port: 5173,
    proxy: {
      // xfwd tells the backend the visitor's address: the first account and game uploads are only accepted from this PC.
      '/api': { target: process.env.SITESENSE_API ?? 'http://localhost:8080', xfwd: true },
    },
  },
})
