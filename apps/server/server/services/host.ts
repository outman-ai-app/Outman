import { Worker } from "node:worker_threads";
import type { H3Event } from "h3";
import { setResponseStatus } from "h3";
import { randomUUID } from "node:crypto";
type Reply = { status: number; body: Record<string, unknown> };
type Host = {
  credential?: (id: string, key: string) => void;
  token: string;
  dir: string;
  demo: boolean;
  worker: string;
  port: number;
  ready: Promise<void>;
  close: () => Promise<void>;
  request: (path: string, method?: string, body?: unknown) => Promise<Reply>;
};
export const host = (globalThis as typeof globalThis & { workspaceHost: Host })
  .workspaceHost;
export function fail(event: H3Event, status: number, code: string) {
  setResponseStatus(event, status);
  return {
    code,
    message: code,
    retryable: status >= 500,
    requestId: randomUUID(),
  };
}
export function start() {
  const worker = new Worker(host.worker, {
    workerData: { dir: host.dir, demo: host.demo },
  });
  host.credential = (id, key) =>
    worker.postMessage({ id, method: "credential", body: key });
  const pending = new Map<string, (r: Reply) => void>();
  host.ready = new Promise((resolve, reject) => {
    worker.once("error", () => reject(Error("STORAGE_START")));
    worker.on("message", ({ id, reply, credential }) => {
      if (credential) {
        process.stdout.write(JSON.stringify({ id, credential }) + "\n");
        return;
      }
      if (id === "ready") return resolve();
      pending.get(id)?.(reply);
      pending.delete(id);
    });
  });
  let closing = false;
  worker.on("exit", () => {
    if (!closing) process.exit(3);
  });
  host.request = (path, method = "GET", body = {}) =>
    new Promise((resolve) => {
      const id = randomUUID();
      pending.set(id, resolve);
      worker.postMessage({ id, path, method, body });
    });
  host.close = async () => {
    closing = true;
    await worker.terminate();
  };
}
