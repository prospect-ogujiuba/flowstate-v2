import assert from "node:assert/strict";
import { mkdtempSync, readdirSync, readFileSync } from "node:fs";
import type { AddressInfo } from "node:net";
import os from "node:os";
import path from "node:path";
import { after, test } from "node:test";
import { createModels, createProvider, type CredentialStore, type OAuthCredential } from "@earendil-works/pi-ai";
import { builtinModels } from "@earendil-works/pi-ai/providers/all";
import { ProviderList, ServiceEvent } from "@flowstate/schema";
import { FlowstateError } from "./errors.ts";
import { createService, selectionFor, type ServiceConfig } from "./service.ts";
import { providerList, SignIns, Vault } from "./signin.ts";

const tmpVault = () => new Vault(mkdtempSync(path.join(os.tmpdir(), "fs-vault-")));
const cred = (access: string): OAuthCredential => ({ type: "oauth", access, refresh: `r-${access}`, expires: Date.now() + 3_600_000 });

test("the provider list is pi-ai's: key and sign-in methods, and models", () => {
  const list = providerList(builtinModels(), { signIn: true });
  const openai = list.find((p) => p.id === "openai")!;
  assert.ok(openai.keyLabel);
  assert.ok(openai.signIn);
  assert.equal(openai.subscription, true);
  assert.ok(openai.models.length > 0);
  assert.equal(list.find((p) => p.id === "deepseek")!.signIn, null);
  // With sign-in off, no provider offers it, and one that only signs in is left out.
  const off = providerList(builtinModels(), { signIn: false });
  assert.ok(off.every((p) => p.signIn === null && p.keyLabel !== null));
  ProviderList.parse({ protocol: "flowstate.bridge.v0", providers: list });
});

test("the vault opens a handle only with its key, and a refresh stays under the same handle", async () => {
  const vault = tmpVault();
  const handle = vault.seal("openai", cred("a1"));
  assert.match(handle, /^fsc1\.[0-9a-f]{32}\.[A-Za-z0-9_-]{43}$/);
  assert.ok(handle.length < 100, "fits a keychain entry and a header");
  // Nothing readable on disk: no token, no handle.
  const files = readdirSync(vault.dir).map((f) => readFileSync(path.join(vault.dir, f), "utf8")).join("\n");
  assert.ok(!files.includes("a1") && !files.includes(handle.split(".")[2]!));

  const { provider, store } = vault.open(handle);
  assert.equal(provider, "openai");
  assert.equal(((await store.read("openai")) as OAuthCredential).access, "a1");
  assert.equal(await store.read("anthropic"), undefined);
  await store.modify("openai", async () => cred("a2"));
  assert.equal(((await vault.open(handle).store.read("openai")) as OAuthCredential).access, "a2");

  const wrongKey = handle.slice(0, -2) + (handle.endsWith("AA") ? "BB" : "AA");
  assert.throws(() => vault.open(wrongKey), (e: FlowstateError) => e.code === "unauthorized");
  assert.throws(() => vault.open("fsc1.nope"), (e: FlowstateError) => e.code === "unauthorized");
  vault.remove(handle);
  assert.throws(() => vault.open(handle), (e: FlowstateError) => e.code === "unauthorized");
});

const MANAGED = { provider: "deepseek", model: "deepseek-flash", credential: { kind: "managed" as const } };

test("a sign-in pays only for its own provider's models", () => {
  const vault = tmpVault();
  const handle = vault.seal("openai", cred("a1"));
  const config = { managed: MANAGED, managedAlso: [], features: { byok: true }, signIn: { vault, signIns: new SignIns(vault, () => "d") } } as unknown as ServiceConfig;
  const sel = selectionFor(config, { provider: "openai", model: "gpt-5.5" }, handle);
  assert.equal(sel.credential.kind, "signIn");
  assert.throws(() => selectionFor(config, { provider: "openrouter", model: "openai/gpt-5.5" }, handle), (e: FlowstateError) => e.code === "bad_request");
  assert.throws(() => selectionFor(config, null, handle), (e: FlowstateError) => e.code === "bad_request");
  assert.throws(() => selectionFor({ ...config, signIn: null }, { provider: "openai", model: "gpt-5.5" }, handle), (e: FlowstateError) => e.code === "unavailable");
  // An API key is still BYOK.
  assert.equal(selectionFor(config, { provider: "openai", model: "gpt-5.5" }, "sk-test").credential.kind, "byok");
});

