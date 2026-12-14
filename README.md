# Auto-Deco-X

Android-only Geometry Dash 2.2091 Geode mod.

## AI architecture

- **Cloud AI:** the mod calls the existing Cloudflare Worker at `/v1/plan`.
- **GPT model:** selected server-side through the Worker `OPENAI_MODEL` environment variable. Set it to `gpt-6.3-astra` to use GPT-6.3 Astra, if enabled for your OpenAI API project.
- **On-device AI:** planned local structure analysis and deterministic decoration planning; no network or API key required.
- **Hybrid:** local geometry analysis produces candidate anchors, then Cloud AI ranks and styles placements.

The OpenAI API key must remain a Cloudflare Worker secret named `OPENAI_API_KEY`. The mod only stores the separate `AUTODECO_GATE_TOKEN` value in its **Cloud AI Token** setting.

## Cloudflare Worker

Existing endpoint:

`https://auto-deco-cloud-ai.ariqazfar6767.workers.dev/v1/plan`

The Worker expects an Authorization bearer token and JSON containing `geometry` and `anchors`. Its response contains `plan.style`, `plan.summary`, and `plan.placements`.

In the Cloudflare Worker settings, set the non-secret variable:

`OPENAI_MODEL=gpt-6.3-astra`

Keep `OPENAI_API_KEY` and `AUTODECO_GATE_TOKEN` as secrets. Never commit either secret to this repository.

## Build

Use Geode CLI and Android NDK:

```bash
geode sdk install
geode sdk install-binaries -p android64
geode build -p android64
```

The first in-game button currently tests the Cloud AI connection with a sample anchor. The real level-geometry analyzer and decoration placement pipeline are the next implementation stage.
