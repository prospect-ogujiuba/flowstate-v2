import assert from "node:assert/strict";
import { test } from "node:test";
import { limitHeaderNames, usageFromHeaders } from "./usage.ts";

const NOW = 1_800_000_000_000;

test("Codex plans: the primary and secondary windows, named by length", () => {
  const w = usageFromHeaders({
    "X-Codex-Primary-Used-Percent": "23.5", "x-codex-primary-window-minutes": "300", "x-codex-primary-reset-after-seconds": "600",
    "x-codex-secondary-used-percent": "8", "x-codex-secondary-window-minutes": "10080", "x-codex-secondary-reset-at": "1800100000",
  }, NOW);
  assert.deepEqual(w, [
    { label: "5-hour limit", usedPercent: 23.5, resetsAtMs: NOW + 600_000 },
    { label: "Weekly limit", usedPercent: 8, resetsAtMs: 1_800_100_000_000 },
  ]);
});

test("Claude plans: utilization as a fraction, reset in epoch seconds", () => {
  const w = usageFromHeaders({ "anthropic-ratelimit-unified-5h-utilization": "0.42", "anthropic-ratelimit-unified-5h-reset": "1800000600" }, NOW);
  assert.equal(w.length, 1);
  assert.equal(w[0]!.label, "5-hour limit");
  assert.ok(Math.abs(w[0]!.usedPercent - 42) < 1e-9);
  assert.equal(w[0]!.resetsAtMs, 1_800_000_600_000);
});

test("no usage headers, or broken ones, report nothing; percentages stay in 0..100", () => {
  assert.deepEqual(usageFromHeaders({ "content-type": "text/event-stream" }), []);
  assert.deepEqual(usageFromHeaders({ "x-codex-primary-used-percent": "n/a" }), []);
  assert.equal(usageFromHeaders({ "x-codex-primary-used-percent": "130" })[0]!.usedPercent, 100);
});

test("the log gets header names, never values", () => {
  assert.deepEqual(limitHeaderNames({ "X-Codex-Primary-Used-Percent": "23", "x-ratelimit-remaining-requests": "9", authorization: "Bearer x" }),
    ["x-codex-primary-used-percent", "x-ratelimit-remaining-requests"]);
});
