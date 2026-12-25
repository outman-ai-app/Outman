import { spawn } from "node:child_process";
import { randomBytes, randomUUID } from "node:crypto";
import { once } from "node:events";
import { createInterface } from "node:readline";
import { resolve, join, dirname } from "node:path";
import { tmpdir } from "node:os";
import { mkdtempSync } from "node:fs";
import { rm } from "node:fs/promises";
import { setTimeout as wait } from "node:timers/promises";
import assert from "node:assert/strict";
export function temp(t) {
  const dir = mkdtempSync(join(tmpdir(), "AW 测试 "));
  t.after(async () => {
    for (const stop of t.stops ?? []) await stop();
    // Windows can retain a CLI's working directory briefly after exit.
    await rm(dir, {
      recursive: true,
      force: true,
      maxRetries: 10,
      retryDelay: 100,
    });
  });
  return dir;
}
export async function start(t, dir, demo = true, port = 0, env = process.env) {
  const boot =
    process.env.OUTMAN_TEST_PACKAGED === "1"
      ? join(dirname(process.execPath), "boot.mjs")
      : resolve("apps/server/.output/boot.mjs");
  const child = spawn(process.execPath, [boot], {
    cwd: dir,
    env,
    windowsHide: true,
    stdio: ["pipe", "pipe", "pipe"],
  });
  const exit = once(child, "exit");
  child.stderr.on("data", (data) => console.error(data.toString()));
  const lines = createInterface({ input: child.stdout });
  const stop = async () => {
    if (child.exitCode === null) {
      child.stdin.end();
      const timer = setTimeout(() => child.kill(), 2500);
      await exit;
      clearTimeout(timer);
    }
  };
  (t.stops ??= []).push(stop);
  t.after(stop);
  const token = randomBytes(32).toString("hex"),
    instance = randomUUID();
  child.stdin.write(
    JSON.stringify({ protocol: 1, dir, instance, token, demo, port }) + "\n",
  );
  const [line] = await Promise.race([
    once(lines, "line", { signal: AbortSignal.timeout(15000) }),
    exit.then(() => ["{}"]),
  ]);
  const ready = JSON.parse(line);
  assert.equal(ready.instance, instance);
  assert.equal(ready.protocol, 1);
  const url = "http://127.0.0.1:" + ready.port + "/api/v1/",
    headers = {
      authorization: "Bearer " + token,
      "content-type": "application/json",
    };
  async function api(path, body, status = 200, method = body ? "POST" : "GET") {
    const res = await fetch(url + path, {
      method,
      headers,
      body: body
        ? JSON.stringify({ commandId: randomUUID(), ...body })
        : undefined,
      signal: AbortSignal.timeout(20000),
    });
    const data = await res.json();
    assert.equal(
      res.status,
      status,
      path + " " + JSON.stringify(data).slice(0, 500),
    );
    return data;
  }
  async function until(id, ...states) {
    let task;
    for (let i = 0; i < 200; i++) {
      task = (await api("tasks/" + id)).task;
      if (states.includes(task.status)) return task;
      await wait(100);
    }
    throw Error(JSON.stringify(task).slice(-800));
  }
  return { api, until, child, stop, url, headers, port: ready.port };
}