// A provider whose sign-in shows a page, asks one question and returns a credential.
function fakeCollection(store: CredentialStore) {
  const models = createModels({ credentials: store });
  models.setProvider(createProvider({
    id: "faux", name: "Faux",
    auth: {
      oauth: {
        name: "Faux (subscription)", loginLabel: "Sign in with Faux", isSubscription: true,
        async login(io) {
          io.notify({ type: "auth_url", url: "https://faux.example/authorize", instructions: "Finish in your browser." });
          const team = await io.prompt({ type: "text", message: "Team name" });
          return cred(`token-for-${team}`);
        },
        async refresh(c) { return c; },
        async toAuth(c) { return { apiKey: c.access }; },
      },
    },
    models: [],
    api: { stream: () => { throw new Error("no model calls"); }, streamSimple: () => { throw new Error("no model calls"); } } as never,
  }));
  return models;
}

const servers: { close(): void }[] = [];
after(() => servers.forEach((s) => s.close()));

test("POST /v1/auth/login streams the provider's sign-in and ends with a sealed handle", async () => {
  const vault = tmpVault();
  const logs: Record<string, unknown>[] = [];
  const config: ServiceConfig = {
    version: "test", managed: MANAGED, managedAlso: [], features: { byok: true }, keepaliveMs: 60_000,
    log: (l) => logs.push(l), backendFor: () => { throw new Error("no model calls"); },
    signIn: { vault, signIns: new SignIns(vault, () => "device", fakeCollection) },
  };
  const server = createService(config);
  await new Promise<void>((r) => server.listen(0, "127.0.0.1", r));
  servers.push({ close: () => (server.closeAllConnections(), server.close()) });
  const url = `http://127.0.0.1:${(server.address() as AddressInfo).port}`;

  const res = await fetch(`${url}/v1/auth/login`, { method: "POST", body: JSON.stringify({ protocol: "flowstate.bridge.v0", provider: "faux" }) });
  assert.equal(res.status, 200);
  const reader = res.body!.getReader();
  const seen: ServiceEvent[] = [];
  let buffer = "";
  for (;;) {
    const { value, done } = await reader.read();
    if (done) break;
    buffer += new TextDecoder().decode(value);
    let i;
    while ((i = buffer.indexOf("\n\n")) >= 0) {
      const block = buffer.slice(0, i);
      buffer = buffer.slice(i + 2);
      if (!block.startsWith("data: ")) continue;
      const e = ServiceEvent.parse(JSON.parse(block.slice(6)));
      seen.push(e);
      if (e.type === "signInPrompt") {
        const loginId = (seen[0] as Extract<ServiceEvent, { type: "signInStarted" }>).loginId;
        const wrong = await fetch(`${url}/v1/auth/answer`, { method: "POST", body: JSON.stringify({ protocol: "flowstate.bridge.v0", loginId, promptId: "nope", value: "x" }) });
        assert.equal(wrong.status, 404);
        const ok = await fetch(`${url}/v1/auth/answer`, { method: "POST", body: JSON.stringify({ protocol: "flowstate.bridge.v0", loginId, promptId: e.prompt.promptId, value: "band" }) });
        assert.equal(ok.status, 200);
      }
    }
  }
  assert.deepEqual(seen.map((e) => e.type), ["signInStarted", "signInUrl", "signInPrompt", "signedIn", "done"]);
  const signed = seen[3] as Extract<ServiceEvent, { type: "signedIn" }>;
  assert.equal(signed.provider, "faux");
  assert.equal(((await vault.open(signed.key).store.read("faux")) as OAuthCredential).access, "token-for-band");
  // The log line holds no handle.
  assert.ok(!JSON.stringify(logs).includes(signed.key.split(".")[2]!));

  const noSignIn = await fetch(`${url}/v1/auth/login`, { method: "POST", body: JSON.stringify({ protocol: "flowstate.bridge.v0", provider: "nobody" }) });
  const text = await noSignIn.text();
  assert.match(text, /"code":"bad_request"/);
});
