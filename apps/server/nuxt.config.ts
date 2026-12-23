import { defineNuxtConfig } from "nuxt/config";
import type { NitroConfig } from "nitropack";
const nitro = {
  preset: "node-listener",
  serveStatic: false,
  minify: false,
  imports: false,
} satisfies NitroConfig;
export default defineNuxtConfig({
  compatibilityDate: "2026-06-01",
  ssr: false,
  pages: false,
  devtools: { enabled: false },
  telemetry: false,
  nitro,
});
