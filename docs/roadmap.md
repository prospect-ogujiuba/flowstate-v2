# Roadmap

Four phases, each unlocked by a gate that producers can feel. Week ranges are estimates.

| Phase | Weeks | Gate to leave it |
| --- | --- | --- |
| 0. Salvage and spikes | 0–2 | **A:** IR plans win the blind A/B against v1, and drag-out works in 3 hosts |
| 1. Core loop | 3–8 | **B:** 5 producers install cold and commit a clip in their first session |
| 2. Depth | 9–12 | **C:** committed clips per session and 4-week retention hit target |
| 3. Public beta | 13–16 | — |

Decided (2026-09-28): **bring-your-own-key ships from day one** as a first-class provider mode alongside managed access. It's what development runs on. A release flag (`byok` in the service's feature config, mirrored in the plugin's Settings) can hide it before launch and turn it back on later without code changes.

Provider layer (decided 2026-09-28): the agent service uses **`@earendil-works/pi-ai`**, Pi's standalone multi-provider package (OpenAI, OpenRouter, Anthropic, Google and more), for both managed and BYOK access. It does not use Pi's coding agent or its runtime. That work is Phase 1.

Mac testing (decided 2026-09-28): CI builds the macOS artifacts; a trusted friend or tester runs the Logic and AU checklist until the MacBook is back.

