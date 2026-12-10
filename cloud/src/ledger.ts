// The usage ledger: one JSON line per finished plan or edit, for per-tester usage (P1-13). It keeps only
// what the report needs: who, when, which model and credential, the outcome, tokens and list-price cost.
// Never prompts, keys, headers or scores. The file is append-only, mode 0600.
//
// FLOWSTATE_SERVICE_LEDGER sets the file (default ~/.config/flowstate/usage.jsonl); "off" turns it off.
// `npm run -w cloud usage` reports it (cli-usage.ts).
import { appendFileSync, mkdirSync, readFileSync } from "node:fs";
import { homedir } from "node:os";
import path from "node:path";

export const DEFAULT_LEDGER = path.join(homedir(), ".config", "flowstate", "usage.jsonl");

export interface LedgerEntry {
  at: string;
  route: string;
  /** The tester's name; "local" on a service without tester tokens; "(rejected)" for a missing or bad token. */
  tester: string;
  kind: string | null;
  /** Whose account paid: "managed" (Flowstate's keys), "byok" (the tester's key) or "signIn" (their subscription). */
  credential: string;
  provider: string | null;
  model: string | null;
  status: string;
  code: string | null;
  ms: number;
  inputTokens: number;
  outputTokens: number;
  cacheReadTokens: number;
  costUsd: number;
}

const str = (v: unknown): string | null => (typeof v === "string" ? v : null);
const num = (v: unknown): number => (typeof v === "number" && Number.isFinite(v) ? v : 0);

/** The ledger entry for a log line (only the fields above are kept). */
export function entryOf(line: Record<string, unknown>): LedgerEntry {
  return {
    at: str(line.at) ?? new Date().toISOString(),
    route: str(line.route) ?? "",
    tester: str(line.tester) ?? (line.code === "unauthorized" ? "(rejected)" : "local"),
    kind: str(line.kind),
    credential: str(line.credential) ?? "managed",
    provider: str(line.provider),
    model: str(line.model),
    status: str(line.status) ?? "unknown",
    code: str(line.code),
    ms: num(line.ms),
    inputTokens: num(line.inputTokens),
    outputTokens: num(line.outputTokens),
    cacheReadTokens: num(line.cacheReadTokens),
    costUsd: num(line.costUsd),
  };
}

export class Ledger {
  constructor(readonly file: string) {
    mkdirSync(path.dirname(file), { recursive: true, mode: 0o700 });
  }

  static fromEnv(env = process.env): Ledger | null {
    const v = env.FLOWSTATE_SERVICE_LEDGER?.trim();
    if (v && /^(0|off|false|no)$/i.test(v)) return null;
    return new Ledger(v || DEFAULT_LEDGER);
  }

  /** Appends a finished plan or edit. Other routes, and a ledger that can't be written, are skipped. */
  record(line: Record<string, unknown>): void {
    if (line.route !== "/v1/plan" && line.route !== "/v1/edit") return;
    try {
      appendFileSync(this.file, JSON.stringify(entryOf(line)) + "\n", { mode: 0o600 });
    } catch (err) {
      console.error(`usage ledger: can't write ${this.file}: ${String(err)}`);
    }
  }

  /** Every entry, oldest first. Broken lines are skipped. */
  read(): LedgerEntry[] {
    let text: string;
    try {
      text = readFileSync(this.file, "utf8");
    } catch {
      return [];
    }
    const out: LedgerEntry[] = [];
    for (const raw of text.split("\n")) {
      if (!raw.trim()) continue;
      try {
        out.push(entryOf(JSON.parse(raw) as Record<string, unknown>));
      } catch {
        // A line cut short by a crash.
      }
    }
    return out;
  }
}

export interface TesterUsage {
  tester: string;
  requests: number;
  ok: number;
  failed: number;
  cancelled: number;
  plans: number;
  edits: number;
  /** Requests by whose account paid. */
  byCredential: Record<string, number>;
  inputTokens: number;
  outputTokens: number;
  /** List-price cost of requests on Flowstate's own keys: what the tester costs you. */
  managedCostUsd: number;
  /** List-price cost on the tester's own key or subscription: what it costs them (a subscription is flat-rate). */
  ownCostUsd: number;
  medianMs: number;
  firstAt: string;
  lastAt: string;
  models: Record<string, number>;
}

/** Usage per tester since `since` (inclusive), most expensive to Flowstate first. */
export function summarize(entries: LedgerEntry[], since: Date | null = null): TesterUsage[] {
  const by = new Map<string, { u: TesterUsage; ms: number[] }>();
  for (const e of entries) {
    if (since && new Date(e.at) < since) continue;
    let t = by.get(e.tester);
    if (!t) {
      t = {
        u: { tester: e.tester, requests: 0, ok: 0, failed: 0, cancelled: 0, plans: 0, edits: 0, byCredential: {}, inputTokens: 0,
             outputTokens: 0, managedCostUsd: 0, ownCostUsd: 0, medianMs: 0, firstAt: e.at, lastAt: e.at, models: {} },
        ms: [],
      };
      by.set(e.tester, t);
    }
    const u = t.u;
    u.requests++;
    if (e.status === "done") u.ok++;
    else if (e.status === "cancelled") u.cancelled++;
    else u.failed++;
    if (e.route === "/v1/edit") u.edits++;
    else u.plans++;
    u.byCredential[e.credential] = (u.byCredential[e.credential] ?? 0) + 1;
    u.inputTokens += e.inputTokens;
    u.outputTokens += e.outputTokens;
    if (e.credential === "managed") u.managedCostUsd += e.costUsd;
    else u.ownCostUsd += e.costUsd;
    if (e.status === "done") t.ms.push(e.ms);
    if (e.at < u.firstAt) u.firstAt = e.at;
    if (e.at > u.lastAt) u.lastAt = e.at;
    if (e.provider && e.model) {
      const m = `${e.provider}/${e.model}`;
      u.models[m] = (u.models[m] ?? 0) + 1;
    }
  }
  const out = [...by.values()].map(({ u, ms }) => {
    ms.sort((a, b) => a - b);
    u.medianMs = ms.length ? ms[Math.floor(ms.length / 2)]! : 0;
    return u;
  });
  return out.sort((a, b) => b.managedCostUsd - a.managedCostUsd || b.requests - a.requests);
}
