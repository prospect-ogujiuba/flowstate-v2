// The settings sheet (v1's Settings and AI Connection, as one sheet): which AI writes (Flowstate's
// own, or a provider the user signs in to or has a key for), MIDI out and the preview synth, usage,
// and the build ID. The provider list, and how each one connects, come from the service (pi-ai).

import type { ProviderInfo, Session, SignInState } from "@flowstate/schema";
import { useEffect, useRef, useState } from "preact/hooks";
import { Button, SecretField, Select, Sheet, SheetSection, TextField, Toggle, UsageMeter } from "../components/index.ts";
import { ROLE_LABELS, type Role } from "./clip.ts";
import type { Studio } from "./useStudio.ts";

export type SettingsSection = "ai" | "midi" | "account";

// Until the service answers: the providers Flowstate was tested with.
const FALLBACK: ProviderInfo[] = [
  { id: "anthropic", name: "Anthropic", keyLabel: "Anthropic API key", signIn: null, subscription: false, models: [] },
  { id: "deepseek", name: "DeepSeek", keyLabel: "DeepSeek API key", signIn: null, subscription: false, models: [] },
  { id: "google", name: "Google", keyLabel: "Gemini API key", signIn: null, subscription: false, models: [] },
  { id: "openai", name: "OpenAI", keyLabel: "OpenAI API key", signIn: null, subscription: false, models: [] },
  { id: "openrouter", name: "OpenRouter", keyLabel: "OpenRouter API key", signIn: null, subscription: false, models: [] },
];

const ACTIVE = new Set<SignInState["stage"]>(["starting", "waiting"]);

