// Per-tester usage from the service's ledger (ledger.ts).
//
//   npm run -w cloud usage                      # everything in the ledger
//   npm run -w cloud usage -- --since 7d        # the last 7 days (also 24h, or a date: 2026-12-01)
//   npm run -w cloud usage -- --tester alex     # one tester, with their models
//   npm run -w cloud usage -- --json            # the summary as JSON
//   npm run -w cloud usage -- --file PATH       # another ledger (default FLOWSTATE_SERVICE_LEDGER)
import { DEFAULT_LEDGER, Ledger, summarize, type TesterUsage } from "./ledger.ts";

const argv = process.argv.slice(2);
const arg = (name: string): string | undefined => {
  const i = argv.indexOf(`--${name}`);
  return i >= 0 ? argv[i + 1] : undefined;
};

function sinceOf(v: string | undefined): Date | null {
  if (!v) return null;
  const m = /^(\d+)([hd])$/.exec(v);
  if (m) return new Date(Date.now() - Number(m[1]) * (m[2] === "h" ? 3_600_000 : 86_400_000));
  const d = new Date(v);
  if (Number.isNaN(d.getTime())) throw new Error(`--since: use 24h, 7d or a date, not "${v}"`);
  return d;
}

const file = arg("file") ?? process.env.FLOWSTATE_SERVICE_LEDGER ?? DEFAULT_LEDGER;
const since = sinceOf(arg("since"));
const only = arg("tester");
let rows = summarize(new Ledger(file).read(), since);
if (only) rows = rows.filter((r) => r.tester === only);

if (argv.includes("--json")) {
  console.log(JSON.stringify(rows, null, 2));
  process.exit(0);
}

const usd = (n: number) => (n === 0 ? "-" : n < 0.01 ? "<$0.01" : `$${n.toFixed(2)}`);
const k = (n: number) => (n >= 1_000_000 ? `${(n / 1_000_000).toFixed(1)}M` : n >= 1000 ? `${Math.round(n / 1000)}k` : String(n));
const day = (iso: string) => iso.slice(0, 16).replace("T", " ");
const paidBy = (r: TesterUsage) =>
  ["managed", "signIn", "byok"].filter((c) => r.byCredential[c]).map((c) => `${{ managed: "ours", signIn: "sub", byok: "key" }[c]} ${r.byCredential[c]}`).join(", ");

const head = ["tester", "requests", "ok", "failed", "plans/edits", "paid by", "tokens in/out", "cost to you", "their cost", "median", "last seen"];
const table = rows.map((r) => [
  r.tester, String(r.requests), String(r.ok), String(r.failed + r.cancelled), `${r.plans}/${r.edits}`, paidBy(r),
  `${k(r.inputTokens)}/${k(r.outputTokens)}`, usd(r.managedCostUsd), usd(r.ownCostUsd), `${(r.medianMs / 1000).toFixed(1)}s`, day(r.lastAt),
]);
const widths = head.map((h, i) => Math.max(h.length, ...table.map((row) => row[i]!.length)));
const fmt = (row: string[]) => row.map((c, i) => c.padEnd(widths[i]!)).join("  ");

console.log(`Usage from ${file}${since ? ` since ${since.toISOString().slice(0, 16).replace("T", " ")}` : ""}`);
if (rows.length === 0) {
  console.log("No requests.");
  process.exit(0);
}
console.log(fmt(head));
for (const row of table) console.log(fmt(row));
const total = rows.reduce((s, r) => s + r.managedCostUsd, 0);
console.log(`\nCost to you (Flowstate's keys, at list price): ${usd(total)}. "sub" = their subscription, "key" = their own API key.`);
if (only) for (const r of rows) for (const [m, n] of Object.entries(r.models)) console.log(`  ${m}: ${n}`);
