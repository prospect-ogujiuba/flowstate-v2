import assert from "node:assert/strict";
import { mkdtempSync, statSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { test } from "node:test";
import { FileCredentialStore } from "./credentials.ts";

test("file credential store keeps one credential per provider, private to the user", async () => {
  const file = path.join(mkdtempSync(path.join(os.tmpdir(), "fs-cred-")), "sub", "credentials.json");
  const store = new FileCredentialStore(file);
  assert.equal(await store.read("openai"), undefined);

  await store.modify("openai", async () => ({ type: "api_key", key: "k1" }));
  await store.modify("deepseek", async () => ({ type: "api_key", key: "k2" }));
  assert.equal(statSync(file).mode & 0o777, 0o600);

  // A second store on the same file sees what the first wrote; undefined from fn leaves the entry.
  const again = new FileCredentialStore(file);
  assert.deepEqual(await again.read("openai"), { type: "api_key", key: "k1" });
  assert.deepEqual(await again.modify("openai", async () => undefined), { type: "api_key", key: "k1" });
  assert.deepEqual((await again.list()).map((c) => c.providerId).sort(), ["deepseek", "openai"]);

  await again.delete("openai");
  assert.equal(await store.read("openai"), undefined);
  assert.deepEqual(await store.read("deepseek"), { type: "api_key", key: "k2" });
});
