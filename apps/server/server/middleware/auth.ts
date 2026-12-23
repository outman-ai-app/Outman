import { defineEventHandler, setResponseHeader } from "h3";
import { host, fail } from "../services/host";
import { timingSafeEqual } from "node:crypto";
export default defineEventHandler((e) => {
  const h = e.node.req.headers;
  setResponseHeader(e, "cache-control", "no-store");
  if (
    !host ||
    h.host !== "127.0.0.1:" + host.port ||
    h.origin !== undefined ||
    h["sec-fetch-site"] ||
    e.method === "OPTIONS"
  )
    return fail(e, 403, "FORBIDDEN");
  const a = Buffer.from(h.authorization || ""),
    b = Buffer.from("Bearer " + host.token);
  if (a.length !== b.length || !timingSafeEqual(a, b))
    return fail(e, 401, "UNAUTHORIZED");
  if (!e.path.startsWith("/api/v1/")) return fail(e, 404, "NOT_FOUND");
});