Model backends in development: `claude-code` (headless Claude Code on the developer's own subscription; dev and evals only, never an end-user path) and `pi` (any provider through pi-ai, with a managed or BYOK key; from P1-1).

## Phase 0 issues

Status: `todo`, `doing`, `done`, `blocked`.

### P0-1 Freeze v1 — `done`
- [x] Tag v1 `v1-final` at `806d8a4` (local tag; push when publishing).
- [x] v1's live-tools security issue is documented; v1 is not being shared, so no patch.

### P0-2 Score IR v0 — `done`
- [x] `docs/ir-spec.md` and `schema/src/score.ts`, with JSON Schema generation.
- [x] Resolved realizer details folded into the spec ("Resolved details").

### P0-3 `core` realizer v0 — `done`
Done: 37 test cases / 19k assertions, determinism and properties tested, warning-free; CI green on Linux, macOS and Windows (MSVC).

Acceptance: all roles and tokens in the spec realized. Deterministic. Properties tested (clip length, range, monophony). Voice-led chords. `fs-realize` CLI emits `.mid`, notes JSON and a report. Builds warning-free on Linux; CI on macOS and Windows.

### P0-4 Planner v0 — `done` (quality tuning continues under P0-6)
- [x] Prompt + controls -> IR through Claude (`claude-opus-5`, adaptive thinking, high effort), with Zod and semantic validation plus up to two repair passes.
- [x] Smoke test: valid 4-bar dorian score on the first attempt; 63 s latency at high effort (latency is tuned in Phase 1, target under 8 s).
- Note: constrained decoding (`output_config.format`) is rejected for this schema ("compiled grammar is too large"), so the planner validates on our side instead.

### P0-5 v1 baseline and A/B tooling — `done`
Done: v1 baseline 20/20 prompts. The pack builder rewrites clips with neutral track names and channels, so options can't be told apart by metadata. The key check uses core's unjustified out-of-key count.

Acceptance: 20-prompt set within v1's supported controls. v1 output generated through v1's own compilers. Metrics script. Blind A/B pack builder and a scorer with a sign test.

### P0-6 Spike 1: blind A/B, LLM-written IR vs v1 — `done`: Gate A music half PASSED
Result (2026-09-29, owner as sole listener): v2 preferred in 20 of 20 comparisons, no ties, two-sided sign test p = 1.9e-6. Mean musicality 2.6 (v2) vs 1.1 (v1), delta +1.5; fits-prompt delta +1.6. (The neosoul-rhodes-swing row had its scores swapped on the sheet; the owner confirmed and it was corrected.)
**Caveat that shapes Phase 1:** v2 never scored above 3 out of 5. It beats v1 decisively but isn't yet good enough; quality work (prompting, IR expressiveness, realizer voicing and groove) continues alongside latency.

Round 1 (2026-09-28): 20/20 prompts planned on the `claude-code` backend, all valid on the first attempt; latency p50 about 62 s (range 41–107 s). All realized with 0 unjustified out-of-key notes. Evidence is committed in `evals/results/phase0/`: the v1 baseline, the v2 round 1 scores and realizations, the pack, the filled sheet, the key and the verdict (see its README for the re-score command).

| Mean per prompt | v1 | v2 |
| --- | --- | --- |
| chord onsets / bar | 3.8 | 12.0 |
| bass notes / bar | 1.9 | 4.3 |
| melody notes / bar | 2.0 | 3.8 |
| drum hits / bar | 5.0 | 19.2 |
| drum ghost share | 0 | 0.27 |
| bar repetition | 0.22 | 0.02 |
| chord voice movement (semitones, summed) | 2.4 | 8.9 (watch: richer voicings and more changes; listening decides) |

1. `npm run -w cloud plan -- --prompts ../evals/prompts/phase0.json --out ../evals/out/v2`
2. `npm run -w evals metrics -- out/v2` and `... out/v1`: compare.
3. Build the pack; the owner listens blind in their DAW and fills the score sheet. With one listener and 20 prompts, p < 0.05 means at least 15 v2 wins out of 20 non-tie comparisons.
4. **Gate A (music half):** v2 is preferred in ≥ 70% of non-tie comparisons, sign test p < 0.05, one listener (the owner), and zero unjustified out-of-key notes in the v2 realizations (per core's reports). If it fails: tune the prompt, IR and realizer and rerun once; if it fails again, rethink the engine before Phase 1.

### P0-7 Spike 2: WebView UI inside real hosts — `done` (Phase 0 closed 2026-09-29; the rest continues in P1-15)
Closed by the owner's decision: nothing waits on the Mac tester. Ableton (Windows) confirmed so far: it loads, the drag lands, and the WebView UI runs (WebView2). Checks 1–9 on Windows are not yet reported. Logic/macOS runs as the P1-16 hand-off, after CI has verified the Mac build.
Evidence: `docs/spikes/results.md`. Status 2026-09-29: `plugin/spike` builds in CI on the first run (macOS universal, Windows x64). The scheduler tests and a VST3 host smoke test pass on both, and `auval` passes for the AU instrument and the AU MIDI FX. The spike's artifacts have expired. The host checklists now run against the product plugin (`docs/testing-plugin.md`, section 6) in P1-15 and P1-16.

Brief: `docs/spikes/webview-host.md`. Gate A (host half): focus, space-bar pass-through, resize and drag-out of a `.mid` from the WebView work in Ableton, Logic and one of FL or Bitwig.

### P0-8 Spike 3: MIDI out and transport-locked audition — `done` (Ableton, Windows: routing, record and tempo ramp pass)
Findings carried into Phase 1: per-part drag handles and a multi-track "Drag all" (spike fixed, retest pending), and per-part MIDI output (P1-7).
Same builds as P0-7 (the instrument and MIDI FX variants).

Brief: `docs/spikes/midi-out.md`. Proves an instrument build with MIDI out and an AU MIDI FX build can play a realized clip in time with the host transport, looped, in Ableton and Logic.

### P0-9 CI on every push — `done`
Acceptance: GitHub Actions matrix (Linux, macOS, Windows) builds and tests `core` and typechecks TS on each push and PR.

**Update 2026-10-02:** the free Actions minutes for private repos ran out (macOS bills at 10x, Windows at 2x), and a Windows-only compile break in P1-17 (`core/src/catalog.cpp`, missing `<iterator>`) went unnoticed behind it. The repo is now public, so standard runners are free. CI runs only when code changes: Markdown, docs, eval results and the frozen spike don't trigger it. `npm run ci:full` runs it on demand.

## Phase 1: core loop (weeks 3–8)

**Goal:** a producer installs Flowstate, opens it on a MIDI track, describes an idea, hears it in time with their song within seconds, shapes it, and drags it in.

**Gate B:** 5 producers install cold (from the signed installer, with no help) and commit a clip to their DAW in their first session.

**Decisions (2026-09-29):**
- **Layout:** the single-screen Studio from the proposal, styled after v1 (look and feel, not v1's tab layout).
- **Signing:** planned on both platforms, an Apple Developer ID and a Windows signing identity (e.g. Azure Trusted Signing). The owner sets up the accounts; CI gets wired to them in P1-14.
- **Hosting:** decided later. Everything is built against a local agent service until the tester build is ready (weeks 7–8).
- **Backends:** dev runs on the `claude-code` backend and BYOK.

**Decisions (2026-10-02):**
- **Pi, natively and narrowly:** the service's agent loop moves onto `pi-agent-core`, capabilities take the shape of Pi extensions, and conversations are stored as Pi sessions in the service's own store (P1-18). The coding agent stays out: research on 2026-10-02 found its shell and file tools are always built, it has no sandbox, and it is 431 MB installed. `pi-agent-core` 1.0 dropped its own session layer, so the store is ours, in Pi's session format.
- **Layout:** the Studio sits inside v1's shell: v1's header (logo, nav pills, Track pill, connection meter, settings and profile), its textured background, card panels, prompt box and footer. The main area is the single-screen Studio. This replaces "look and feel, not v1's tab layout" (2026-09-29). Reference screenshots of v1: `docs/design/v1/`.

### Ordering

Two tracks run in parallel for weeks 3–5, then join.

| Weeks | Engine and service track | Plugin and UI track |
| --- | --- | --- |
| 3–4 | P1-1 providers, P1-2 latency, P1-3 quality round 2 | P1-5 bridge schema, P1-6 plugin shell, P1-8 design system |
| 5–6 | P1-4 agent service, P1-10 instant sketch | P1-7 audition and MIDI out, P1-9 Studio screen, P1-11 session and lineage |
| 7–8 | P1-18 agent loop on Pi, P1-13 hosting | P1-12 keys and settings, P1-14 installers, P1-15 CI release checks, P1-16 tester hand-off |

P1-17 (the built-in MIDI library) ran alongside both tracks; the Studio (P1-9) shows it.

### P1-1 Multi-provider layer on pi-ai — `done` (2026-10-01)
Done so far (2026-09-30):
- The `pi` backend in `cloud/src/backends.ts` works with every pi-ai provider. `backendFor({ provider, model, credential })` selects the backend per request, with a managed or BYOK credential. `planScore` takes the backend per call, and the CLI takes `--provider/--model`.
- `run.json` records the backend and stats: validity rate and latency p50/p95.
- `cloud` tests use pi-ai's faux provider to cover selection, BYOK key passing, repair turns, refusals and truncation, and a lockfile check that keeps out Pi coding-agent packages.
- Smoke runs (one prompt, `lofi-rainy-study`) were valid on the first attempt on DeepSeek `deepseek-v4-pro` (141 s) and OpenRouter `openai/gpt-5.5` (98 s). The Anthropic account had no API credit.

Eval run (2026-10-01, `evals/results/p1-1/`): the Phase 0 set is 20/20 valid on DeepSeek `deepseek-v4-pro` (p50 172 s), OpenRouter `openai/gpt-5.5` (p50 135 s) and OpenRouter `google/gemini-3.1-pro-preview` (p50 84 s). The 23 prompts stopped by OpenRouter credit were re-run after a top-up. Latency is P1-2's job.
Planner model calls go through `@earendil-works/pi-ai` (OpenAI, OpenRouter, Anthropic, Google and more). `claude-code` stays as the dev backend.
Acceptance:
- Provider, model and credential are selected per request (managed or BYOK).
- The Phase 0 prompt set plans valid scores on at least 3 providers, with results recorded per provider (validity rate, latency p50/p95, metrics).
- No Pi coding-agent packages are in the dependency tree.

**Update 2026-10-02:** `pi-agent-core` joins `pi-ai` (P1-18). The lockfile test then allows exactly those two plus `pi-telemetry`, and still rejects the coding agent, TUI, server, protocol, client, chord and the sqlite session backends.

**Update 2026-12-07:** `pi-ai` and `pi-agent-core` go from 1.0.0 to 1.8.0 with no code change. 1.8 adds `pi-schema` (JSON Schema validation, no dependencies, no shell or file access), which the lockfile test now allows.

### P1-2 Latency: from 62 s to the targets — `done` (2026-10-02: targets met on DeepSeek Flash, thinking off; per-route models and prompt caching move to P1-4)
Done so far (2026-10-01):
- Where the time goes: in the P1-1 runs a minified score is about 5.4 KB (roughly 2k tokens), but the planner averaged 11–20k output tokens. Most of the output is thinking at reasoning `high`.
- Both backends stream (`claude-code` through `stream-json`), take an abort signal and report time to first token and first answer text.
- Parts stream out of the reply as it is written (`cloud/src/part-stream.ts`): the IR puts `parts` last, so the head is parsed when the `"parts"` key arrives and each part as its closing brace lands. A part is reported (`onPart`, `firstPartMs`) once head and part pass validation; parts that can't play are recorded with the reason. This needs no prompt change. A JSON Lines reply format was tried first and dropped: Sonnet at low effort ignored it about half the time.
- `--reasoning` on the CLI. `run.json` records the reasoning level, first-token, first-text and first-part p50/p95, and the unplayable parts; `<id>.replies.txt` keeps the raw replies.
- Parts-only repair: when the head is sound, a repair turn asks only for the broken or missing parts, and they stream in too. A head that breaks the request's hard constraints (key, bars, meter) plays nothing.
- Round 1 on the full Phase 0 set (`evals/results/p1-2/`): Gemini 3.6 Flash (OpenRouter) at reasoning minimal is 20/20 valid, first text p50 0.8 s, first playable part p50 5.1 s, full plan p50 10.2 s (from 84 s for Gemini 3.1 Pro at high in P1-1). Sonnet at low effort (claude-code) is 20/20, first part 20.5 s, full 24.4 s. Symbolic metrics stay in the P1-1 range; no listening yet. DeepSeek Flash keeps thinking at any effort (70–105 s); the Anthropic API account has no credit.
- Compact motif strings (IR change, additive: the note-object form is still accepted). `"5:.75! 4:.25 b3:1 r:.5 1+:1/3"`: tokens in sequence, onsets implied. Core parses both forms identically; the spec teaches the string. On Gemini Flash minimal: motifs 384 → 98 B (median) while twice as long, head 1056 → 710 B, first part p50 5.1 → 4.4 s, full plan p50 10.4 s, 20/20 valid. On Sonnet low: motifs 597 → 101 B, first part 20.5 → 16.6 s, full 24.4 → 22.3 s, 20/20. No repair came from a motif token.
- Block fields that don't apply may be left out instead of written as null (IR change, additive). Scores shrink by a quarter to a third. **Gemini Flash minimal meets the full-plan target: p50 7.3 s**, 20/20 valid, first part p50 3.8 s; repairs 4 of 20. Sonnet low: full 20.1 s, first part 15.9 s.
- Compact harmony strings (IR change, additive), and the planner's request now says one part per lane with the lane name as its role (the model often wrote the chords lane as a pad, which cost a repair). Over three runs each on Gemini Flash minimal: 60/60 valid, first part p50 3.5 s (from 3.8 s; 18 of 60 under 3 s), full plan p50 7.8 s.
- The planner fills the context fields the session fixes (key, mode, bars, meter, tempo) from the request, so the model writes only swing and style, and a wrong key or length needs no repair. The request also states the step count per bar for the meter; without it the 6/8 gospel prompt failed 2 of 3 runs. Over three runs: **60/60 valid, first part p50 3.2 s (28 of 60 under 3 s), full plan p50 7.3 s** on Gemini Flash minimal.
- `--reasoning off` really turns thinking off (pi-ai raises a level a model lacks to the next one it has, so DeepSeek's "minimal" had been "low"). A sweep of 10 fast models from 8 vendors showed step counts failing everywhere, mostly bars written at half or double the grid's resolution. Core now reads such bars at that resolution (IR semantics; docs/ir-spec.md "Bar length"), and the validator matches core.
- **Targets met** on DeepSeek `deepseek-flash` with thinking off (two runs, `evals/results/p1-2/round7/`): 40/40 valid, first part p50 2.3 s, full plan p50 4.2 s. Gemini 3.1 Flash Lite: 39/40, 2.0 s and 3.6 s.

- Blind listening (owner, `evals/results/p1-2/pack-fast-vs-careful/`): fast (DeepSeek Flash, off) against careful (GPT-5.5, high) preferred 7 to 11 with 1 tie, p = 0.48; musicality 2.74 vs 2.89 of 5. No clear quality cost, but both score low, lowest on groove-defined styles (afrobeats, gospel, funk), which is P1-3's work.
- Rendered listening (`npm run -w evals render`, `evals/README.md`): a pack renders to loudness-matched MP3s through fixed per-genre General MIDI templates, with a `player.html` that switches options in sync and saves the score sheet. Listening no longer needs a DAW setup per prompt, and every round sounds the same.

Targets (p50 on the Phase 0 set): first sound under 100 ms (the P1-10 sketch), first AI part under 3 s, full 4-part plan under 8 s.
Levers, in order:
- Stream parts: each part is realized as it lands (done in the planner; P1-4 carries it to the plugin). **Update 2026-10-01:** parts stream out of the single JSON reply, not one JSON line per part; the line format was unreliable.
- Per-route model and effort (fast model for edits and single parts, stronger model for full plans).
- Prompt caching of the fixed system prompt.
- A more compact IR encoding if tokens dominate.
Acceptance: the targets are met on at least one production provider, measured by `evals`, with no validity regression.

### P1-3 Quality round 2 — `doing`
Phase 0 showed v2 beats v1 20/20, but it never scored above 3/5.
Done so far (2026-10-01):
- Named drum grooves in `core` (`core/src/grooves.cpp`, IR `groove` on drums blocks, docs/ir-spec.md "Grooves"): 23 idiomatic patterns for the Phase 0 styles (four_on_floor, dembow, afrobeats, boom_bap, lofi, trap, drill, neo_soul, gospel_shuffle, jazz_swing and more), each with per-lane feel (a lane can sit late, e.g. lofi's lazy snare). Lanes the model writes replace the groove's lane for that voice. The owner's P1-2 listening put the lowest scores on groove-defined styles (afrobeats, gospel, funk), with notes that the drums were what was missing.
- Voicing movement: the "8.9 vs v1's 2.4" was mostly a metric bug. Humanization staggers a chord's notes by 2–4 ticks, so the metric read each chord as single notes and counted the gaps inside a chord as movement. Grouping notes within a 64th and measuring only at chord changes: v2 moves 5.0 (about 1 semitone per voice, median; top-voice leaps of 5+ semitones in 3% of changes) against v1's 2.6, with richer harmony. The metric is fixed (`evals/README.md`); the voicer needs no change unless listening says otherwise.
- Grooves listening (`evals/results/p1-3/`): grooves 7, none 10, ties 3. The model mostly named a groove and then wrote its own kick, snare and hats, which replaced the groove's, so the grooves were barely heard. Now a groove's lanes win; block lanes only add voices it lacks.
- Bass tokens `2` `4` `6` (scale notes above the chord root) and `1` (root): every model kept writing them, which cost repairs or became rests.
- Grooves round 2: patterns checked against producer references (afrobeats changed most), and the planner's request names the grooves matching the prompt's style. 19 of 20 plans now use a groove; still 20/20 valid, first part 2.0 s, full plan 3.2 s (Flash Lite). Owner listening on blind pack `p1-3-grooves-2` (rendered): grooves preferred 14 to 3 with 3 ties (82%, p = 0.013); mean musicality 3.45 vs 3.00, fit 4.20 vs 3.40. Biggest gains on reggaeton, trap, afrobeats and gospel; small losses on lofi, neo-soul and the jazz waltz. Preference clears 70%; musicality is just short of 3.5.
- Capture feel (2026-10-27), from the owner's P1-20 listening (misses on trap, a swung jazz melody, afrobeats drums, and continuations drifting from the riff): the planner tells the model a riff's grid family and swing, repairs a new part on the wrong grid family for a kept riff, steers riff drums to the named grooves (trap's clap on beat 3), and opens continue and answer with the riff's motif. Two runs: 42/42 valid at the same latency, 0 wrong-grid parts (was 2), grooves in 21 of 29 drum parts (was 13 of 48). Owner, blind (`capture-ab1`, 10 judged): new preferred 7 to 3, musicality +0.40, fit +0.60; five of the six weak cases fixed. It lost on afrobeats drums, where core's `afrobeats` groove sounded worse than the model's own lanes: that groove needs rework against references, then listening (`evals/results/p1-20/README.md`).
- Genre library (2026-10-27), after the owner asked for typical rhythms for the harder genres, "the more comprehensive the better": 60 grooves (was 23).
  - New: several per style for afrobeats (4, the old `afrobeats` replaced), amapiano (3), afro house (2), gqom, dancehall (2), reggae one drop, reggaeton (perreo, moombahton, with `dembow`), baile funk (2), trap (triplet, rage, plugg, trap soul, with `trap`), NY drill, phonk (2), jersey club (2), UK garage (2), UK funky, jungle, bossa nova, samba, cumbia, salsa, R&B (2), g-funk and disco.
  - Researched against producer tutorials and references; sources, confidence (12 low) and notes per groove in `evals/results/p1-3-grooves/research.json`.
  - 14 hand-percussion drum voices (congas, bongos, clave, timbales, agogo, cabasa, guiro, woodblock, triangle; docs/ir-spec.md "Drum voices"), which the preview synth plays as pitched membranes and bells.
  - `GROOVES` carries each groove's tempo range and swing. The style pack names every variant for a style tag.
  - The Library ships them as the Flowstate Grooves pack (`npm run -w library grooves`, 60 drum clips, "Grooves by Flowstate.").
  - Listening pack `grooves-r1` (`npm run -w evals groove:pack`, then `render`): per groove, "sounds like its style?" and musicality, weakest-sourced first; `ab:score` lists the ones to rework.
Work:
- Prompt tuning per style.
- IR expressiveness gaps found in the r1 scores (e.g. per-bar chord rhythm variation, melodic development).
- Realizer voicing movement (8.9 semitones summed vs v1's 2.4; investigate) and groove templates per style.
Acceptance: blind A/B round 2 (new v2 vs r1 v2) is preferred at ≥ 70%, and mean musicality is ≥ 3.5.

### P1-4 Agent service — `done` (2026-10-02)
Done: `cloud/src/service.ts`, run with `npm run serve` (`cloud/README.md`).
- `POST /v1/plan` streams `header`, `partStarted`/`partDone` per part as the model writes, then `done` or `error`. Parts come from the planner's part stream, so repairs stream too. Every event is checked against `ServiceEvent` before it goes out.
- `POST /v1/edit` validates the `EditRequest`, then answers `unavailable` (skeleton). `GET /v1/health` returns `Health`.
- Provider per request: the managed default from the environment, other models only from a managed allowlist, any model with the user's key (`x-flowstate-provider-key`). `FLOWSTATE_FEATURE_BYOK=0` turns BYOK off.
- Errors carry bridge codes: the backends and planner now throw `FlowstateError` (`refused`, `truncated`, `cancelled`, `provider`, `invalid_score`, `bad_request`).
- One log line per request, with no keys, headers or prompt text; keys are redacted from error messages. SSE keepalive comments every 15 s for proxies (P1-13).
- Contract tests (`cloud/src/service.test.ts`, 16): stream order, roles, malformed requests, BYOK passing and redaction, the flag, the managed allowlist, refusal, truncation, invalid plans, cancellation and keepalive.
- Live check (2026-10-02, `claude-code` Sonnet low): a fixture request streamed header, four parts and `done`; closing the connection mid-plan logged `cancelled` and stopped the `claude` process.

Left for later issues:
- ~~The plugin's client~~ done 2026-10-02 with P1-7: `generate` sends a `PlanRequest` per variation and turns the stream into nodes, `partReady` and `generationDone` (`docs/bridge-spec.md`, "The plugin's client"). `edit`, `vary` and `addPart` still reply `unavailable`.
- ~~`keep` and `reference` answer `unavailable` until the planner plans around them (locking in P1-11 needs `keep`).~~ `keep` done with P1-11, `reference` with P1-20 (2026-10-03).
- ~~Edits (an IR patch from the model) beyond the skeleton.~~ Moved to P1-19 (2026-10-03).
- Per-route model and effort, and prompt caching (from P1-2), once the plugin sends edits and single parts.
- ~~Feature flags in `Health`, so the plugin can mirror `byok` (P1-12).~~ Done 2026-10-03: `Health.features.byok`.
- Auth tokens and rate limits: P1-13.

The `cloud/` HTTP service:
- `POST /v1/plan` (streamed SSE events: part started, part done, score done, error).
- `POST /v1/edit` (IR patch; skeleton only in Phase 1).
- Health endpoint and a request log without secrets.
- Feature flags (`byok`), and per-request provider choice from P1-1.
- From P1-2: the default production route is DeepSeek `deepseek-flash` with thinking off; per-route model and effort (edits and single parts vs full plans) and prompt caching of the fixed system prompt.
Acceptance:
- Contract tests against the bridge schema.
- Runs locally with one command.
- A cancelled request stops the provider stream.

### P1-5 Bridge schema — `done` (verified locally on Linux with GCC and Clang; macOS and Windows run in CI on the next push)
Done: `schema/src/bridge.ts` → `bridge.v0.schema.json` and `schema/cpp/include/flowstate/bridge.h` (`flowstate::bridge`). Shared fixtures round-trip in Zod and C++ with matching error paths; CI fails on stale generated files. Spec: `docs/bridge-spec.md`, checked against the proposal's UX flows (talk/tweak/touch, capture, variations, thread, audition, drag and export).

One schema (commands, events, session and score types) generates both the TS and C++ types. It covers WebView ↔ plugin and plugin ↔ service messages.
Acceptance:
- Generation runs in CI and fails on drift.
- A round-trip test in both languages.

### P1-6 Plugin shell — `done` (CI green on macOS, Windows and Linux: tests, pluginval strictness 8 on VST3 and AU, auval)
Done so far: `plugin/` with the instrument and MIDI FX variants, a JUCE-free session and bridge controller, host sync with key and tempo override, a 64-bar capture ring, and state save/restore through an immutable snapshot. Tests: session, processor (editor close and reopen, restore from another thread, junk state) and the VST3 host smoke test (two-idea project reopens intact). pluginval strictness 8 passes for every format on macOS and Windows (CI run 36635134900), and auval passes on macOS. Model commands reply `unavailable` until P1-4.
`plugin/` product target, built from the spike's proven pieces:
- Instrument and MIDI FX variants.
- Processor-owned `Session`, and a WebView host serving the bundled `ui/`.
- State save and restore of the session (IR, seeds, selection).
- Host sync: tempo, meter, bar position and loop, published to the UI; key and tempo override.
- A MIDI capture ring (last 64 bars).
Acceptance:
- pluginval strictness 8 passes on macOS and Windows in CI.
- Closing and reopening the editor loses nothing.
- The DAW project reopens with its ideas intact.

### P1-7 Audition and MIDI out — `done` (2026-10-02: Linux and local MSVC; macOS in CI on the next push)
Done, with the plugin's service client (P1-4's "Left" list):
- `generate` streams from the agent service (`plugin/src/ServiceClient.cpp`): one `PlanRequest` per variation on a per-process network pool, SSE events posted to the message thread, cancel by aborting the request. A variation's node is made when its first part lands and grows part by part; `done` replaces it with the authoritative score; a failed or cancelled variation loses its partial node. Semantics: `docs/bridge-spec.md`, "The plugin's client". The service URL is `FLOWSTATE_SERVICE_URL`, default `npm run serve`.
- The spike's scheduler (`plugin/src/session/Audition.*`), fed by `core` realizations of the current node, the audition node or a previewing catalog entry. A new clip takes over on the next bar line of the one playing, and an unchanged re-render isn't handed over, so it never cuts notes. Clips reach the audio thread through a lock-free hand-off that frees nothing there.
- The spike's preview synth on the instrument variant; MIDI out on both variants, merged with the MIDI passing through.
- Per-instance output: `setMidiOut` sends one role's part or all parts, on each part's channel or a forced one; the preview synth hears the same parts with drums kept on 10. Mute, solo and the loop range apply; free-run plays on the plugin's own clock while the host is stopped.
- Tests: the spike's sync checks ported as `flowstate_scheduler_tests` (527 checks, with bar-quantized switching, the hand-off and the filter); the generate flow in `flowstate_session_tests`; the real client against a fake SSE server in `flowstate_plugin_tests` (stream to playback, MIDI-out filter, cancel, errors, unreachable); the host smoke plays a restored idea and checks "drums only" on a forced channel. All pass on Linux and with MSVC on Windows (WebView build).
- Live (2026-10-02, `npm run serve` on `claude-code` Sonnet low): first part audible at 6.2 s, full plan at 8.6 s, the idea played in time, and a cancel mid-stream logged `cancelled` on the service. Opt-in test: `FLOWSTATE_LIVE_SERVICE_URL`.

Left: the DAW checks from the spike's list (sync at 60/120/180 BPM against a click, loop and seek, routing in Ableton and Logic) on the product build. The density knob doesn't change playback until `core` has the transform.

- The spike's scheduler, fed by `core` realizations, with bar-quantized switching between variations.
- A preview synth.
- **Per-part output choice for each instance** (all parts, or one part per instance: "send: bass only"), so one Flowstate per track works with no channel setup.
Acceptance:
- The scheduler test suite passes.
- The host smoke test covers part filtering.
- The spike's sync checks pass in CI.

### P1-8 Design system from v1 — `doing` (browser, tests and Windows done; the macOS check waits for a working product)
Done so far (2026-09-29):
- `ui/` is TypeScript with Preact and Vite. `npm run build:ui` writes a flat `ui/dist`, which the plugin bundles; CI builds it before the plugin.
- Tokens, 15 components and v1's icons (plus 10 new ones), specified in `docs/design/README.md`.
- `gallery.html` shows every component and state; in the plugin, start the DAW with `FLOWSTATE_UI_PAGE=gallery.html`.
- Side-by-side screenshots against v1: `docs/design/side-by-side-{chat,settings}.png`.
- Playwright (19 tests, Chromium locally; CI adds WebKit): axe WCAG 2.1 AA, an accessible name on every control, a Tab walk that reaches every control, component behaviour, and the plugin page against a mocked bridge.

Windows (2026-10-01): the gallery renders and is interactive in Ableton Live 12.4.6 on Windows 11, build `1b76d05-5` (`docs/host-checks.md`).
Left: the component gallery check (docs/testing-plugin.md section 6, step 14) on macOS (Logic or Ableton). Deferred by the owner (2026-10-01): Mac testers get a build once the core loop makes music, not the shell. It runs with the first P1-16 hand-off.
Port v1's visual identity to CSS tokens and components: colours, type, spacing, radii, logo and SVG icons from `docs/design/` and v1 `assets/`, and the dark compact shell. Components: buttons, knobs, toggles, inputs, lanes, cards, sheets and toasts.
Acceptance:
- A component gallery page renders in a browser and in the plugin.
- Side-by-side screenshots match v1's look.
- Accessibility: every control is labelled and keyboard-reachable.

### P1-9 Studio screen — `done` (2026-10-02: browser and Playwright; the owner's Ableton check is next)
Done (`ui/src/studio/`, replacing the placeholder):
- **v1's shell:** the header from `HeaderBar` (Studio and Library pills, the logo, a yellow pill showing what this instance sends, the connection meter, settings and account), the textured background, card panels, and `FooterBar`'s footer. The footer's meter shows the loop position, because the bridge carries no audio level.
- **Studio:**
  - The context strip, with host values locked and an override sheet.
  - A toolbar: undo and redo (also Ctrl/Cmd+Z), play while the host is stopped, tweak, drag all, split drums, save as MIDI, and the thread toggle.
  - The part lanes, with mute, solo, lock, vary, re-roll, density, edit notes, remove, a drag handle and drum sublanes. Enter on a drag handle saves a file, since the keyboard can't start an OS drag.
  - Add part, and the prompt bar. Its chips change with state; variations run 1–4; the mode switches between a new idea and an edit; capture opens its own sheet.
  - The thread drawer: docked from 960 px wide, an overlay below that. Cards play, restore, branch and drag.
  - The settings sheet (provider and model, BYOK key behind the flag, preview synth, MIDI out, usage, build ID) and the library browser (P1-17: search, source, part and fit filters, preview, use and drag, with the credit on every clip).
- **Empty state:** v1's Home cards become the starters: start from a vibe, use what I just played, surprise me, the library, settings.
- **Bridge (additive, stays v0):** `Session.unavailable` lists what this build can't run, each with its reason. The plugin fills it from the same table it answers `unavailable` from (`Controller::featureGaps`). The Studio dims those controls, keeps them focusable, and shows the reason as their description, tooltip and, when pressed, a toast. Nothing is sent. Today: edit, vary, add part, re-roll, tweak, note edits, capture, lock (the planner rejects `keep`), density (no playback effect yet) and the API key.
- **Design system:** `Button`, `Knob` and `SuggestionChip` take `unavailable`. The lane has mute and solo, matching `PartState`, instead of play and solo. New tokens: `--panel`, `--card` and `--roll-bar` (v1's yellow bar lines). New icons: `menu`, `undo` and `redo`.
- **Mock plugin** (`ui/src/host/mock.ts`): the Studio runs in a browser (`npm run -w ui dev`) and in the tests.
- **Tests:** `ui/tests/studio.spec.ts`, 36 Playwright tests (55 with the gallery's), in Chromium.
  - Every proposal flow: first run, describe → hear (with cancel and variations), iterate (cards, restore, undo and redo, lock + re-roll), capture → continue, and commit (part, all-parts and split-drum drags, Enter to save, MIDI out).
  - Talk, tweak and touch.
  - Every unavailable control: it says why and sends nothing.
  - The context override, settings and BYOK flag, the library, and failures and notices.
  - At 720×480, 900×650 and 1440×900: no page scroll, axe WCAG 2.1 AA, a name on every control and a Tab walk. Space goes to the DAW and never presses a control.
  - One test drives the real interop path, with JUCE's module stubbed.
- **Plugin test:** every command the build answers `unavailable` is in the session, with the same reason.

Left:
- The owner's check in Ableton on Windows (`docs/testing-plugin.md`, section 6).
- The note editor for touch: `editNotes` needs core first, and the Studio shows it as not built.
- A mini roll on cards for nodes that aren't current, because the session only carries the current node's clip.
- Rating buttons (`rateNode`), the loop-range picker (`Audition.loop`), and sublane mute, which has no bridge command.

Inside v1's shell (decision 2026-10-02; screenshots in `docs/design/v1/`, v1's layout code in `../flowstate/Source/ui/`: `HeaderBar`, `FooterBar`, `MainContentArea`, `MidiSequencerPreview`):
- v1's header: logo, nav pills (e.g. Home, Studio, Library), the Track pill, connection meter, settings and profile. Textured background, card panels, footer.
- Pieces of v1 that map onto the Studio: Compose's lanes become the part lanes (all visible at once, not one tab per lane); Context's key, scale, tempo, meter and bars become the context strip; Chat's prompt box becomes the prompt bar; the Chats drawer becomes the thread drawer; the prompt library becomes the suggestion chips; Settings and AI Connection become the settings sheet. Home's action cards can be the empty state.
- Leave out what v1 retired or never built (Create panels, the old account login).

Studio contents:
- Context strip (key, mode, tempo, meter, bars; host values locked, with override).
- Part lanes (mini piano roll, play/solo, lock, vary, re-roll, density, per-part drag handle).
- Prompt bar with suggestion chips.
- Thread drawer (result cards: play, restore, branch, drag).
- Settings sheet (provider and model, BYOK key, MIDI out, usage).
Acceptance:
- Playwright tests against a mocked bridge cover every flow in the proposal's UX section.
- It works at 720×480 and at larger sizes.
- The space bar still reaches the DAW.

### P1-10 Instant sketch — `done` (2026-10-02; Linux)
Done:
- **`core`** (`flowstate/sketch.h`, `sketchJson`): ordinary score IR from the context alone.
  - Harmony: a looping four-chord progression per mode (pentatonic and blues borrow their parent's chords; blues plays I7 IV7 I7 V7), one chord a bar, or two in clips under 4 bars. Seventh chords for jazz, soul, lofi, R&B, gospel and house tags, or by seed. Spelled with flats in flat keys through the analyzer's chord namer.
  - Parts: chord rhythms (held, on the beat, pushed, off-beat stabs) with style-fit voicings; bass patterns (root and fifth with an approach, on the beat, octave pump, syncopated); a two-bar melody rhythm the realizer turns into a stepwise line; pad, arp and counter when asked.
  - Drums: the named groove matching a style tag in the meter, else one that fits the meter (by tempo in 4/4), else written lanes. Fills in clips of 4 bars or more, and two sections that lift from 8 bars.
  - The seed picks among the templates.
- **Tests** (`test_sketch.cpp`):
  - Every mode × 7 meters × 5 lengths × 3 seeds (1,260 sketches) realizes with no warnings, every part sounding, and no out-of-key notes outside the blues.
  - 8 bars × 4 parts, sketch plus realization: median 3 ms (target 100 ms).
  - 16 seeds give at least 14 distinct realizations (asserted) and at least 4 progressions, and the same seed gives the same score.
  - Grooves follow style and meter, and the requested roles are written.
- **Plugin** (`Controller::makeSketch`): `generate` makes and plays a `sketch` node first, holding every requested role no locked part plays (style hints from the idea's tags and the prompt).
  - Streamed variations fill missing roles from it, the first to land takes its place, and `done` drops its parts.
  - It stays, hidden, until the request ends. Once a variation succeeds, it goes.
  - After a failure or cancel it stays, so there is still an idea to play (offline too). Playback goes back to it if a variation had replaced it. It goes after a text-only answer.
  - Semantics: `docs/bridge-spec.md`, "The plugin's client".
- **Studio:** says when the idea playing is the sketch, and the thread shows a sketch only while it's current. The mock does the same, and Playwright covers sketch then AI, and a cancel keeping the sketch.

Left: blind listening of sketches. They're placeholders that play for seconds, but they're the first sound a new user hears.

`core` makes a rule-based sketch from the context strip alone, in under 100 ms, so every Generate makes sound immediately. AI parts replace sketch parts as they stream in (P1-2).
Acceptance: under 100 ms for 8 bars × 4 parts; varied across seeds.

### P1-11 Session and lineage — `done` (2026-10-02; Linux)
Done. Most of the lineage came with P1-6 and P1-7: nodes per result, select (restore and A/B), undo along the parent chain, redo, part states, and save and restore. P1-11 added:
- **Bounds** (`Session::prune`):
  - At most 200 nodes, 640 KB of scores and 400 thread items. The oldest nodes go first.
  - Kept: the current node and its last 50 ancestors, the redo path, the auditioned node, and the nodes a running request started from or streams into (the controller pins them).
  - Children of a removed node move up to its parent, so undo skips it. Thread items keep their text.
  - Semantics: `docs/bridge-spec.md`, `SavedSession`.
- **Restore repairs:** an oversized saved state is trimmed, and dangling thread or audition references are cleared, each with a warning. New ids continue after the highest restored one, so a removed id is never reused.
- **Tests** (`flowstate_session_tests`):
  - 50 generations streamed through the controller. Each is a node under the last, and A/B, 49 undos and 49 redos walk them. A lock is kept.
  - The saved state of those 50 is under 1 MB and reopens with an identical view; generating continues with fresh ids.
  - 260 nodes stay within the bounds while keeping the protected nodes, and undo still walks to the root.
  - A streaming node and its parent survive 260 other ideas.
  - An oversized, dangling saved state is trimmed and repaired.
  - Editor close and reopen, and the project reopening, stay covered by the processor and host smoke tests (P1-6).
- **Lock in generation** ("keep the chords, new melody"): the service plans around `PlanRequest.keep` (`cloud/src/planner.ts`, `keptDraft` and `imposeKeep`).
  - The kept head and parts stay verbatim, and the model writes only the roles no kept part plays, as a parts-only reply. That reply streams, and repairs work as for any parts-only repair.
  - Kept parts stream first, so the idea plays at once. A part the model writes for a kept role is dropped and never streamed.
  - A `keep` that doesn't fit, or every role locked, answers 400 before streaming.
  - Lock left `Session.unavailable`.
  - Tests: three in the planner and two in the service; Playwright: lock, then generate keeps the chords.
  - Not yet: a live run and blind listening of planning around kept parts.

Left, for other issues:
- **Re-roll:** the seed only moves humanize timing, velocity and random arps. A per-part seed would re-roll almost inaudibly, so re-roll needs the realizer to make seeded choices (voicing, rhythm variants), which evals decide (P1-3). `regenerate` nodes come with it.

- Every result is a lineage node: initial, regenerate, vary or edit.
- Undo and redo, A/B between nodes, lock parts.
- Stored in plugin state, bounded in size.
Acceptance: survives editor close, project save and reopen, and 50 generations in one session.

Note (2026-10-02): the plugin stays the authority for the lineage. The service's Pi sessions (P1-18) are per-idea conversation threads the service reads for context, keyed by the plugin's ids; they never replace this.

### P1-12 Keys and settings — `done` (2026-10-03: CI green on Linux, macOS and Windows, including the OS keychain round trip)
BYOK keys are stored in the OS keychain (macOS Keychain, Windows Credential Manager) and never in DAW state or logs. Behind the `byok` release flag.
Acceptance:
- A test proves no key is in saved plugin state.
- The flag hides the BYOK UI with no code change.

Done (semantics in `docs/bridge-spec.md`, "Keys"):
- `KeyStore` (`plugin/src/session/KeyStore.h`) with the macOS Keychain and Windows Credential Manager behind it (`plugin/src/OsKeyStore_*.cpp`). `setApiKey` stores or deletes a key per provider; `Session.unavailable` lists `apiKey` only on a build without a keychain (Linux).
- The service reports its release flags in `Health.features` (additive, the bridge stays v0). The plugin asks on each `hello` and mirrors `byok` into `Settings.byokEnabled`; `FLOWSTATE_FEATURE_BYOK=0` on the service hides the key field and stops keys being stored or sent.
- With `byok` on, each plan and edit reads the session provider's key from the keychain and sends it in `x-flowstate-provider-key`, only to https or loopback.
- Tests: the controller with a fake keychain (flag, store, remove, per-request key, validation, nothing echoed); the processor against a fake service (health, the header, no key in `getStateInformation`, no key to plain http); a real-keychain round trip under a test service name on macOS and Windows; the Studio's settings against the mock.

Left:
- The tester token stays in `service.json` (the installers write it); moving it into the keychain needs installer work (P1-14/P1-16).
- Owner check in a DAW: save a key, generate on that provider, reopen the project (docs/testing-plugin.md).

### P1-13 Hosting the agent service — `doing` (built 2026-10-02; waits on the owner's server and the first deploy)
Done so far (2026-10-02):
- **Access** (`cloud/src/access.ts`): per-tester tokens in `Authorization: Bearer`, on `/v1/plan` and `/v1/edit`; `/v1/health` stays open.
  - The server keeps only SHA-256 hashes, in a tokens file. `npm run -w cloud token -- <tester>` mints one.
  - Per-tester limits: 4 streams at once and 120 requests an hour, by default.
  - New bridge error codes `unauthorized` (401) and `rate_limited` (429, with `Retry-After`).
  - The tester's name goes in the log line; the token never does.
  - `serve` refuses a non-loopback host without tokens.
- **Plugin:** the URL and token come from `FLOWSTATE_SERVICE_URL`/`FLOWSTATE_SERVICE_TOKEN`, else the user's `service.json` (`docs/bridge-spec.md`), else the local service.
  - The token is sent only over https or to loopback.
  - The installers install a `service.json` (`pack:testers --service --tester`, `install.ps1 -Service -Token`).
- **Image and server:** `deploy/`: the image (with `fs-analyze`), a devarch-shaped Compose file with Caddy for TLS, and `deploy.sh`, which rolls back if the new build isn't healthy. `deploy/README.md` is the runbook.
- **CI:** `.github/workflows/service.yml` builds and smoke-tests the image on every change. `npm run deploy:service` is the one command: it pushes to GHCR, deploys over SSH and checks that the public health endpoint reports the new build ID.

- **Usage per tester (2026-12-08):** the service writes each plan and edit to a ledger (`cloud/src/ledger.ts`, `FLOWSTATE_SERVICE_LEDGER`): tester, route, provider and model, who paid (Flowstate's keys, the tester's subscription or key), outcome, time, tokens and list-price cost. Tokens are counted per model reply, so failed and cancelled requests count. No prompts, keys or scores. `npm run -w cloud usage` reports it per tester (`--since`, `--tester`, `--json`). The image keeps the ledger and the sign-in vault in a `flowstate_data` volume (before this, the read-only container had nowhere to write the vault, so sign-in would have failed on the server). The image smoke test checks both.

Left: the owner's server setup and CI secrets (`deploy/README.md`), the first deploy, and a tester build talking to it. The P1-18 session store comes with P1-18 step 4.
Decided (2026-12-08): Windows first. The macOS check (and a hosted Mac for it) waits.
Plan (2026-10-01): a Hetzner server running the service in Podman, set up with the owner's devarch setup. The service is light and I/O-bound: it holds each streamed plan open for 1–2 minutes while the model writes, with no GPU or database. Caddy can terminate TLS. If a proxy with an idle timeout (e.g. Cloudflare's, about 100 s) sits in front, P1-4's stream needs keepalive events.
Deploy `cloud/` so testers' plugins can reach it (TLS, a per-tester token, basic rate limits). With P1-18: the session store (SQLite or Postgres) per tester, with one writer per session (Pi's format has no locking of its own).
Acceptance: the tester build talks to the hosted service; a deploy is one command from CI.

### P1-18 Agent loop on Pi — `doing` (decided 2026-10-02; steps 1–3 done 2026-10-02)
Done so far (2026-10-02):
- **Step 1:** `@earendil-works/pi-ai` ^1.0.0 and `@earendil-works/pi-agent-core` ^1.0.0. The lockfile test allows exactly those two plus `pi-telemetry`.
- **Step 2, agent loop:** the `pi` backend runs each plan on an `Agent` (`converse` in `cloud/src/backends.ts`).
  - The planner's check runs as `finishTurn`. It ends the run or queues the repair request with `followUp`, so a plan and its repairs are one Pi transcript.
  - The score is still streamed JSON text, so parts stream as before, repairs included.
  - The prompt, its sections and the tools sit in the leading system message.
  - `maxTokens` and the BYOK key go in through `streamFn`, because `Agent` doesn't forward them.
  - Refusals, truncation, provider errors and cancellation keep their bridge codes. `claude-code` is driven one reply at a time behind the same `Backend`, with no tools.
- **Step 3, capabilities:** `cloud/src/capabilities/`, a subset of Pi's `ExtensionAPI`: `registerTool(ToolDefinition)` and `on("before_agent_start" | "tool_call")`, with handlers taking `(event, ctx)`. There is no `exec`, and everything is imported statically in `registry.ts`. The first three:
  - style packs: the groove hint, moved from the request into a `style_pack` section after the IR spec
  - `library_examples`: a read-only tool over `library/catalog`
  - `analyze_clip`: core's `fs-analyze` on a library clip named by catalog id. `cloud/src/analyzer.ts` resolves the file and runs the binary without a shell.
- **Tool guards:** tools are offered only when a request asks (`--tools`), and a request may make at most 4 calls.
- **Tests:** `capabilities.test.ts` checks:
  - capability modules import no Node built-ins and have no `process`, `require`, dynamic `import`, `eval` or `fetch`
  - registering a tool outside `ALLOWED_TOOLS` throws, and `beforeToolCall` refuses calls outside it
  - a made-up `bash` call from the model is refused, and a path never reaches `fs-analyze`
  - a real `fs-analyze` run works
- **P1-4 contract tests:** all pass unchanged.
- **Eval** (`evals/results/p1-18/`), DeepSeek Flash, thinking off:
  - The agent loop is 78/80 valid, full plan p50 3.5 s, first part 2.3 s.
  - Same-day HEAD is 78/80, 3.8 s and 2.3 s. Round 7 was 40/40, 4.2 s and 2.3 s.
  - The invalid plans on both code paths are step-count bars after three attempts.
- **Eval**, Flash Lite: 40/40, 3.1 s and 1.9 s.
- **Eval**, with tools: DeepSeek calls `library_examples` on every plan (+2.4 s); Flash Lite never calls it.

Left: steps 4 and 5. Whether library examples help the music is a blind pack, and the service doesn't offer tools on `/v1/plan` yet.

Build the service natively on Pi without its coding agent. Research (2026-10-02, source read for pi-ai, pi-agent-core, pi-coding-agent, pi-server, chord, pi-protocol and the sqlite backends): extensions and real sessions exist only in `pi-coding-agent`, which always builds read, bash, edit and write tools and has no sandbox; `pi-agent-core` 1.0 is the loop, tools, hooks and events, and removed 0.99's session layer; pi-server and pi-protocol are experimental local transports that don't fit the plugin's HTTPS and SSE.
Steps:
1. Bump `@earendil-works/pi-ai` to `^1.0.0` (`^0.99.2` doesn't admit 1.0; no type changes between them).
2. Run the `pi` backend's turns through a `pi-agent-core` `Agent`. Validation and repair become a `finishTurn` that continues with the errors as a follow-up; the transcript becomes Pi `AgentMessage`s. The score stays streamed JSON text, not tool-call arguments, so part streaming (P1-2) keeps working. `claude-code` stays behind `Backend`.
3. `cloud/src/capabilities/`: an extension registry in the shape of Pi's `ExtensionAPI` (`registerTool`, `on(event)`, prompt sections), with static imports only: nothing loaded from disk or npm at runtime. First capabilities: style packs as prompt sections, library examples as a read-only tool over `library/catalog`, and MIDI analysis through `core`'s `fs-analyze`. Every tool call is checked against the allowlist in `beforeToolCall`; no shell, filesystem or MCP tool exists in the process.
4. ~~Threads per (tester, project, idea), stored as Pi session-format entries in the service's store.~~ **Update 2026-10-03:** the history comes from the lineage instead. The plugin sends the path to the current node with each edit (`EditRequest.history`), and the service gives it to the Pi agent as earlier turns, so the service stays stateless (P1-19). Flowstate's flow is short and branchy, and the plugin owns the tree, so a server-side session store would only be a second copy to keep in sync. pi-coding-agent's `SessionManager` was reviewed for this on 2026-10-03: its tools can be switched off (`noTools`, an allowlist), but are still constructed. Revisit it if the agent ever runs on the user's machine (computer use).
5. Revisit the coding agent only if it gains a public way to leave out its built-in tools, and then only in an isolated process.
Acceptance:
- Every P1-4 contract test still passes, and an eval run on the Phase 0 set shows no validity or latency regression against `evals/results/p1-2/round7`.
- The lockfile test allows only `pi-ai`, `pi-agent-core` and `pi-telemetry` from Pi.
- A test proves a capability can't reach the shell or filesystem, and a tool outside the allowlist is refused.

### P1-19 Edits, variations and added parts — `doing` (service and plugin done 2026-10-03; owner listening left)
The plugin's `edit`, `vary` and `addPart` go to the model as an `EditRequest` (`docs/bridge-spec.md`). The model returns a patch to the current node's score, and the service applies it and enforces the locks.
Done (2026-10-03):
- **Bridge:** `EditRequest.kind` (`edit`, `vary`, `addPart`) and `role` (for `addPart`), with fixtures; the edit stream is documented in the spec.
- **Service** (`cloud/src/editor.ts`, `POST /v1/edit`): it runs on the planner's conversation loop and the P1-18 agent.
  - The patch carries a message, title, harmony, motifs, removals and parts. Parts come last, so the changed ones stream as they land.
  - Locks: only `partIds` change. Harmony changes only when no locked part plays from it, and a motif a locked part plays never changes.
  - A reply that breaks the rules gets a repair request with the problems. A question gets a text answer.
  - Tests: `editor.test.ts` (9) and three service contract tests, which replace the skeleton test.
- **History** (2026-10-03): `EditRequest.history` gives each edit the lineage path as earlier turns of the conversation: prompt, note and changed parts per step, the last 8 steps.
  - On 12 ambiguous two-step follow-ups ("too much, pull it back", "now the same to the chords"), the model changed only the intended part in 36/46 with history and 12/45 without (`evals/results/edits-followups/`).
  - The steps' changed parts are what fixed misread scope ("keep only the last one").
- **Eval:** `evals/prompts/edits-phase1.json`, 20 cases across the Phase 0 styles: 10 edits (some with locked parts), 5 variations, 4 added parts and 1 question. Run with `npm run -w cloud edit` (results in `evals/results/edits/`).
  - DeepSeek Flash, thinking off, two runs: 39/40 valid, and every valid edit changed the part it should have. Full edit p50 3.3–3.5 s; 30 of 40 needed no repair.
  - Gemini 3.1 Flash Lite: 20/20, p50 2.3 s, 19 with no repair.
  - The repairs are the same IR slips plans make: step counts per bar, and pitch tokens where the IR has none. Two are new to edits, both for P1-3: "darker chords" makes models write flats (`b3`) in bass rhythms in all three runs, and new counter and arp parts put scale degrees in rhythm strings.

- **Plugin** (2026-10-03, `Controller::startEdit`, `ServiceClient::startEdit`): `edit`, `vary` and `addPart` send one `EditRequest` for the current node, and left `Session.unavailable`.
  - `partIds` leaves out locked parts. Vary of a locked part, an edit of only locked parts, or with no idea yet is refused before anything is sent.
  - `history` is the lineage path, with each node's `partIds` as `changed`.
  - Streamed parts replace the current node's part with the same id, or join it. `done` is authoritative, so removals show there.
  - The node (kind `edit`, or `vary`; `addPart` makes an `edit`) keeps its parent's seed, so unchanged parts sound the same. It records what it changed: streamed ids plus removed ones.
  - A question makes no node, only the thread item.
  - Studio and mock: edit mode, the edit chips, vary and add part are live.
  - Tests: two session tests (request, merge, removal, changed and history; vary, add part, refusals, questions), and Playwright.
- Fixed with it: a plan's final score no longer gets the instant sketch's parts filled in for a role the plan left out on purpose.

Left:
- Blind listening of the edits: does the result do what was asked, and stay musical?
- A live run through the plugin against `npm run serve`.

Acceptance:
- Edit, vary and add-part run from the Studio and make lineage nodes; a locked part never changes.
- The edit set is ≥ 95% valid with every valid edit changing the asked-for part, at p50 under 5 s on the production route.
- Owner listening: edits do what was asked in at least 4 of 5 cases.

### P1-20 Use what I just played — `doing` (built 2026-10-03; capture set 42/42 valid 2026-10-04; owner listening passed 2026-10-27, 17/21; a DAW run left)
Proposal flow 4: play a riff into the host, then "Use what I just played" and choose continue, harmonize, add bass, add drums or answer. The capture ring (P1-6), the Studio's capture sheet (P1-9) and the bridge fields (`Generate.capture`, `PlanRequest.reference`) exist; this joins them up.
Plan:
- `core`: the analyzer takes notes directly (not only SMF bytes), and can write the clip's part as the played notes (literal), so a kept riff plays exactly as performed, feel included. Lane, key, grid and harmony still come from the analysis.
- Plugin: `generate` with `capture` turns the last N captured bars into notes (lined up with the host's bars when it was playing), analyzes them in `core`, and sends `PlanRequest.reference`. A reliably detected key sets the plan's key unless the user overrode it; harmonize, add bass and add drums plan at the riff's length.
- Planner: continue and answer write a new idea from the riff. Harmonize, add bass and add drums keep the riff verbatim and write only the new lane: against the riff's own harmony when it has one (chords, bass), else with a harmony the model writes.
- The instant sketch plays the riff with sketched parts at once.

Done so far (2026-10-03; semantics in `docs/bridge-spec.md`, "The plugin's client" and `PlanRequest.reference`):
- `core`: `analyzeMidiData` (notes in, no SMF needed) and `AnalyzeOptions.literalPart`. Literal notes are no longer humanized (docs/ir-spec.md), with the random draws kept, so every other note realizes exactly as before.
- Plugin: `capturedNotes` (host bars or first-note alignment, held notes, orphan note-offs) and `Controller::useCapture`; `capture` left `Session.unavailable`. The sketch plays the kept riff.
- Service: `reference` on `/v1/plan`. The planner keeps the riff with its head when core read a harmony from it, else under the model's head (streamed right after the header), and writes only the new lanes; continue and answer get the riff as context.
- Tests: core (literal round trip with humanize on, played chords keep their harmony), plugin session (conversion, each intent, key override, refusals), processor (MIDI into `processBlock` → the request's reference, lined up with the host's bar), planner and service (each path, refusals), Playwright (the sheet, the plugin's reason as a toast).

- Capture set (2026-10-04, `evals/results/p1-20/`): 21 cases over 14 riffs (GodFlow's played chords and bass; melodies and beats with human timing), each the plugin's `PlanRequest` through the service's own mapping. DeepSeek Flash, thinking off, two runs: **42/42 valid**, the riff kept exactly as played and every lane written in all 42; full plan p50 2.6–3.3 s, first part p50 1.2–1.4 s; 34 of 42 with no repair. `npm run -w evals capture:build`, then `npm run -w cloud capture`.
- What the set found, fixed: the validator rejected a kept drum riff (literal notes only), so harmonize and add bass on played drums always failed (36/42 before); core ignored a given key for drums (a beat always planned in C major); and the plugin fell back to the default C major over core's best guess when it wasn't sure of the key.

- **Owner listening** (2026-10-27, `evals/results/p1-20/listening/`): the new parts fit the riff in **17 of 21 (81%), PASS**; musicality mean 3.0. Misses: both trap riffs, the swung jazz melody's harmonization (off sync), and a bass line's continuation drifting from it; afrobeat drums fit but miss the style's essentials. These go to P1-3.

Left: a live run in a DAW (docs/testing-plugin.md step 13).
- **Listening pack** (2026-10-27): `npm run -w evals capture:pack -- --results results/p1-20/deepseek-flash-1 --name capture-r1` builds `evals/ab/packs/capture-r1` (not committed): per case the riff alone and the result, not blind. `npm run -w evals render -- ab/packs/capture-r1` adds audio and `player.html`, which asks "fits the riff?" and the result's musicality. Score the saved sheet with `npm run -w evals ab:score -- --key ab/packs/capture-r1.key.json <scoresheet.csv>` (this issue's check: fits in at least 4 of 5).
Acceptance:
- Each intent runs from the Studio against the service, and the kept riff plays exactly as it was played.
- A capture with nothing played, or an intent that asks for the lane the riff already is, answers with a clear reason before anything is sent.
- A capture prompt set (one riff per lane and style) is ≥ 95% valid on the production route, at p50 under 5 s.
- Owner listening: the new parts fit the riff in at least 4 of 5 cases.

### P1-21 Local transforms and the density knob — `done` (2026-10-05: CI green on Linux, macOS and Windows; owner listening left)
The Studio's `tweak` sheet and each lane's density knob (proposal: "Tweak", a local transform on the IR, instant, no model call). Today both are listed in `Session.unavailable`.
Plan:
- `core` (`flowstate/transform.h`): IR in, IR out, deterministic. One function per op of the bridge's `TweakOp`, applied to the parts it is given; locked parts are never passed in.
  - `register` (`amount` = octaves): moves the part's range, and its literal notes, by octaves. Drums are skipped.
  - `transpose` (`amount` = semitones): moves the whole idea's key: the tonic, every chord symbol (and slash bass), and literal notes. Motifs and step tokens are relative, so they follow. The harmony is shared, so it is refused for a single part or while a pitched part is locked, with the reason.
  - `humanize` (`amount` 0..1): sets the part's humanize amount, a new optional IR field `Part.humanize`. Absent means today's amount, so every existing score realizes to the same bytes.
  - `simplify` and `intensify`: lower or raise the part's written density, a new optional IR field `Part.density` (0..1, absent = 0.5 = as written). The realizer thins or fills each step pattern (rhythms, drum lanes and named grooves, keeping their feel) and motif, by metric weight, ghosts first and downbeats last. Literal notes and fills are never changed.
  - `revoice`: moves chord and pad blocks to the next voicing family in a cycle that suits the chords. Parts without voicings are skipped.
  - A tweak that changes nothing (drums only for `register`, nothing to revoice) answers with the reason and makes no node.
- The density knob (`PartState.density`): the same realizer path, as a live option (`RealizeOptions`), offset around the part's written density. It changes what plays, drags and exports at once, and is not a lineage node.
- Plugin: `tweak` makes a `tweak` node under the current one, with its parent's seed and the changed parts in `partIds`. `partId: null` means every unlocked part; a locked `partId` is refused. `setPartState` re-renders when the density changes.
- `tweak` and `density` leave `Controller::featureGaps` and the mock (`ui/src/host/mock.ts`).
Acceptance:
- Each op has core tests: what it changes and what it leaves alone, determinism (same IR, op and seed give identical bytes), and that a score without the new fields realizes byte-identically to before.
- Density: 0.5 is as written; lower values never add notes and higher values never remove them (per part, against 0.5); 0 keeps at least the strongest onset of every bar; literal notes and fills are untouched.
- Plugin session tests: a tweak makes a `tweak` node with its parent's seed and `partIds`, skips locked parts, refuses what it should with a reason, and undo returns to the parent. The knob changes the clip and the session's saved state, and makes no node.
- Playwright: the tweak sheet and the knob are live against the mock.
- `docs/ir-spec.md` (the two Part fields) and `docs/bridge-spec.md` (tweak and density semantics) are updated; `npm run schema` regenerated; CI green on Linux, macOS and Windows.

Done (2026-10-05; semantics in `docs/ir-spec.md`, "Density", and `docs/bridge-spec.md`, "Tweaks"):
- **IR:** `Part.density` and `Part.humanize`, optional, written by the plugin (with `Part.seed` for P1-22). Every committed score (4,359 renders: the eval results, core fixtures and library catalog at three seeds each) realizes byte-identically to main.
- **`core`:** `density.cpp` thins and fills step patterns (rhythms, drum lanes, named grooves with their feel) and motifs by metric weight, used by every role realizer; `transform.{h,cpp}` is the six tweaks, IR JSON in and out, keeping every field it doesn't touch (the compact strings, unknown keys). A tweak keeps only the parts that now sound different, and says why when none do.
- **Plugin:** `Controller::tweak` (a `tweak` node with the parent's seed and the changed parts; locked parts skipped, a named locked part refused); `setPartState` re-renders the clip when the knob moves, so audition, drag and export follow it, and it is saved with the project. `tweak` and `density` left `featureGaps` and the mock.
- **Tests:** core `test_transform.cpp` (12 cases: each op, determinism, byte identity with the fields at their defaults, density monotonic at 0, 0.25, 0.75 and 1 on every fixture, literal notes kept); plugin session (a tweak node per op, locks, refusals, undo, save and restore; the knob re-renders, plays, drags and is saved, and makes no node); Playwright (the sheet and the knob are live, a locked part's refusal shows).

Left: owner listening to simplify, intensify and revoice in a DAW (the transforms are rule-based; listening decides whether the steps are the right size).

### P1-22 Real re-roll — `doing` (built 2026-10-05; owner listening left)
Today the seed only moves humanize and random arps, so a re-roll is almost inaudible (P1-11). Re-roll should give a different take on the same idea: the same chords, motifs, rhythm and groove, played differently.
Plan:
- IR: a new optional `Part.seed`. When a part has one, the realizer makes seeded choices for that part, from that seed: voicing (inversion and top note among near-optimal voice-leading paths), register placement, and small rhythm variants (anticipations, re-strikes, passing tones in the bass, ghost notes and hat or kick variations in drums, the sketch line's contour). A part without one realizes exactly as today, so saved sessions, sketches and committed eval renders don't change.
- Plugin: `reroll` gives the part a fresh seed in a `regenerate` node under the current one (the node keeps its parent's seed, `partIds` is the part). A locked part is refused. `reroll` leaves `featureGaps` and the mock.
- Evals: a blind listening pack (`npm run -w evals ab` and `render`) of the Phase 0 v2 ideas, each realized as written and re-rolled, for the owner to judge.
Acceptance:
- Deterministic: the same IR (with its part seeds) and node seed give identical bytes. A part without `seed` realizes byte-identically to before.
- Every role varies across seeds: on the Phase 0 v2 scores, 8 re-rolls of each part give at least 6 distinct realizations, with the harmony, key and range rules held (no new out-of-key notes outside chord tones, bass approaches and literal notes).
- Plugin session tests (node, seed, refusals, undo) and Playwright against the mock.
- Owner listening, not decided in review: the re-rolled take is the same idea, and not worse, in at least 4 of 5 cases.

Done (2026-10-05; semantics in `docs/ir-spec.md`, "Re-roll"):
- **`core`** (`variant.cpp`, `voiceLead`'s `variant`): a part with its own seed starts its chords from one of the four best first voicings and voice-leads with seeded freedom, may re-strike a long held chord, and gets per-bar moves (pushes, re-strikes, fifths and octaves, split bass holds, chromatic approaches, ghost notes, dropped hats); bass and arp registers shift a little; a rhythm-only line starts the other way; motif statements change one short note or swap two lengths. A part without a seed never takes that path (the 4,359 renders above are unchanged).
- **Variety** on the 20 Phase 0 v2 scores (80 parts, 8 re-rolls each, no humanize): every part gives at least 6 distinct takes (means: bass 7.9, chords 8.0, drums 7.9, melody 8.0), with no new out-of-key notes.
- **Plugin:** `Controller::reroll` gives the part a fresh 32-bit seed in a `regenerate` node with the parent's seed; locked parts are refused. `reroll` left `featureGaps` and the mock.
- **Tests:** core `test_variant.cpp` (determinism, other parts untouched, 6 of 8 distinct per part on the fixtures within range, clip and key, a bad seed ignored with a warning); plugin session (node, seed, only the part's seed changes, undo, refusals); Playwright.
- **Listening pack:** `npm run -w evals reroll:build` realizes each Phase 0 v2 idea as written and with every part re-rolled once; `npm run -w evals ab -- --kind reroll ...` builds a blind pack whose sheet asks preference, musicality and "same idea?"; `ab:score` reports this issue's check for such a pack. The pack is `evals/ab/packs/reroll-r1` (20 ideas, rendered with `player.html`, which asks "same idea?" and saves the filled sheet).
  - The pack is git-ignored. To rebuild the same pack on another machine (core is deterministic and the order is seeded): `npm install`, `npm run build:core`, `npm run -w evals soundfont`, then `npm run -w evals reroll:build`, `npm run -w evals ab -- --kind reroll --a out/reroll/rerolled --b out/reroll/written --name reroll-r1 --seed 2210` and `npm run -w evals render -- ab/packs/reroll-r1` (needs ffmpeg). Open `evals/ab/packs/reroll-r1/player.html`, never the `.key.json` beside it.
  - Score the saved sheet: `npm run -w evals ab:score -- --key ab/packs/reroll-r1.key.json <scoresheet.csv>`.

Left: the owner's listening (the acceptance above).

### P1-23 Note edits (touch) — `doing` (built 2026-10-27)
The proposal's third interaction mode: drag a note in a piano roll, stored as an override in the IR and kept across later edits. The bridge's `editNotes` and the Studio's dimmed "Edit notes" button existed since P1-5 and P1-9; this fills them in, and it was the last control dimmed in the Studio.
Done (2026-10-27; semantics in `docs/ir-spec.md`, "Touch", and `docs/bridge-spec.md`, `editNotes`):
- **IR:** an optional, plugin-written `Part.touch`: `remove` (bar, beat, pitch) and `add` (literal notes). core applies it after everything else, so density, re-roll and humanize still shape the rest of the part and the edits stay put. A removal takes the note of its pitch nearest its onset, within a 32nd; an addition plays exactly and wins its onset (in a monophonic part, any note there). A part without `touch` realizes exactly as before.
- **`core`** (`editNotesJson` in `transform.{h,cpp}`): the editor's tick-domain edit in, the IR out. Each removal must be in the clip as realized with the node's seed and the density knobs (a stale editor is refused). Removing a note an earlier edit added takes the addition back, and when nothing is left `touch` goes. Tests: `test_touch.cpp` (removal and addition on every fixture and part, other parts unchanged, out of key allowed, drum sublanes, take-back, stacking, determinism, survival across the density knob and a re-roll, monophony, refusals, an empty touch).
- **Plugin:** `Controller::editNotes` makes a `touch` node with the parent's seed and the part in `partIds`; a locked part is refused. An `edit` that rewrites a part keeps its `touch`, whatever the model sends back; a `vary` drops it. `editNotes` left `featureGaps`. Session test: node, seed, the clip, refusals, edit and vary, undo.
- **Studio** (`ui/src/components/NoteEditor.tsx`, `ui/src/studio/NoteSheet.tsx`): each lane's Edit notes opens a piano-roll sheet of the part (named drum rows for drums). Edits stay local until Apply, which sends one `editNotes` with the net difference; Cancel or Escape discards. Mouse: click to add, drag to move or resize, Delete. Keyboard: arrows move a cursor, Enter selects or adds, Shift+arrows move the note, Alt+Left/Right resize, Delete removes; Space is never handled, so it reaches the DAW. A length picker and a velocity slider. The mock applies it as a `touch` node. Playwright: add, move and delete by keyboard and mouse, the exact edit sent, the touch card and undo, Cancel, drums, the locked refusal, Space, axe.
- Not in it: undo inside the editor, multi-select, and making the clip longer.

Left: owner check in a DAW (`docs/testing-plugin.md` section 6).
Acceptance:
- A note added, moved, resized or deleted in the Studio plays and drags exactly as edited, and stays after the density knob, a re-roll and an edit of that part.
- Every other note and part realizes byte-identically; a score without `touch` realizes as before.
- The editor works by keyboard alone, and Space still reaches the DAW.

### P1-24 Sign in with any provider pi-ai supports — `doing` (built 2026-12-07; the owner's DAW check is next)
The owner asked (2026-12-07) for every way to connect that pi-ai allows: the user's own subscription, their API key, or no setup at all. Producers who don't want to set anything up keep the managed default (Flowstate accounts and credits come later). A sign-in or key pays for its own requests, so the service never pays for another person's model calls.
Done (semantics in `docs/bridge-spec.md`, "Providers and sign-in"):
- **Service:** `GET /v1/providers` lists pi-ai's providers (42 today), with each one's key and sign-in methods and its chat models. `POST /v1/auth/login` runs the provider's own pi-ai sign-in as an SSE stream, and `POST /v1/auth/answer` answers its prompts. The tokens stay in the service's vault, encrypted with a key only the plugin's handle holds (`cloud/src/signin.ts`). A request with a handle runs on a pi-ai collection that holds only that credential, and on that provider only. `FLOWSTATE_FEATURE_SIGNIN=0` turns sign-in off.
- **Plugin:** `listProviders`, `signIn`, `signInReply` and `cancelSignIn`, with `providers` and `signIn` events. The plugin opens the sign-in page in the browser and keeps the handle in the keychain in the place of a key, so requests send it like a key.
- **Studio:** Settings lists the service's providers and their models. A provider with a sign-in shows its own button ("Sign in with ChatGPT"); the progress shows the page, a device code, or a question; Cancel stops it. A key field stays next to it. When the sign-in finishes, the chosen model is used at once.
- Tests: the vault (only the handle opens it, a refresh stays under the same handle, nothing readable on disk), a sign-in only for its own provider, the stream and answer routes with a fake pi-ai provider, the controller's relay, and the Studio by keyboard against the mock.
- Seen working on the real service: the provider list and the ChatGPT sign-in up to the browser page.
- Owner in Ableton (2026-12-07, Windows, local build): signed in with OpenAI Codex (ChatGPT Plus/Pro) and generated on `gpt-5.6-luna`: 4 plans and 4 edits, no errors, first part 4–7 s, full plan 10–22 s.
- Fixes from that session: once signed in, Settings shows Sign out only (no second sign-in button or key field); the footer shows the bar in the idea ("Bar 3 of 4"), not the host's song bar; the connection meter follows the service's health (`Settings.service`, checked every 15 s while the Studio is open); the instant sketch takes the idea's part ids by lane, so muted parts stay muted while it plays.

Left: the owner signs in with a real subscription in Ableton and generates with it; the macOS keychain check; which subscription sign-ins to offer to testers (each provider's terms; a flag per provider if needed).
Acceptance:
- In a DAW, a user signs in with a subscription, generates, reopens the project, and generates again without signing in again.
- No token or handle is in saved state, logs or the repo. Signing out removes the handle.

### P1-25 Fills that fit, not one snare roll everywhere — `doing` (built 2026-12-08; owner listening left)
The owner heard the same snare roll in almost every idea. The causes: the `snare_roll` fill had one fixed shape; the planner prompt asked for "fills at phrase ends", so the model put a fill in most blocks, and two thirds of those were `snare_roll` (1749 of 2662 fills in `evals/results`); a 4-bar idea loops, so its fill played every 4 bars; and the instant sketch added a roll to a third of its ideas.
Done (2026-12-08):
- **`core`** (`realize_drums.cpp`): a `snare_roll` has one of five seeded shapes (a build that doubles on the last beat, a short last-beat roll, accents in threes, snare into toms, a broken pickup), from the realization seed, the part and the bar. Same IR and seed give the same bytes. Test: 40 seeds give 4 or more shapes, each repeatable. The golden example checksum changed (its roll has a new shape).
- **Prompt** (`cloud/src/planner.ts`, `docs/ir-spec.md` "Fills"): a fill marks a section change; an idea of 4 bars or less has none unless the user asks; the fill is chosen for the style.
- **Sketch:** a fill half the time (was two thirds).
- Measured on the 20 phase0 prompts, DeepSeek Flash, reasoning off: ideas with a snare roll 15 to 1; fills in 4-bar loops 9 to 1; valid plans 18/20 to 20/20.

Left: owner listening in the DAW.
Acceptance:
- No snare roll that repeats every loop in a 4-bar idea unless asked for.
- Two ideas with a `snare_roll` usually sound different.

### P1-26 Preview sounds testers can judge ideas by — `doing` (added 2026-12-09; blocks P1-16; synthesized parts first, decided 2026-12-09, samples after)
The preview synth is still the Phase 0 placeholder (`plugin/src/PreviewSynth.h`). All pitched parts play the same triangle wave, and the drums are sine sweeps and noise. Testers judge the idea by this sound.
- One sound per role. The synth knows the role on each channel (the session knows each part's role and channel).
- Sources need a licence that lets us ship them in a closed-source plugin: CC0, public domain, MIT, BSD, or CC-BY with a credit line. No GPL or LGPL code, no ShareAlike, no NC, and no "royalty-free for production" packs.
- Research (2026-12-09):
  - Engine: sfizz (BSD-2, SFZ, real-time safe, streams from disk; keep libsndfile off). The alternative is TinySoundFont (MIT), which loads from memory.
  - Synthesize the 808, the trap kit, the log drum, bass, pad, arp and lead with JUCE `dsp` plus DaisySP core (MIT). Do not use DaisySP-LGPL.
  - Samples: VCSL hand percussion and acoustic kit (CC0), Greg Sullivan Wurlitzer and electric pianos (CC-BY 3.0), Splendid Grand (public domain; check its licence file before shipping it).
  - Avoid: Surge, Dexed and Vital (GPL), jRhodes3d (NC), LivingRoom Upright (SA), and free 808 or log-drum packs.
- Credits go in the About and Settings screens and the tester README, with sfizz's notices if it ships.

Acceptance: blind listening by the owner, old preview against new, on the Phase 0 prompts: the new one is preferred in at least 4 of 5. The audio thread stays allocation-free (the processor tests). The install grows by less than 150 MB.

Done so far (2026-12-09, synthesized sounds, no samples yet):
- `plugin/src/preview/PreviewEngine.{h,cpp}` (JUCE-free) replaces `juce::Synthesiser` and the Phase 0 voices. Each role has its own sound:
  - bass: a sub sine under a filtered saw
  - chords: a two-pair FM electric piano
  - pad: three detuned saws in stereo
  - arp: a pluck
  - melody: a saw and square lead with delayed vibrato
  - counter: a mellow square
  - drums: an 808/909-style kit with hand percussion for every GM note that core writes; the open hat is choked by the closed hat.
  - A small room reverb on a send, and master saturation with headroom. The levels are balanced per role by measurement: a full idea is about −16 to −19 dBFS RMS, the lead and chords are within 3 dB of each other, and the pad, arp and counter sit about 4 dB behind.
- `RenderedClip.channelRoles` carries each part's role. The scheduler announces the roles when a clip starts playing, so the sound changes on the sample where the new clip takes over.
- Tests: `plugin/tests/preview_test.cpp` checks that every role and drum note is audible, below full scale, and ends; that the same events give the same samples; the hat choke; the mono fold; and the role hand-off.
- Listening: `npm run -w evals preview:pack -- --name preview-r1` renders the 20 Phase 0 ideas through the old and new preview (`fs-preview-render`, `--legacy` for the old one) into a blind pack. Score it with `ab:score`.

- Owner verdict (2026-12-09, preview-r1): the new sounds are easy to identify, so the A/B pack is not blind; the owner judged each part instead. Drums are decent. Bass and pad are solid. Keys and the synth leads are "harsh, close". Fix: the arp, melody and counter filters are now 24 dB/oct and follow the pitch; the keys have a lower FM index, a softer tine at high pitches, and a low-pass. The energy above 2.5 kHz (relative to the full stem) fell: melody from −17 to −26 dB, arp from −24 to −31 dB, counter from −27 to −38 dB, and keys from −36 to −48 dB. Windows build `win-preview-2`.

Left: the owner's DAW check of `win-preview-2` (keys and synths), the processor checks, then samples (VCSL percussion, Wurlitzer) if the synthesized keys or percussion lose.

### P1-27 Timing that locks between parts — `doing` (added 2026-12-09)
The owner hears melodic notes "off here and there".
- Found (2026-12-09): swing used each part's own grid. With 16th-grid drums and an 8th-grid melody, the melody's "and" was late by twice the hats' swing, about 45 ms at swing 0.15 and 100 BPM. 112 of 904 swung plans in `evals/results` mixed grids like this.
  - Fixed in core: one swing unit per score (the drums' even grid, else the finest even grid). `docs/ir-spec.md` was updated. Renders change only for plans that mix grids under swing.
- Checked, not the cause:
  - Model-written literal notes (157 of 157 on the grid).
  - Humanize (8 ms at most).
  - The audition scheduler (sample-accurate).
- Captures keep the played timing as written. Decided (2026-12-09): Flowstate never quantizes what the user played automatically.

Acceptance: in plans that mix grids under swing, every pitched onset that falls on a drum step lands on the same tick as that step. The owner's listening confirms that the "off" notes are gone.

### P1-14 Installers and signing — `todo` (needs the owner's Apple Developer and Windows signing accounts)
- macOS: a `.pkg` with VST3, AU and Standalone, Developer ID signed and notarized.
- Windows: an installer for VST3 and Standalone, Authenticode signed.
- Built on each tag.
Acceptance: installs on a clean machine or user account with no Gatekeeper or SmartScreen bypass steps.

### P1-15 CI release checks — `done` (2026-10-27: first run green, plugin run 40516337042)
Every tester build is verified before a human sees it:
- core tests and pluginval on both OSes, and auval on macOS.
- Headless host smoke (load, sync, MIDI out, per-part filter, state round trip).
- UI Playwright suite, and an installer smoke on a fresh runner.
Acceptance: a failing check blocks the artifact; a passing build carries a build ID shown in Settings.

Done (2026-10-27, `.github/workflows/plugin.yml`):
- The build jobs upload only `unverified-*` artifacts (kept a day). A `release` job publishes `flowstate-macos-universal`, `flowstate-windows-x64` and the tester zips `flowstate-tester-{macos,windows}` only when every job below passed, so `fetch:build` and `pack:testers` never see a build that failed a check.
- `build` (macOS, Windows, Linux): core tests, then the plugin tests and the host smoke (load, MIDI pass-through under a moving transport, state round trip into a fresh instance, MIDI out, the per-part filter on one channel), pluginval at strictness 8 on both VST3s and both AUs, and auval.
- `ui`: the Studio and design-system Playwright suite (it also runs in `ci`, which doesn't gate the artifacts).
- `package` and `install-smoke`: the tester zips are built once (P1-16), then each is unpacked on a fresh runner, marked as downloaded (quarantine on macOS, Zone.Identifier on Windows), and installed with the tester's own steps and a `service.json`. The smoke checks every bundle landed with the mark cleared, the macOS signatures verify, `service.json` is private, and auval finds the installed AUs. Then it uninstalls and checks nothing is left.
- The build ID (`<commit>-<run>`) is in Settings, the zip names, README.txt and FEEDBACK.txt.

### P1-16 Tester hand-off (Mac friend first) — `doing` (package built 2026-10-27; waits on P1-13's server, then the first testers)
**Update 2026-10-27:** the first group gets unsigned builds rather than waiting for P1-14. The package below is the hand-off until the signed installers replace its install scripts.
A tester package per build: signed installer, a one-page checklist (the Phase 0 host checks plus the core loop), and a feedback form that includes the build ID. The first recipient is the Mac tester for Logic.
Acceptance: the tester completes it without contacting us for setup, and reports come back with build IDs.

Done (2026-10-27; `docs/testing-plugin.md`, section 7):
- A tester zip per platform, built by CI from the verified build (`scripts/package-testers.sh`) and smoke-installed there (P1-15): the bundles, the installer, `README.txt` and `FEEDBACK.txt`, with the build ID filled in.
- `README.txt`: what Flowstate is, what it needs, the install (macOS: `bash install.sh` in Terminal; Windows: double-click `install.cmd`, with the SmartScreen and admin prompts explained), and a 9-step checklist of the core loop in plain words (`scripts/testers/checklist.txt`, shared by both).
- `FEEDBACK.txt`: the feedback form, with the build ID and platform filled in, a line per checklist step, and the questions Gate B needs (did the install need help; did a clip make it into the song).
- `npm run pack:testers -- --service <url> --tester <name>` downloads the verified zips, mints the tester's token and puts it in a `service.json` in their zip, and prints the line for the server's tokens file.
- Windows: `install.cmd` (double-click), `install.ps1` clears the download mark from the installed files and keeps its admin window open until the tester has read it.

Left: the hosted service (P1-13), then the first testers' runs.

### P1-17 Built-in MIDI library — `done` (2026-10-01; verified locally on Linux, CI on macOS and Windows on the next push)
Flowstate ships with a MIDI library, starting with GodFlow's pack, credited "MIDI by GodFlow (flowknows) for Flowstate." (GodFlow / Flowstate). Library clips and AI results are one catalog the Studio can search, preview, drag and start from. Spec: `docs/library.md`.

**Decision: clips are stored as MIDI and as IR.** Each clip keeps its normalized MIDI, and `core`'s new MIDI→IR analyzer also writes it as score IR. The IR is what makes a library clip interchangeable with an AI result: it goes into the lineage, takes the same tweaks and re-voicing, can be locked while the model writes around it, and is read by the model in its own language as a style example. It is tractable: on the GodFlow pack the IR plays back every clip's rhythm exactly (onset F1 1.0, 29/29), and chord pitch classes with 0.75–1.0 overlap. The MIDI stays because the IR is a description, and core re-voices chords. Preview and drag-out play the clip exactly as written, and the gap is recorded per clip as fidelity.

Done:
- `library/packs/godflow`: 29 clips (16 R&B/jazz, 6 world and 5 pop chord clips, 2 hip-hop basses), `manifest.json` in the new `flowstate.libraryPack.v2` (Zod in `schema/src/library.ts`, JSON Schema generated), and `CREDITS.md`. Owner's calls (2026-10-01): v1's pop "melodies" are chord stacks, so they import as pop chords; the world clips keep `world`; bass-01/03/04 stay out (outside C1–C4), with the reasons in the manifest; no drums, so no fake drum entries.
- `core`: an SMF reader, the analyzer (`analyze.h`, CLI `fs-analyze`) and catalog search (`catalog.h`).
  - The analyzer keeps v1's profiler measures and lane thresholds. It adds rolled-chord onsets, key detection (blank with the reason when unreliable: 13 of 29 keys are detected), grid and swing, chord naming through core's parser, IR per lane, a fidelity check and descriptors.
  - Search ranks by key and tempo fit to the session.
- `library/`: `validate` (v1's path-safety, "no silent files", no leaked names, consistent credit, honest lanes), `build` (writes `library/catalog`: `catalog.json` plus normalized clips without source track names) and `check` (drift, in CI).
- Bridge: `CatalogEntry` (library clip with `credit`, or AI result with prompt and lineage), `LibraryCatalog` (a bridge root, with C++ types), the commands `searchCatalog`, `previewEntry`, `useEntry` and `dragEntry`, `Reply.catalog`, `Session.preview`, the node kind `library`, and `entryId` on nodes. Fixtures round-trip in Zod and C++.
- Plugin: the catalog is bundled (`juce_add_binary_data`) and the four commands are handled. A clip becomes a `library` node; its credit travels to the vary, edit, tweak and touch nodes made from it, and into dragged files as copyright text. Plugin state is version 2, and version 1 states still restore.
- Planner: `--examples N` shows up to N matching library clips as style examples, in IR with the credit (off by default; `run.json` records which).

Acceptance:
- [x] Every entry of a pack imports, or fails with a precise, path-free reason (`lane_conflict`, `bass_range`, `not_drums`, `malformed`, ...), tested on the GodFlow pack and on throwaway bad packs.
- [x] Every clip is classified for search: lane, genres, key and mode (or the reason they are blank), tempo and range, meter, bars, energy, density, complexity, groove and feel.
- [x] The credit is next to the content (`CREDITS.md`) and on every catalog entry, and it travels with nodes and dragged files.
- [x] One catalog model for library clips and AI results, with search, preview, use and drag in the bridge contract and the plugin. Tests cover core search, the session controller and the processor.
- [x] Adding a pack is documented and repeatable: a manifest, `npm run -w library validate`, then `build`. CI fails on a stale catalog.

Left for other issues:
- ~~The Studio's library browser (P1-9).~~ Done 2026-10-02.
- Preview playback in time with the host (the audition scheduler, P1-7).
- Whether style examples improve plans: an eval run with and without `--examples`, then blind listening (P1-3).
- A transpose-to-session-key action for a used clip (core's `tweak transpose`).
