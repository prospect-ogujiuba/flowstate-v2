// Providers and sign-in (docs/bridge-spec.md, "Providers and sign-in"). Everything here is pi-ai's:
// the provider list, each provider's key and sign-in methods, and the sign-in flows themselves. The
// service adds two things:
// - The list for the plugin (GET /v1/providers), from pi-ai's catalog.
// - A vault for signed-in credentials. pi-ai's credential is too big for a keychain entry, and its
//   refresh token changes when it is refreshed. So the service keeps the credential, encrypted with a
//   key only the plugin holds, and the plugin keeps a short handle (`fsc1.<id>.<key>`) in the keychain
//   and sends it like an API key. Without the handle, the vault file can't be read. The service never
//   logs a handle or keeps its key.
import { createCipheriv, createDecipheriv, createHash, randomBytes, randomUUID } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import type { AuthPrompt, Credential, CredentialInfo, CredentialStore, Models } from "@earendil-works/pi-ai";
import { InMemoryCredentialStore } from "@earendil-works/pi-ai";
import { builtinModels } from "@earendil-works/pi-ai/providers/all";
import type { ProviderInfo, ServiceEvent, SignInPrompt } from "@flowstate/schema";
import { FlowstateError } from "./errors.ts";

// ---------- The provider list ----------

/** Every provider pi-ai has, with its key and sign-in methods and its chat models. */
export function providerList(models: Models, opts: { signIn: boolean }): ProviderInfo[] {
  return models.getProviders()
    .map((p): ProviderInfo => ({
      id: p.id,
      name: p.name,
      keyLabel: p.auth.apiKey?.name ?? null,
      signIn: opts.signIn && p.auth.oauth ? (p.auth.oauth.loginLabel ?? `Sign in: ${p.auth.oauth.name}`) : null,
      subscription: Boolean(p.auth.oauth?.isSubscription),
      models: models.getModels(p.id).map((m) => ({ id: m.id, name: m.name ?? m.id })),
    }))
    .filter((p) => p.keyLabel !== null || p.signIn !== null)
    .sort((a, b) => a.name.localeCompare(b.name));
}

// ---------- The vault ----------

const HANDLE = /^fsc1\.([0-9a-f]{32})\.([A-Za-z0-9_-]{43})$/;

export const isSealedKey = (key: string) => key.startsWith("fsc1.");

interface Sealed { v: 1; provider: string; iv: string; tag: string; data: string }

/**
 * Credentials sealed with AES-256-GCM, one file each, in a folder only this user can read
 * (FLOWSTATE_SERVICE_VAULT, default ~/.config/flowstate/vault). A file is named by a hash of its id.
 */
export class Vault {
  private locks = new Map<string, Promise<unknown>>();
  constructor(readonly dir: string) {}

  static fromEnv(): Vault {
    const dir = process.env.FLOWSTATE_SERVICE_VAULT?.trim() || path.join(os.homedir(), ".config", "flowstate", "vault");
    return new Vault(dir);
  }

  /** Seals a new credential and returns its handle. */
  seal(provider: string, credential: Credential): string {
    const id = randomBytes(16).toString("hex");
    const key = randomBytes(32);
    this.write(id, key, provider, credential);
    return `fsc1.${id}.${key.toString("base64url")}`;
  }

  /**
   * The credential store for one request on a handle: it holds only that handle's provider, and a
   * refresh writes the new credential back under the same handle. Throws `unauthorized` for a handle
   * that doesn't open (malformed, signed out, or from another service).
   */
  open(handle: string): { provider: string; store: CredentialStore } {
    const m = HANDLE.exec(handle);
    if (!m) throw new FlowstateError("unauthorized", "That sign-in isn't valid. Sign in again.");
    const [, id, keyText] = m as unknown as [string, string, string];
    const key = Buffer.from(keyText, "base64url");
    const { provider, credential } = this.read(id, key);
    let current: Credential | undefined = credential;
    const store: CredentialStore = {
      read: async (p) => (p === provider ? current : undefined),
      list: async (): Promise<readonly CredentialInfo[]> => (current ? [{ providerId: provider, type: current.type }] : []),
      // Refreshes on one handle are serialized: a refresh token is good for one use.
      modify: (p, fn) => this.serial(id, async () => {
        if (p !== provider) return undefined;
        current = this.read(id, key).credential; // another request may have refreshed it
        const next = await fn(current);
        if (next === undefined) return current;
        this.write(id, key, provider, next);
        return (current = next);
      }),
      delete: async () => {},
    };
    return { provider, store };
  }

  /** Deletes a handle's file (sign out). A handle that doesn't open is ignored. */
  remove(handle: string): void {
    const m = HANDLE.exec(handle);
    if (m) rmSync(this.file(m[1]!), { force: true });
  }

  private file(id: string) {
    return path.join(this.dir, `${createHash("sha256").update(id).digest("hex").slice(0, 40)}.json`);
  }

  private write(id: string, key: Buffer, provider: string, credential: Credential) {
    const iv = randomBytes(12);
    const cipher = createCipheriv("aes-256-gcm", key, iv);
    cipher.setAAD(Buffer.from(`${id}:${provider}`));
    const data = Buffer.concat([cipher.update(JSON.stringify(credential), "utf8"), cipher.final()]);
    const sealed: Sealed = { v: 1, provider, iv: iv.toString("base64"), tag: cipher.getAuthTag().toString("base64"), data: data.toString("base64") };
    mkdirSync(this.dir, { recursive: true, mode: 0o700 });
    const file = this.file(id);
    const tmp = `${file}.${process.pid}.tmp`;
    writeFileSync(tmp, JSON.stringify(sealed), { mode: 0o600 });
    renameSync(tmp, file);
  }

