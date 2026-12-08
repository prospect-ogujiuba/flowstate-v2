// A subscription's own usage limits, read from the provider's response headers (P1-24). Providers that
// sell a plan report how much of each window is used:
// - OpenAI Codex (ChatGPT plans): x-codex-primary-used-percent, -window-minutes, -reset-after-seconds or
//   -reset-at, and the same for `secondary` (the 5-hour and weekly windows).
// - Anthropic (Claude plans): anthropic-ratelimit-unified-5h-utilization (0..1) and -reset (epoch seconds),
//   and the same for 7d.
// Anything else reports nothing. Header values never hold credentials.
import type { UsageWindow } from "@flowstate/schema";

type Headers = Record<string, string>;

const num = (h: Headers, name: string): number | null => {
  const v = h[name];
  if (v === undefined || v.trim() === "") return null;
  const n = Number(v);
  return Number.isFinite(n) ? n : null;
};

const clampPercent = (n: number) => Math.max(0, Math.min(100, n));

function windowLabel(minutes: number | null, fallback: string): string {
  if (minutes === null) return fallback;
  if (minutes % (60 * 24 * 7) === 0) return minutes === 60 * 24 * 7 ? "Weekly limit" : `${minutes / (60 * 24 * 7)}-week limit`;
  if (minutes % (60 * 24) === 0) return minutes === 60 * 24 ? "Daily limit" : `${minutes / (60 * 24)}-day limit`;
  if (minutes % 60 === 0) return `${minutes / 60}-hour limit`;
  return `${minutes}-minute limit`;
}

/** The usage windows in one response's headers (names lowercased), or an empty list. */
export function usageFromHeaders(raw: Headers, now = Date.now()): UsageWindow[] {
  const h: Headers = {};
  for (const [k, v] of Object.entries(raw)) h[k.toLowerCase()] = v;
  const out: UsageWindow[] = [];

  for (const [which, fallback] of [["primary", "Short-term limit"], ["secondary", "Weekly limit"]] as const) {
    const used = num(h, `x-codex-${which}-used-percent`);
    if (used === null) continue;
    const after = num(h, `x-codex-${which}-reset-after-seconds`);
    const at = num(h, `x-codex-${which}-reset-at`);
    out.push({
      label: windowLabel(num(h, `x-codex-${which}-window-minutes`), fallback),
      usedPercent: clampPercent(used),
      resetsAtMs: after !== null ? now + after * 1000 : at !== null ? at * 1000 : null,
    });
  }

  for (const [key, label] of [["5h", "5-hour limit"], ["7d", "Weekly limit"]] as const) {
    const used = num(h, `anthropic-ratelimit-unified-${key}-utilization`);
    if (used === null) continue;
    const reset = num(h, `anthropic-ratelimit-unified-${key}-reset`);
    out.push({ label, usedPercent: clampPercent(used * 100), resetsAtMs: reset !== null ? reset * 1000 : null });
  }
  return out;
}

/** Names (never values) of headers that look like usage or rate limits, for the log: shows which formats a provider sends. */
export function limitHeaderNames(raw: Headers): string[] {
  return Object.keys(raw).map((k) => k.toLowerCase()).filter((k) => /ratelimit|rate-limit|codex|usage|quota/.test(k)).sort();
}
