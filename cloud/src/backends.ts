// Model backends for the planner.
// - "pi": any provider pi-ai supports (Anthropic, OpenAI, Google, OpenRouter, ...). The production
//   path: provider, model and credential are chosen per request, with the service's own key
//   ("managed", from the provider's usual environment variable) or the user's key ("byok").
//   Each conversation runs on a pi-agent-core Agent: the transcript is Pi messages, the capabilities'
//   tools run in its loop, and the planner's review runs as its `finishTurn`.
// - "claude-code": headless Claude Code (`claude -p`) on the developer's own subscription login.
//   Development and eval runs only; never an end-user path. It takes no tools.
import { spawn } from "node:child_process";
import { mkdtempSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { Agent, type AgentTool, type BeforeToolCallContext, type BeforeToolCallResult, type StreamFn } from "@earendil-works/pi-agent-core";
import { toToolDeclaration, type AssistantMessage, type CredentialStore, type Message, type Models, type ThinkingLevel } from "@earendil-works/pi-ai";
import { builtinModels } from "@earendil-works/pi-ai/providers/all";
import { credentialsFileFromEnv, FileCredentialStore } from "./credentials.ts";
import { FlowstateError, providerFailure } from "./errors.ts";

export interface Turn { role: "user" | "assistant"; text: string }
export interface Completion {
  text: string;
  inputTokens: number;
  outputTokens: number;
  cacheReadTokens: number;
  /** What the provider would charge at list price (pi-ai's model prices), in USD; 0 when unknown. */
  costUsd?: number;
  /** Time to the first streamed event of any kind (thinking or text), from the call. */
  firstTokenMs: number | null;
  /** Time to the first answer text, after any thinking. */
  firstTextMs: number | null;
  /** Tools the model called on the way to this reply. */
  toolCalls?: string[];
}
export interface TokenUsage {
  inputTokens: number;
  outputTokens: number;
  cacheReadTokens: number;
  costUsd: number;
}
export interface CompleteOptions {
  /** Called with each answer-text delta as it streams in. Thinking is not passed on. */
  onText?: (delta: string) => void;
  /** Aborting stops the provider stream; the call rejects. */
  signal?: AbortSignal;
}

/** What a conversation starts from: the system prompt, its named sections, and any tools (capabilities). */
export interface Prompt {
  system: string;
  sections?: Record<string, string>;
  /** Tools the model may call. Only the pi backend offers them. */
  tools?: AgentTool[];
  /** Checks every tool call before it runs (the capabilities' allowlist). Without it, every call is refused. */
  beforeToolCall?: (call: Pick<BeforeToolCallContext, "toolCall" | "args">) => Promise<BeforeToolCallResult | undefined>;
}

export interface ConverseHooks {
  /** A new assistant reply starts streaming: after the request, a repair request or a tool result. */
  onReplyStart?: () => void;
  /** Each answer-text delta. Thinking is not passed on. */
  onText?: (delta: string) => void;
  /**
   * Each finished reply that calls no tools, with usage and timings since the last request. Returns the next
   * request (a repair) or null to end. A throw ends the conversation and rejects with that error.
   */
  review: (reply: Completion) => string | null;
  signal?: AbortSignal;
}

export interface Backend {
  name: string;
  provider: string;
  model: string;
  complete(system: string, turns: Turn[], options?: CompleteOptions): Promise<Completion>;
  /**
   * A whole conversation, repairs included, after `history` (earlier turns, oldest first, alternating and starting
   * with the user). Backends without it are driven turn by turn (`converse`).
   */
  converse?(prompt: Prompt, first: string, hooks: ConverseHooks, history?: Turn[]): Promise<void>;
}

/** The system prompt with its sections as one text, as pi-ai renders it, for backends without system messages. */
export function systemText(prompt: Prompt): string {
  return [prompt.system, ...Object.values(prompt.sections ?? {})].filter((s) => s.length > 0).join("\n\n");
}

/**
 * Runs a conversation on any backend: its own `converse`, or one `complete` call per reply. Tools need `converse`.
 * `history` is earlier turns the model sees before `first` (an edit's lineage path).
 */
export async function converse(backend: Backend, prompt: Prompt, first: string, hooks: ConverseHooks, history: Turn[] = []): Promise<void> {
  if (backend.converse) return backend.converse(prompt, first, hooks, history);
  const system = systemText(prompt);
  const turns: Turn[] = [...history, { role: "user", text: first }];
  for (;;) {
    hooks.onReplyStart?.();
    const completion = await backend.complete(system, turns, {
      ...(hooks.onText ? { onText: hooks.onText } : {}),
      ...(hooks.signal ? { signal: hooks.signal } : {}),
    });
    const next = hooks.review(completion);
    if (next === null) return;
    turns.push({ role: "assistant", text: completion.text }, { role: "user", text: next });
  }
}

export type Credential =
  | { kind: "managed" }
  | { kind: "byok"; apiKey: string }
  /** A sign-in from the vault (signin.ts): pi-ai reads, and refreshes, the credential through `store`. */
  | { kind: "signIn"; store: CredentialStore };
export interface ModelSelection {
  /** A pi-ai provider id ("anthropic", "openai", "google", "openrouter", ...) or "claude-code". */
  provider: string;
  model: string;
  credential: Credential;
  /** Thinking effort; "off" asks the provider not to think at all. Default "high". */
  reasoning?: Reasoning;
  /** Each provider response's headers (pi backend), e.g. for a subscription's usage limits (usage.ts). */
  onResponse?: (headers: Record<string, string>) => void;
  /** Each finished model reply's tokens and list-price cost (pi backend), repairs and failed requests included. */
  onUsage?: (usage: TokenUsage) => void;
}

export type Reasoning = ThinkingLevel | "off";

const DEFAULT_MODEL: Record<string, string> = { "claude-code": "opus", anthropic: "claude-opus-5" };
const MAX_OUTPUT_TOKENS = 32000;

/**
 * The backend for one request.
 * Throws `bad_request` on an unknown provider or model, a BYOK selection without a key, or BYOK on claude-code.
 */
export function backendFor(sel: ModelSelection, collection: Models = builtinCollection()): Backend {
  if (sel.provider === "claude-code") {
    if (sel.credential.kind !== "managed") throw new FlowstateError("bad_request", "claude-code is a dev backend and takes no key");
    return claudeCodeBackend(sel.model, sel.reasoning ?? "high");
  }
  // A sign-in gets a collection of its own, holding only that credential, so nothing falls back to the service's keys.
  if (sel.credential.kind === "signIn") return piBackend(sel, builtinModels({ credentials: sel.credential.store }));
  return piBackend(sel, collection);
}

/**
 * The CLI and eval default, from the environment:
 * FLOWSTATE_PLANNER_BACKEND (claude-code | pi; "api" means pi with Anthropic), FLOWSTATE_PLANNER_PROVIDER,
 * FLOWSTATE_PLANNER_MODEL, FLOWSTATE_PLANNER_REASONING. Keys come from the provider's environment
 * variable (ANTHROPIC_API_KEY, OPENAI_API_KEY, GEMINI_API_KEY, OPENROUTER_API_KEY, ...).
 */
export function selectionFromEnv(overrides: { provider?: string; model?: string; reasoning?: Reasoning } = {}): ModelSelection {
  const backend = process.env.FLOWSTATE_PLANNER_BACKEND ?? "claude-code";
  let provider: string;
  if (backend === "claude-code") provider = "claude-code";
  else if (backend === "api") provider = "anthropic";
  else if (backend === "pi") provider = process.env.FLOWSTATE_PLANNER_PROVIDER ?? "anthropic";
  else throw new Error(`unknown FLOWSTATE_PLANNER_BACKEND '${backend}' (use pi or claude-code)`);
  provider = overrides.provider ?? provider;
  const model = overrides.model ?? process.env.FLOWSTATE_PLANNER_MODEL ?? DEFAULT_MODEL[provider];
  if (!model) throw new Error(`no default model for provider '${provider}'; set FLOWSTATE_PLANNER_MODEL or --model`);
  const reasoning = overrides.reasoning ?? (process.env.FLOWSTATE_PLANNER_REASONING as Reasoning | undefined);
  return { provider, model, credential: { kind: "managed" }, ...(reasoning ? { reasoning } : {}) };
}

// One collection for the process: it holds catalogs, and the developer's subscription logins when
// FLOWSTATE_PLANNER_CREDENTIALS names a file (credentials.ts; dev only). BYOK keys are passed per request.
let builtin: Models | undefined;
export function builtinCollection(): Models {
  if (builtin) return builtin;
  const file = credentialsFileFromEnv();
  return (builtin = builtinModels(file ? { credentials: new FileCredentialStore(file) } : {}));
}

function piBackend(sel: ModelSelection, models: Models): Backend {
  if (!models.getProvider(sel.provider)) throw new FlowstateError("bad_request", `unknown provider '${sel.provider}'`);
  const model = models.getModel(sel.provider, sel.model);
  if (!model) {
    const known = models.getModels(sel.provider).map((m) => m.id);
    throw new FlowstateError("bad_request", `unknown model '${sel.model}' for ${sel.provider} (known: ${known.slice(0, 20).join(", ")}${known.length > 20 ? ", ..." : ""})`);
  }
  // An empty BYOK key would silently fall back to the service's own key.
  if (sel.credential.kind === "byok" && !sel.credential.apiKey.trim()) throw new FlowstateError("bad_request", "BYOK request without a key");
  const apiKey = sel.credential.kind === "byok" ? sel.credential.apiKey : undefined;

  // pi-ai turns thinking off when no reasoning level is given. A level the model lacks is raised to the next one it has.
  const level = sel.reasoning ?? "high";
  const streamFn: StreamFn = (m, context, options) => {
    const { reasoning, apiKey: _resolved, ...rest } = options ?? {};
    return models.streamSimple(m, context, {
      ...rest,
      ...(reasoning ? { reasoning } : {}),
      maxTokens: Math.min(MAX_OUTPUT_TOKENS, m.maxTokens),
      ...(apiKey ? { apiKey } : {}),
      ...(sel.onResponse ? { onResponse: (r: { headers: Record<string, string> }) => sel.onResponse!(r.headers) } : {}),
      // Codex reports a plan's usage in its HTTP headers, which only its SSE transport passes on.
      ...(sel.onResponse && m.api === "openai-codex-responses" ? { transport: "sse" as const } : {}),
    });
  };

  const run = async (prompt: Prompt, history: Message[], first: string, hooks: ConverseHooks): Promise<void> => {
    if (hooks.signal?.aborted) throw new FlowstateError("cancelled", "planner call aborted");
    const tools = prompt.tools ?? [];
    const agent = new Agent({
      // The leading system message carries the prompt, its sections and the tools, so the loop adds none.
      initialState: {
        model,
        thinkingLevel: level === "off" ? "off" : level,
        tools,
        messages: [{
          role: "system", content: prompt.system, timestamp: Date.now(),
          ...(prompt.sections && Object.keys(prompt.sections).length ? { sections: prompt.sections } : {}),
          ...(tools.length ? { toolsAdded: tools.map(toToolDeclaration) } : {}),
        }, ...history],
      },
      streamFn,
      toolExecution: "sequential",
    });

    let toolCallCount = 0;
    agent.beforeToolCall = async (call) => {
      if (!prompt.beforeToolCall) return { block: true, reason: `tool '${call.toolCall.name}' is not allowed` };
      if (++toolCallCount > MAX_TOOL_CALLS) return { block: true, reason: "no more tool calls in this request: write the score now" };
      return prompt.beforeToolCall(call);
    };

    // Usage and timings since the last request (the prompt or a repair), across any tool turns.
    let segment = newSegment();
    let failure: unknown;
    let ended = false;
    agent.subscribe((event) => {
      if (event.type === "message_start" && event.message.role === "assistant") hooks.onReplyStart?.();
      else if (event.type === "message_update") {
        const e = event.assistantMessageEvent;
        if (segment.firstTokenMs === null && (e.type === "text_delta" || e.type === "thinking_delta")) segment.firstTokenMs = Date.now() - segment.started;
        if (e.type === "text_delta") {
          segment.firstTextMs ??= Date.now() - segment.started;
          hooks.onText?.(e.delta);
        }
      } else if (event.type === "message_end" && event.message.role === "assistant") {
        const u = event.message.usage;
        segment.inputTokens += u.input;
        segment.outputTokens += u.output;
        segment.cacheReadTokens += u.cacheRead;
        segment.costUsd += u.cost?.total ?? 0;
        sel.onUsage?.({ inputTokens: u.input, outputTokens: u.output, cacheReadTokens: u.cacheRead, costUsd: u.cost?.total ?? 0 });
      } else if (event.type === "tool_execution_start") segment.toolCalls.push(event.toolName);
    });

    // The planner's review runs as the turn's finish: a repair goes in as a follow-up, which the loop sends next.
    agent.finishTurn = ({ message }) => {
      if (message.stopReason === "error" || message.stopReason === "aborted") return;
      if (message.stopReason === "length") {
        failure = new FlowstateError("truncated", "planner hit the output token limit before finishing the score");
        return { action: "end" };
      }
      if (message.content.some((b) => b.type === "toolCall")) return; // the loop sends the tool results
      try {
        const { started: _, ...stats } = segment;
        const next = hooks.review({ ...stats, text: textOf(message) });
        if (next === null) {
          ended = true;
          return { action: "end" };
        }
        segment = newSegment();
        agent.followUp({ role: "user", content: next, timestamp: Date.now() });
        return;
      } catch (err) {
        failure = err;
        return { action: "end" };
      }
    };

    const onAbort = () => agent.abort();
    hooks.signal?.addEventListener("abort", onAbort, { once: true });
    try {
      await agent.prompt(first);
    } finally {
      hooks.signal?.removeEventListener("abort", onAbort);
    }
    if (failure !== undefined) throw failure;
    if (hooks.signal?.aborted) throw new FlowstateError("cancelled", "planner call aborted");
    const last = agent.state.messages.findLast((m): m is AssistantMessage => m.role === "assistant");
    // pi-ai maps refusals and safety stops to "error", and the output-token limit to "length".
    if (last && (last.stopReason === "error" || last.stopReason === "aborted")) {
      const raw = last.stopReason === "aborted" ? "aborted" : last.rawStopReason ?? last.stopReason;
      throw providerFailure(raw, `planner call failed (${sel.provider}/${sel.model}, ${raw}): ${last.errorMessage ?? "no details"}`);
    }
    if (!ended) throw new FlowstateError("provider", `planner conversation ended without a reply (${sel.provider}/${sel.model})`);
  };

  const backend: Backend = {
    name: "pi",
    provider: sel.provider,
    model: sel.model,
    converse: (prompt, first, hooks, history = []) => run(prompt, history.map((t) => toMessage(t, model)), first, hooks),
    // One reply to a replayed conversation, through the same agent loop.
    async complete(system, turns, options = {}) {
      let reply: Completion | undefined;
      const earlier = turns.slice(0, -1).map((t) => toMessage(t, model));
      await run({ system }, earlier, turns.at(-1)!.text, {
        ...(options.onText ? { onText: options.onText } : {}),
        ...(options.signal ? { signal: options.signal } : {}),
        review: (r) => ((reply = r), null),
      });
      return reply!;
    },
  };
  return backend;
}

// Tool calls one request may make before further calls are refused.
const MAX_TOOL_CALLS = 4;

function newSegment() {
  return { started: Date.now(), inputTokens: 0, outputTokens: 0, cacheReadTokens: 0, costUsd: 0, firstTokenMs: null as number | null, firstTextMs: null as number | null, toolCalls: [] as string[] };
}

const textOf = (m: AssistantMessage) => m.content.flatMap((b) => (b.type === "text" ? [b.text] : [])).join("");

// Repair turns replay the planner's earlier answer as an assistant message.
function toMessage(t: Turn, model: { api: AssistantMessage["api"]; provider: string; id: string }): Message {
  if (t.role === "user") return { role: "user", content: t.text, timestamp: Date.now() };
  return {
    role: "assistant",
    content: [{ type: "text", text: t.text }],
    api: model.api,
    provider: model.provider,
    model: model.id,
    usage: { input: 0, output: 0, cacheRead: 0, cacheWrite: 0, totalTokens: 0, cost: { input: 0, output: 0, cacheRead: 0, cacheWrite: 0, total: 0 } },
    stopReason: "stop",
    timestamp: Date.now(),
  };
}

function claudeCodeBackend(model: string, reasoning: Reasoning): Backend {
  // A clean working directory keeps repo CLAUDE.md/AGENTS.md out of the planner's context.
  const cwd = mkdtempSync(path.join(os.tmpdir(), "flowstate-planner-"));
  const env = { ...process.env };
  // An API key in the environment would take precedence over the subscription login.
  delete env.ANTHROPIC_API_KEY;
  delete env.ANTHROPIC_AUTH_TOKEN;

  return {
    name: "claude-code",
    provider: "claude-code",
    model,
    complete(system, turns, options = {}) {
      const args = [
        "-p", "--output-format", "stream-json", "--verbose", "--include-partial-messages",
        // claude has no "off" or "minimal" effort; low is its floor.
        "--model", model, "--effort", reasoning === "minimal" || reasoning === "off" ? "low" : reasoning,
        "--tools", "", "--no-session-persistence", "--system-prompt", system,
      ];
      return new Promise((resolve, reject) => {
        if (options.signal?.aborted) return reject(new FlowstateError("cancelled", "planner call aborted"));
        const started = Date.now();
        let firstTokenMs: number | null = null;
        let firstTextMs: number | null = null;
        let result: { result?: string; is_error?: boolean; usage?: Record<string, number> } | undefined;
        let buffered = "";
        let stderr = "";
        const child = spawn("claude", args, { cwd, env, stdio: ["pipe", "pipe", "pipe"] });
        const onAbort = () => child.kill("SIGTERM");
        options.signal?.addEventListener("abort", onAbort, { once: true });

        // One JSON event per line: partial-message stream events, then a final "result".
        const onLine = (line: string) => {
          if (!line.trim()) return;
          let msg: { type?: string; event?: { type?: string; delta?: { type?: string; text?: string } } } & typeof result;
          try {
            msg = JSON.parse(line);
          } catch {
            return;
          }
          if (msg.type === "result") result = msg;
          const delta = msg.type === "stream_event" && msg.event?.type === "content_block_delta" ? msg.event.delta : undefined;
          if (!delta) return;
          if (firstTokenMs === null && (delta.type === "text_delta" || delta.type === "thinking_delta")) firstTokenMs = Date.now() - started;
          if (delta.type === "text_delta" && delta.text) {
            firstTextMs ??= Date.now() - started;
            options.onText?.(delta.text);
          }
        };
        child.stdout.on("data", (d) => {
          buffered += d;
          let nl;
          while ((nl = buffered.indexOf("\n")) >= 0) {
            onLine(buffered.slice(0, nl));
            buffered = buffered.slice(nl + 1);
          }
        });
        child.stderr.on("data", (d) => (stderr += d));
        child.on("error", reject);
        child.on("close", (code) => {
          options.signal?.removeEventListener("abort", onAbort);
          onLine(buffered);
          if (options.signal?.aborted) return reject(new FlowstateError("cancelled", "planner call aborted"));
          if (!result) return reject(new FlowstateError("provider", `claude -p exited ${code}: ${stderr.slice(0, 400)}`));
          if (code !== 0 || result.is_error || typeof result.result !== "string")
            return reject(providerFailure("", `claude -p failed (${code}): ${(result.result ?? stderr).slice(0, 400)}`));
          resolve({
            text: result.result,
            inputTokens: result.usage?.input_tokens ?? 0,
            outputTokens: result.usage?.output_tokens ?? 0,
            cacheReadTokens: result.usage?.cache_read_input_tokens ?? 0,
            firstTokenMs,
            firstTextMs,
          });
        });
        child.stdin.end(flatten(turns));
      });
    },
  };
}

// `claude -p` takes one prompt, so a repair conversation is replayed as a single message.
function flatten(turns: Turn[]): string {
  if (turns.length === 1) return turns[0]!.text;
  return turns
    .map((t) => (t.role === "user" ? `### Request\n${t.text}` : `### Your previous answer\n${t.text}`))
    .join("\n\n");
}
