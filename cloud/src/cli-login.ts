// Signs in to a provider with your own subscription, for local dev and evals only:
//   npm run -w cloud login -- openai      (Sign in with ChatGPT)
// The credential goes to FLOWSTATE_PLANNER_CREDENTIALS (default ~/.config/flowstate/credentials.json, mode 0600).
// The service and the planner use it when FLOWSTATE_PLANNER_CREDENTIALS names that file. Never on a hosted service.
import { createInterface } from "node:readline/promises";
import { builtinModels } from "@earendil-works/pi-ai/providers/all";
import { credentialsFileFromEnv, DEFAULT_CREDENTIALS_FILE, FileCredentialStore } from "./credentials.ts";

const providerId = process.argv[2] ?? "";
if (!providerId) {
  console.error("usage: npm run -w cloud login -- <provider>   (e.g. openai: Sign in with ChatGPT)");
  process.exit(2);
}
const file = credentialsFileFromEnv() ?? DEFAULT_CREDENTIALS_FILE;
const models = builtinModels({ credentials: new FileCredentialStore(file) });
const provider = models.getProvider(providerId);
if (!provider?.auth.oauth) {
  console.error(`'${providerId}' has no subscription login in pi-ai. Use its API key variable instead (cloud/README.md).`);
  process.exit(2);
}

const rl = createInterface({ input: process.stdin, output: process.stderr });
try {
  await models.login(providerId, "oauth", {
    async prompt(p) {
      if (p.type === "select") {
        p.options.forEach((o, i) => console.error(`  ${i + 1}. ${o.label}${o.description ? ` (${o.description})` : ""}`));
        const n = Number(await rl.question(`${p.message} [1-${p.options.length}]: `));
        return p.options[Math.max(0, Math.min(p.options.length - 1, n - 1))]!.id;
      }
      // A manual_code prompt races the local callback server; the signal ends it when the browser wins.
      const ac = new AbortController();
      p.signal?.addEventListener("abort", () => ac.abort(), { once: true });
      return rl.question(`${p.message}${p.placeholder ? ` (${p.placeholder})` : ""}: `, { signal: ac.signal });
    },
    notify(e) {
      if (e.type === "auth_url") console.error(`\nOpen this in your browser:\n  ${e.url}\n${e.instructions ?? ""}`);
      else if (e.type === "device_code") console.error(`\nGo to ${e.verificationUri} and enter ${e.userCode}`);
      else if (e.type === "info") console.error(e.message);
    },
  });
  console.error(`\nSigned in to ${providerId}. Credential saved to ${file}.`);
  console.error(`Use it with: FLOWSTATE_PLANNER_CREDENTIALS=${file}`);
} finally {
  rl.close();
}
