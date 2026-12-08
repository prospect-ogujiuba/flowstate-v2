// The developer's subscription logins (e.g. Sign in with ChatGPT on the `openai` provider), for local
// dev and evals only, like the claude-code backend: never an end-user path. A hosted service refuses
// them (serve.ts), because every tester's request would spend the developer's subscription.
//
// The store is a JSON file outside the repo, mode 0600, named by FLOWSTATE_PLANNER_CREDENTIALS.
// Without that variable the service keeps pi-ai's in-memory store and uses only environment keys.
// `npm run -w cloud login -- <provider>` writes it.
import { chmodSync, existsSync, mkdirSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import type { Credential, CredentialInfo, CredentialStore } from "@earendil-works/pi-ai";

export const DEFAULT_CREDENTIALS_FILE = path.join(os.homedir(), ".config", "flowstate", "credentials.json");

/** The file from FLOWSTATE_PLANNER_CREDENTIALS, with a leading `~` expanded; undefined when unset. */
export function credentialsFileFromEnv(): string | undefined {
  const v = process.env.FLOWSTATE_PLANNER_CREDENTIALS?.trim();
  if (!v) return undefined;
  return v.startsWith("~") ? path.join(os.homedir(), v.slice(1)) : v;
}

/**
 * One credential per provider id in one JSON file. Writes are serialized in this process and
 * replace the file atomically. One service process at a time should use a file: OAuth refresh
 * rotates the refresh token, and two processes refreshing at once would lose one of them.
 */
export class FileCredentialStore implements CredentialStore {
  private chain: Promise<unknown> = Promise.resolve();
  constructor(readonly file: string) {}

  private load(): Record<string, Credential> {
    if (!existsSync(this.file)) return {};
    return JSON.parse(readFileSync(this.file, "utf8")) as Record<string, Credential>;
  }

  private save(all: Record<string, Credential>): void {
    mkdirSync(path.dirname(this.file), { recursive: true, mode: 0o700 });
    const tmp = `${this.file}.${process.pid}.tmp`;
    writeFileSync(tmp, JSON.stringify(all, null, 2), { mode: 0o600 });
    chmodSync(tmp, 0o600);
    renameSync(tmp, this.file);
  }

  private enqueue<T>(task: () => Promise<T>): Promise<T> {
    const next = this.chain.then(task, task);
    this.chain = next.catch(() => undefined);
    return next;
  }

  async read(providerId: string): Promise<Credential | undefined> {
    return this.load()[providerId];
  }

  async list(): Promise<readonly CredentialInfo[]> {
    return Object.entries(this.load()).map(([providerId, c]) => ({ providerId, type: c.type }));
  }

  modify(providerId: string, fn: (current: Credential | undefined) => Promise<Credential | undefined>): Promise<Credential | undefined> {
    return this.enqueue(async () => {
      const all = this.load();
      const next = await fn(all[providerId]);
      if (next === undefined) return all[providerId];
      all[providerId] = next;
      this.save(all);
      return next;
    });
  }

  delete(providerId: string): Promise<void> {
    return this.enqueue(async () => {
      const all = this.load();
      if (!(providerId in all)) return;
      delete all[providerId];
      this.save(all);
    });
  }
}
