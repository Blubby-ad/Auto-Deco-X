# Auto-Deco-X

Android-only Geometry Dash 2.2091 Geode mod. The current build targets Geode SDK v6.1.0.

## v1.1.0 — Prompt-driven AI decoration

Open a level in the editor and tap **AI DECO**.

- Type a custom decoration prompt in the multiline box.
- Or tap one of six quick prompts: Cinematic, Cyber, Ruins, Mechanical, Organic, or Minimal.
- Tap **Generate Decoration**. The mod scans the current editor's structure objects, sends their positions and dimensions to Cloud AI, then applies the returned placements in the editor.
- The planner is instructed to follow existing structures, keep gameplay paths clear, and avoid random floating motifs such as spinning objects, clouds, stars, music notes, or pulsing objects.

The client sends up to 1,800 structure anchors and applies up to 220 returned placements per pass. Actual response time depends on the device connection, Cloudflare Worker, and OpenAI API latency; it cannot be guaranteed to finish instantly.

## Cloud AI setup

Existing endpoint:

`https://auto-deco-cloud-ai.ariqazfar6767.workers.dev/v1/plan`

The mod sends an Authorization bearer token and JSON with:

- `geometry.prompt`: the custom or preset prompt.
- `geometry.constraints`: structure and style constraints.
- `geometry`: game version, object counts, coordinate-space metadata.
- `anchors`: actual structure object positions, dimensions, rotations, and object IDs.

The Worker response should contain `plan.placements` entries with `anchor_id`, `face`, `detail`, and `intensity`. The client maps these placements back to the editor geometry and creates decoration-marked detail objects.

**Worker note:** this commit updates the mod client, not the Cloudflare Worker source. The Worker must forward `geometry.prompt` and `geometry.constraints` into the model's instruction/context when it builds the OpenAI request. If it only uses a hard-coded style prompt, the UI still sends the prompt but the model may ignore it.

## GPT model

The model is selected server-side using the Worker `OPENAI_MODEL` variable. Set it to `gpt-6.3-astra` only if that model is enabled for your OpenAI API project.

Keep `OPENAI_API_KEY` and `AUTODECO_GATE_TOKEN` as Cloudflare secrets. The mod's **Cloud AI Token** setting must contain only the separate `AUTODECO_GATE_TOKEN` value. Never commit either secret to this repository.

## Build

The repository's GitHub Actions workflow targets Android64. You can also build with the Geode CLI and Android NDK:

```bash
geode sdk install
geode sdk install-binaries -p android64
geode build -p android64
```

The current client creates compact decoration-marked block details from the plan. More advanced native decoration-object selection, preview/undo grouping, and level-wide composition controls remain future polish work.
