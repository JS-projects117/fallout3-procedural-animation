# Later mod idea: persistent AI hunter

Status: future concept only. No hunter plugin, model integration, or audio playback has been implemented. This is a separate potential mod, recorded here alongside the animation project.

## Premise

A Terminator-inspired machine pursues the player across the Capital Wasteland. An experimental Enclave retrieval unit is one possible Fallout-themed identity, not a final choice. It remembers encounters, searches for the player, and speaks short contextual lines in a consistent synthetic voice.

It should be threatening but escapable: track last-seen locations and witnessed clues rather than knowing the player's exact location. Damage can force retreat and repairs. Encounters have recovery periods, critical scripted scenes are protected, and a later quest could let the player disable, redirect, or destroy it. Travel through unloaded areas could be simulated, with encounters placed at plausible locations outside the player's view.

## Small language model for tactics and speech

A local model receives a compact summary of observations, remembered encounters, damage, and currently available actions. It chooses from a restricted menu such as investigate, pursue, search, ambush at an eligible point, withdraw and repair, speak, or continue the current plan.

The game supplies valid targets and destinations. The plugin validates the returned action; the model never executes arbitrary commands or handles frame-by-frame navigation, aiming, or combat. Conventional game AI executes the accepted tactic. Give tactics a minimum commitment time and retain a scripted fallback when inference is unavailable.

Dialogue uses the same limited knowledge and must agree with the accepted action. Store bounded factual encounter memories outside the model rather than relying on an ever-growing conversation. Generate short lines, rate-limit speech, and discard stale decisions after the situation changes.

## Local voice generation

Proposed pipeline: game observation -> model decision and line -> validation -> text-to-speech -> optional mechanical voice effect -> queued NPC audio and matching subtitle.

Run language and speech inference in an external local helper process, asynchronously, so the game thread never waits for generation. Keep models loaded where practical, cache repeated lines, and provide prerecorded fallback barks. Cancel queued speech when the NPC dies, unloads, or changes context; avoid overlapping lines. Hardware performance and total response delay need measurement.

Candidate TTS systems to audition:

- [Piper](https://github.com/OHF-Voice/piper1-gpl): a local neural TTS engine; a candidate for a lightweight robotic voice pipeline.
- [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M): an 82-million-parameter TTS model with Apache-licensed weights; another candidate for voice quality and latency comparisons.

No model or voice is selected. Review the chosen engine and voice asset terms before packaging. A consistent original synthetic voice with subtle mechanical processing fits the character without requiring voice cloning.

## Fallout integration questions

Generating an audio file does not establish that Fallout can play arbitrary new dialogue at runtime. Investigate loading/caching, supported audio formats, positional sound attached to the NPC, subtitle display, interruption, and cleanup. Native dialogue playback may require a different approach from custom sound playback.

Lip synchronization is separate: the [GECK facial-animation documentation](https://geckwiki.com/index.php/Facial_Animation) describes dialogue-associated audio and lip assets. Real-time generation would need additional integration. A robot speaker or masked face can avoid needing human lip sync for the first prototype.

## First prototype, when this idea is selected

One existing robot model, a small search/pursuit/combat/repair state machine, a handful of validated tactical actions, compact encounter memory, and short generated speech. First prove one generated line can be played at the actor with correct timing; then connect the full decision pipeline. No environment or model installation is part of recording this idea.

Useful model-runner reference: [llama.cpp server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md) supports schema-constrained responses. Format constraints help parse decisions but do not guarantee correct tactics or truthful dialogue.