  private read(id: string, key: Buffer): { provider: string; credential: Credential } {
    const file = this.file(id);
    if (!existsSync(file)) throw new FlowstateError("unauthorized", "That sign-in has ended. Sign in again.");
    try {
      const sealed = JSON.parse(readFileSync(file, "utf8")) as Sealed;
      const decipher = createDecipheriv("aes-256-gcm", key, Buffer.from(sealed.iv, "base64"));
      decipher.setAAD(Buffer.from(`${id}:${sealed.provider}`));
      decipher.setAuthTag(Buffer.from(sealed.tag, "base64"));
      const text = Buffer.concat([decipher.update(Buffer.from(sealed.data, "base64")), decipher.final()]).toString("utf8");
      return { provider: sealed.provider, credential: JSON.parse(text) as Credential };
    } catch {
      throw new FlowstateError("unauthorized", "That sign-in isn't valid. Sign in again.");
    }
  }

  private serial<T>(id: string, task: () => Promise<T>): Promise<T> {
    const next = (this.locks.get(id) ?? Promise.resolve()).then(task, task);
    this.locks.set(id, next.catch(() => undefined));
    return next;
  }
}

// ---------- Sign-in ----------

const LOGIN_TIMEOUT_MS = 10 * 60_000;

interface Pending { resolve: (value: string) => void; reject: (err: Error) => void }

/** Sign-ins in progress, so a prompt's answer (POST /v1/auth/answer) reaches the flow that asked. */
export class SignIns {
  private running = new Map<string, Map<string, Pending>>();
  constructor(
    private vault: Vault,
    private deviceId: () => string,
    /** The providers to sign in with; tests pass their own. */
    private collection: (store: CredentialStore) => Models = (store) => builtinModels({ credentials: store }),
  ) {}

  /**
   * Runs a provider's own sign-in flow and streams its steps. Ends with `signedIn` (the sealed
   * handle) and resolves, or throws. The flow's browser callback goes to this machine, so a sign-in
   * that can't call back (a hosted service) asks for the address the browser ended on instead.
   */
  async run(providerId: string, send: (e: ServiceEvent) => void, signal: AbortSignal): Promise<void> {
    const store = new InMemoryCredentialStore();
    const models = this.collection(store);
    const provider = models.getProvider(providerId);
    if (!provider?.auth.oauth) throw new FlowstateError("bad_request", `${providerId} has no sign-in; use its API key`);

    const loginId = randomUUID();
    const pending = new Map<string, Pending>();
    this.running.set(loginId, pending);
    const timeout = AbortSignal.timeout(LOGIN_TIMEOUT_MS);
    const both = AbortSignal.any([signal, timeout]);
    send({ type: "signInStarted", loginId });
    try {
      await models.login(providerId, "oauth", {
        signal: both,
        prompt: (p) => this.ask(p, pending, send, both),
        notify: (e) => {
          if (e.type === "auth_url") send({ type: "signInUrl", url: e.url, instructions: e.instructions ?? null });
          else if (e.type === "device_code") send({ type: "signInCode", code: e.userCode, url: e.verificationUri });
          else if (e.type === "info") send({ type: "signInInfo", message: e.message });
        },
      }, { getDeviceId: this.deviceId });
    } catch (err) {
      if (timeout.aborted) throw new FlowstateError("cancelled", "The sign-in took too long. Try again.");
      if (signal.aborted) throw new FlowstateError("cancelled", "Sign-in cancelled");
      throw new FlowstateError("unauthorized", `Sign-in failed: ${err instanceof Error ? err.message : String(err)}`);
    } finally {
      this.running.delete(loginId);
      for (const p of pending.values()) p.reject(new Error("sign-in ended"));
    }
    const credential = await store.read(providerId);
    if (!credential) throw new FlowstateError("provider", "The sign-in finished without a credential");
    send({ type: "signedIn", provider: providerId, key: this.vault.seal(providerId, credential) });
  }

  /** Answers a prompt. False when no sign-in is waiting on it. */
  answer(loginId: string, promptId: string, value: string): boolean {
    const p = this.running.get(loginId)?.get(promptId);
    if (!p) return false;
    this.running.get(loginId)!.delete(promptId);
    p.resolve(value);
    return true;
  }

  private ask(p: AuthPrompt, pending: Map<string, Pending>, send: (e: ServiceEvent) => void, signal: AbortSignal): Promise<string> {
    const promptId = randomUUID();
    const prompt: SignInPrompt = {
      promptId,
      kind: p.type === "manual_code" ? "code" : p.type,
      message: p.message,
      placeholder: "placeholder" in p ? (p.placeholder ?? null) : null,
      options: p.type === "select" ? p.options.map((o) => ({ id: o.id, label: o.label })) : null,
    };
    return new Promise<string>((resolve, reject) => {
      pending.set(promptId, { resolve, reject });
      const stop = () => {
        pending.delete(promptId);
        reject(new Error("prompt closed"));
      };
      // A code prompt races the browser callback; it closes when the callback wins.
      p.signal?.addEventListener("abort", stop, { once: true });
      signal.addEventListener("abort", stop, { once: true });
      send({ type: "signInPrompt", prompt });
    });
  }
}

/** A stable id for this service install, which some sign-in flows send (OpenAI's agent host id). */
export function deviceIdFrom(vault: Vault): () => string {
  return () => {
    const file = path.join(vault.dir, "device-id");
    if (existsSync(file)) return readFileSync(file, "utf8").trim();
    mkdirSync(vault.dir, { recursive: true, mode: 0o700 });
    const id = randomUUID();
    writeFileSync(file, id, { mode: 0o600 });
    return id;
  };
}