export function SettingsSheet({ open, section, studio, session, onClose }: {
  open: boolean;
  section: SettingsSection | null;
  studio: Studio;
  session: Session;
  onClose: () => void;
}) {
  const { send, gap, providers, signIn } = studio;
  const s = session.settings;
  const [provider, setProvider] = useState(s.provider?.provider ?? "");
  const [model, setModel] = useState(s.provider?.model ?? "");
  const [key, setKey] = useState("");
  const [answer, setAnswer] = useState("");
  const body = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) { setKey(""); return; }
    setProvider(s.provider?.provider ?? "");
    setModel(s.provider?.model ?? "");
    if (!providers?.list) void send({ type: "listProviders" });
    if (section) requestAnimationFrame(() => body.current?.querySelector(`[data-section="${section}"]`)?.scrollIntoView({ block: "start" }));
  }, [open]);

  // Until the service's list arrives: the short built-in one, with the session's own provider in it, so
  // the current choice always shows.
  const loaded = providers?.list ?? null;
  const base = loaded ?? FALLBACK;
  const list = s.provider && !base.some((p) => p.id === s.provider!.provider)
    ? [{ id: s.provider.provider, name: s.provider.provider, keyLabel: null, signIn: null, subscription: false,
         models: [{ id: s.provider.model, name: s.provider.model }] }, ...base]
    : base;
  const info = list.find((p) => p.id === provider) ?? null;
  const chosen = provider ? { provider, model: model.trim() } : null;
  const saved = s.provider ? `${s.provider.provider}/${s.provider.model}` : "";
  const dirty = (chosen ? `${chosen.provider}/${chosen.model}` : "") !== saved;
  const keyGap = gap("apiKey");
  // hasKey is about the session's provider; the picker may show another one.
  const stored = s.hasKey && provider === s.provider?.provider;
  const running = signIn && ACTIVE.has(signIn.stage) ? signIn : null;
  const lastForThis = signIn && signIn.provider === provider ? signIn : null;
  const u = s.usage;

  // A sign-in that finishes uses the chosen model at once, so the next idea runs on it.
  useEffect(() => {
    if (signIn?.stage === "done" && signIn.provider === provider && chosen?.model && dirty) void send({ type: "setProvider", provider: chosen });
  }, [signIn?.stage]);

  const useModel = () => void send({ type: "setProvider", provider: chosen });
  const modelOptions = info?.models.length
    ? [...(model && !info.models.some((m) => m.id === model) ? [{ value: model, label: model }] : []), ...info.models.map((m) => ({ value: m.id, label: m.name === m.id ? m.id : `${m.name} (${m.id})` }))]
    : null;

  return (
    <Sheet open={open} title="Settings" onClose={onClose} footer={<Button size="sm" onClick={onClose}>Done</Button>}>
      <div ref={body} class="st-sheet-body">
        <div data-section="ai">
          <SheetSection title="AI connection">
            <div class="st-pair">
              <Select label="Provider" value={provider} onChange={(v) => { setProvider(v); setModel(""); setKey(""); }}
                options={[{ value: "", label: "Flowstate (no setup)" }, ...list.map((p) => ({ value: p.id, label: p.name }))]} />
              {modelOptions ? (
                <Select label="Model" value={model} onChange={setModel} options={[{ value: "", label: "Choose a model" }, ...modelOptions]} />
              ) : (
                <TextField label="Model" value={provider ? model : ""} disabled={!provider} placeholder={provider ? "e.g. gpt-5.5" : "Chosen by Flowstate"} onInput={setModel} />
              )}
            </div>
            <div class="st-row">
              <Button size="sm" disabled={!dirty || (chosen !== null && !chosen.model)} onClick={useModel}>Use this model</Button>
              <span class="st-note">Now: {s.provider ? `${s.provider.provider} • ${s.provider.model}` : `Flowstate's own AI${s.managed ? ` (${s.managed.provider} • ${s.managed.model})` : ""}`}</span>
            </div>
            {providers?.error && <p class="st-note">Can't get the provider list from the AI service: {providers.error}</p>}
            {!loaded && !providers?.error && <p class="st-note">Loading the provider list…</p>}
            {provider && s.byokEnabled && (
              <div class="st-access">
                {stored && (
                  <div class="st-row">
                    <Button size="sm" unavailable={keyGap} onClick={() => void send({ type: "setApiKey", provider, key: null })}>Sign out</Button>
                    <span class="st-note">Connected to {info?.name ?? provider}. Flowstate keeps the sign-in or key in your OS keychain.</span>
                  </div>
                )}
                {info?.signIn && !running && !stored && (
                  <div class="st-row">
                    <Button size="sm" disabled={!!keyGap} unavailable={keyGap} onClick={() => { setAnswer(""); void send({ type: "signIn", provider }); }}>{info.signIn}</Button>
                    <span class="st-note">{info.subscription ? "Uses your own subscription. Your browser opens to sign in." : "Your browser opens to sign in."}</span>
                  </div>
                )}
                {running && running.provider === provider && <SignInProgress state={running} answer={answer} setAnswer={setAnswer} studio={studio} />}
                {lastForThis?.stage === "failed" && lastForThis.error && <p class="st-note" role="alert">Sign-in didn't finish: {lastForThis.error.message}</p>}
                {!stored && (info?.keyLabel ?? !info) && (
                  <>
                    <SecretField
                      label="Your API key"
                      value={key}
                      placeholder={stored ? "Connected. Paste a key to replace the sign-in or key" : "Stored in your OS keychain, never in the project"}
                      hint={`${info?.keyLabel ?? "The provider's API key"}${info?.signIn ? ", in place of signing in" : ""}. Flowstate never shows it again.`}
                      onInput={setKey}
                    />
                    <div class="st-row">
                      <Button size="sm" disabled={!keyGap && !key.trim()} unavailable={keyGap}
                        onClick={() => { void send({ type: "setApiKey", provider, key: key.trim() }); setKey(""); }}>Save key</Button>
                    </div>
                  </>
                )}
              </div>
            )}
          </SheetSection>
        </div>
        <div data-section="midi">
          <SheetSection title="Sound and MIDI out">
            <Toggle label="Preview synth (built-in sounds)" checked={s.previewSynth} onChange={(enabled) => void send({ type: "setPreviewSynth", enabled })} />
            <div class="st-pair">
              <Select label="This instance sends" value={session.midiOut.role ?? ""} onChange={(v) => void send({ type: "setMidiOut", midiOut: { ...session.midiOut, role: v ? (v as Role) : null } })}
                options={[{ value: "", label: "All parts" }, ...(["chords", "bass", "melody", "drums", "pad", "arp", "counter"] as Role[]).map((r) => ({ value: r, label: `${ROLE_LABELS[r]} only` }))]} />
              <Select label="MIDI channel" value={session.midiOut.channel === null ? "" : String(session.midiOut.channel)} onChange={(v) => void send({ type: "setMidiOut", midiOut: { ...session.midiOut, channel: v ? Number(v) : null } })}
                options={[{ value: "", label: "Each part's own" }, ...Array.from({ length: 16 }, (_, i) => ({ value: String(i + 1), label: `Channel ${i + 1}` }))]} />
            </div>
            <p class="st-note">One Flowstate per track works with no routing: set each instance to send one part.</p>
          </SheetSection>
        </div>
        <div data-section="account">
          <SheetSection title="Account and usage">
            {s.limits && s.limits.length > 0 && (
              <>
                {s.limits.map((w) => (
                  <UsageMeter key={w.label} label={`${w.label} (${s.provider?.provider ?? ""})`} value={Math.max(0, 1 - w.usedPercent / 100)}
                    valueText={`${Math.round(w.usedPercent)}% used${w.resetsAtMs ? `, resets ${resetText(w.resetsAtMs)}` : ""}`}
                    tone={w.usedPercent > 90 ? "danger" : w.usedPercent > 70 ? "warn" : "ok"} />
                ))}
                <p class="st-note">From your subscription, as the provider reported it on your last request.</p>
              </>
            )}
            {u ? (
              <UsageMeter label="Usage" value={u.limit ? Math.max(0, 1 - u.used / u.limit) : 1}
                valueText={u.limit ? `${Math.round(Math.max(0, 1 - u.used / u.limit) * 100)}% remaining` : `${u.used} used, no limit`}
                tone={u.limit && u.used / u.limit > 0.9 ? "danger" : u.limit && u.used / u.limit > 0.7 ? "warn" : "ok"} />
            ) : (
              !s.limits?.length && <p class="st-note">{s.provider ? "Your provider's usage limits show here after your next request, if it reports them." : "Flowstate's own AI has no usage limit in this build."}</p>
            )}
            <p class="st-note">Build <span class="fs-num">{s.buildId}</span></p>
          </SheetSection>
        </div>
      </div>
    </Sheet>
  );
}

function resetText(ms: number): string {
  const d = new Date(ms);
  const sameDay = d.toDateString() === new Date().toDateString();
  return sameDay ? `at ${d.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" })}` : `${d.toLocaleDateString([], { weekday: "short", month: "short", day: "numeric" })}`;
}

function SignInProgress({ state, answer, setAnswer, studio }: { state: SignInState; answer: string; setAnswer: (v: string) => void; studio: Studio }) {
  const { send } = studio;
  const p = state.prompt;
  return (
    <div class="st-signin" aria-live="polite">
      {state.code ? (
        <p class="st-note">Enter this code on the page that opened: <span class="fs-num st-signin__code">{state.code}</span></p>
      ) : (
        <p class="st-note">{state.stage === "starting" ? "Starting the sign-in" : "Finish signing in in your browser."} {state.instructions ?? ""}</p>
      )}
      {state.url && <TextField label="Sign-in page (if your browser didn't open)" value={state.url} readOnly onInput={() => {}} />}
      {state.info && <p class="st-note">{state.info}</p>}
      {p && (
        <div class="st-row">
          {p.kind === "select" && p.options ? (
            <Select label={p.message} value={answer} onChange={setAnswer} options={[{ value: "", label: "Choose" }, ...p.options.map((o) => ({ value: o.id, label: o.label }))]} />
          ) : p.kind === "secret" ? (
            <SecretField label={p.message} value={answer} placeholder={p.placeholder ?? undefined} onInput={setAnswer} />
          ) : (
            <TextField label={p.kind === "code" ? `${p.message} (only if the browser can't finish by itself)` : p.message} value={answer} placeholder={p.placeholder ?? undefined} onInput={setAnswer} />
          )}
          <Button size="sm" disabled={!answer.trim()} onClick={() => { void send({ type: "signInReply", promptId: p.promptId, value: answer.trim() }); setAnswer(""); }}>Continue</Button>
        </div>
      )}
      <div class="st-row">
        <Button size="sm" variant="ghost" onClick={() => void send({ type: "cancelSignIn" })}>Cancel sign-in</Button>
      </div>
    </div>
  );
}
