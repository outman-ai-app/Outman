import { defineNitroPlugin } from "nitropack/runtime";
import { host, start } from "../services/host";
export default defineNitroPlugin((app) => {
  if (host) {
    start();
    app.hooks.hook("close", () => host.close());
  }
});
