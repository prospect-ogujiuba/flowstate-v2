import assert from "node:assert/strict";
import { mkdtempSync, readFileSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { test } from "node:test";
import { Ledger, summarize } from "./ledger.ts";

const line = (over: Record<string, unknown>) => ({
  at: "2026-12-08T10:00:00.000Z", route: "/v1/plan", tester: "alex", kind: null, code: null, credential: "managed", provider: "deepseek",
  model: "deepseek-flash", status: "done", ms: 4000, inputTokens: 1000, outputTokens: 500, cacheReadTokens: 0, costUsd: 0.002, ...over,
});

test("records plans and edits only, with no prompt or key fields, in a private file", () => {
  const file = path.join(mkdtempSync(path.join(tmpdir(), "ledger-")), "usage.jsonl");
  const l = new Ledger(file);
  l.record({ ...line({}), promptChars: 40, prompt: "secret idea", key: "sk-x" });
  l.record(line({ route: "/v1/auth/login" }));
  l.record(line({ route: "/v1/edit", status: "error", code: "refused" }));
  const text = readFileSync(file, "utf8");
  assert.equal(text.trim().split("\n").length, 2);
  assert.ok(!text.includes("secret") && !text.includes("sk-x") && !text.includes("promptChars"));
  assert.equal(statSync(file).mode & 0o777, 0o600);
  assert.equal(l.read()[1]!.code, "refused");
});

test("summarizes per tester: outcomes, who paid, cost to Flowstate, since a date", () => {
  const rows = summarize([
    line({}),
    line({ status: "error", costUsd: 0.001 }),
    line({ credential: "signIn", provider: "openai-codex", model: "gpt-5.6-luna", costUsd: 0.05 }),
    line({ route: "/v1/edit", status: "cancelled", ms: 100 }),
    line({ tester: "sam", costUsd: 0.5 }),
    line({ tester: "old", at: "2026-11-01T00:00:00.000Z", costUsd: 9 }),
  ], new Date("2026-12-01"));
  assert.equal(new Ledger(path.join(mkdtempSync(path.join(tmpdir(), "ledger-")), "u.jsonl")).read().length, 0);
  assert.deepEqual(rows.map((r) => r.tester), ["sam", "alex"]);
  const alex = rows[1]!;
  assert.equal(alex.requests, 4);
  assert.equal(alex.ok, 2);
  assert.equal(alex.failed, 1);
  assert.equal(alex.cancelled, 1);
  assert.equal(alex.edits, 1);
  assert.deepEqual(alex.byCredential, { managed: 3, signIn: 1 });
  assert.ok(Math.abs(alex.managedCostUsd - 0.005) < 1e-9);
  assert.ok(Math.abs(alex.ownCostUsd - 0.05) < 1e-9);
  assert.equal(alex.models["openai-codex/gpt-5.6-luna"], 1);
});

test("a request without a valid token is a rejection, not a local user", () => {
  const file = path.join(mkdtempSync(path.join(tmpdir(), "ledger-")), "usage.jsonl");
  const l = new Ledger(file);
  l.record({ at: "2026-12-08T10:00:00.000Z", route: "/v1/plan", status: "error", code: "unauthorized", ms: 1 });
  l.record({ at: "2026-12-08T10:00:00.000Z", route: "/v1/plan", status: "done", ms: 1 });
  assert.deepEqual(l.read().map((e) => e.tester), ["(rejected)", "local"]);
});
