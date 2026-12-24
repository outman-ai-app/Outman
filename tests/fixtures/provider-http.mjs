import { createServer } from "node:http";
import { writeFileSync } from "node:fs";
const server = createServer((req, res) => {
  res.setHeader("content-type", "application/json");
  if (req.method !== "GET") {
    res.writeHead(405).end();
    return;
  }
  if (req.url === "/available/v1/models") {
    if (!req.headers.authorization?.startsWith("Bearer sample-"))
      return res.writeHead(401).end();
    return res.end(
      JSON.stringify({
        data: Array.from({ length: 19 }, (_, i) => ({
          id: "test-model-" + (i + 1),
        })),
      }),
    );
  }
  if (req.url === "/restricted/v1/models")
    res
      .writeHead(
        req.headers.authorization?.startsWith("Bearer sample-") ? 403 : 401,
      )
      .end();
  else if (req.url === "/v1/models")
    res.end(
      JSON.stringify({ data: [{ id: "sample-model" }, { id: "sample-2" }] }),
    );
  else if (req.url === "/v1/usage")
    res.end(JSON.stringify({ balance: 12.5, currency: "USD" }));
  else if (req.url === "/quota")
    res.end(
      JSON.stringify({
        account: { remaining: 9, limit: 10 },
        windows: [{ name: "Daily", used: 2, limit: 5 }],
      }),
    );
  else res.writeHead(404).end();
});
server.listen(0, "127.0.0.1", () =>
  writeFileSync(process.argv[2], String(server.address().port)),
);
setTimeout(() => server.close(), 240000).unref();
