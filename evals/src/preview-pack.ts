// A blind listening pack for the preview instrument (P1-26): each Phase 0 idea played through the old
// preview (Phase 0 triangle tones and noise drums) and the new one, the same notes, loudness-matched.
// Usage: tsx src/preview-pack.ts --name preview-r1 [--seed 1] [--results results/phase0/v2-r1]
//          [--prompts prompts/phase0.json] [--build ../build/plugin-session] [--core ../build/core]
// Needs fs-realize (npm run build:core), fs-preview-render (the plugin session build) and ffmpeg.
// The key (which option is new) goes OUTSIDE the pack, as for every pack; score with
// npm run -w evals ab:score -- --key ab/packs/<name>.key.json <sheet.csv>
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { loadPrompts, parseArgs } from "./common.ts";
import { playerHtml, SHEET_HEADER, type PlayerEntry } from "./player.ts";
import { hashSeed, mulberry32 } from "./stats.ts";

const here = path.dirname(fileURLToPath(import.meta.url));
const evalsRoot = path.join(here, "..");
const repo = path.join(evalsRoot, "..");
const args = parseArgs(process.argv.slice(2));
const name = args.flags.name;
if (!name) {
  console.error("usage: tsx src/preview-pack.ts --name <pack> [--seed n] [--results dir] [--prompts file] [--build dir] [--core dir]");
  process.exit(2);
}
const seed = args.flags.seed ?? "1";
const results = path.resolve(evalsRoot, args.flags.results ?? "results/phase0/v2-r1");
const prompts = loadPrompts(path.resolve(evalsRoot, args.flags.prompts ?? "prompts/phase0.json"));
const renderer = path.resolve(repo, args.flags.build ?? "build/plugin-session", "fs-preview-render");
const realizer = path.resolve(repo, args.flags.core ?? "build/core", "fs-realize");
for (const tool of [renderer, realizer]) if (!existsSync(tool)) throw new Error(`${tool} not found; build it first`);

const packsRoot = path.join(evalsRoot, "ab", "packs");
const packDir = path.join(packsRoot, name);
if (existsSync(packDir) && readdirSync(packDir).length && args.flags.force !== "true") throw new Error(`${packDir} exists; pass --force to overwrite`);
mkdirSync(packDir, { recursive: true });

const tmp = mkdtempSync(path.join(os.tmpdir(), "preview-pack-"));
const rand = mulberry32(hashSeed(`preview:${seed}`));
const entries: { promptId: string; folder: string; v2Option: 1 | 2 }[] = [];
const players: PlayerEntry[] = [];
const rows = [SHEET_HEADER.generators];

// Rendered to WAV by the instrument itself, then the same loudness normalization as render-pack.
const mp3 = (notes: string, legacy: boolean, out: string) => {
  const wav = path.join(tmp, `${legacy ? "old" : "new"}.wav`);
  execFileSync(renderer, ["--in", notes, "--out", wav, "--loops", "2", ...(legacy ? ["--legacy"] : [])], { stdio: "ignore" });
  execFileSync("ffmpeg", ["-v", "error", "-y", "-i", wav, "-af", "loudnorm=I=-16:TP=-1.5:LRA=11", "-ar", "44100", "-b:a", "192k", out]);
};

try {
  for (const p of prompts) {
    const coin = rand(); // drawn for every prompt so the order does not shift when one is skipped
    const score = path.join(results, `${p.id}.score.json`);
    if (!existsSync(score)) continue;
    const notes = path.join(tmp, `${p.id}.notes.json`);
    execFileSync(realizer, ["--in", score, "--out-notes", notes], { stdio: "ignore" });
    const newOption: 1 | 2 = coin < 0.5 ? 1 : 2;
    const folder = `${String(entries.length + 1).padStart(2, "0")}-${p.id}`;
    const dir = path.join(packDir, folder);
    mkdirSync(dir, { recursive: true });
    mp3(notes, newOption !== 1, path.join(dir, "option-1.mp3"));
    mp3(notes, newOption !== 2, path.join(dir, "option-2.mp3"));
    const c = p.controls;
    const fields = { tempo: `${c.tempo} BPM`, key: `${c.tonic} ${c.mode}`, style: c.style.join(", ") };
    writeFileSync(path.join(dir, "prompt.txt"), [p.prompt, "", `Tempo: ${fields.tempo}`, `Key: ${fields.key}`, `Style: ${fields.style}`, ""].join("\n"));
    entries.push({ promptId: p.id, folder, v2Option: newOption });
    players.push({ folder, promptId: p.id, prompt: p.prompt, fields, sound: "Flowstate preview instrument" });
    rows.push(`${p.id},,,,,,`);
    console.log(`${folder}`);
  }
} finally {
  rmSync(tmp, { recursive: true, force: true });
}

writeFileSync(path.join(packDir, "scoresheet.csv"), rows.join("\n") + "\n");
writeFileSync(path.join(packDir, "player.html"), playerHtml(name, players, "generators"));
writeFileSync(path.join(packDir, "README.txt"), `Flowstate preview sound listening pack: ${name}

Each numbered folder holds one idea played twice with the same notes: option-1.mp3 and option-2.mp3.
They differ only in the built-in preview sound. Open player.html, listen to both, and choose the one
you would rather hear your ideas on. "fits_prompt" means: does the sound suit the style.
Export the sheet from the player when you are done.
`);
writeFileSync(path.join(packsRoot, `${name}.key.json`), JSON.stringify({
  pack: name, kind: "generators", seed, createdAt: new Date().toISOString(), results,
  a: { label: "new preview", dir: "fs-preview-render" }, b: { label: "old preview", dir: "fs-preview-render --legacy" },
  entries, skipped: [],
}, null, 2));
console.log(`${entries.length} ideas in ${packDir}; key in ${name}.key.json`);
