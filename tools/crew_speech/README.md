# Local bridge speech

R153 is an opt-in source-build experiment for a trusted checkout. It uses the game's existing crew and bridge messages. It does not replace the captain's speech recognition, send dialogue to a service or bundle Python or model weights with the game. Shipping, dedicated servers, commandlets and runs with `-NoSound` skip the worker.

## Set up

From this directory on a development Mac, create a separate environment outside the checkout. The filenames below refer to the [Kokoro ONNX model release](https://github.com/thewh1teagle/kokoro-onnx/releases/tag/model-files-v1.0). Verify the files against the included hashes before launching.

```sh
root="$HOME/SlonkVoices"
mkdir -p "$root"
python3.12 -m venv "$root/.venv"
"$root/.venv/bin/python" -m pip install -r requirements.txt
base=https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0
curl -fL "$base/kokoro-v1.0.int8.onnx" -o "$root/kokoro.onnx"
curl -fL "$base/voices-v1.0.bin" -o "$root/voices.bin"
cp SHA256SUMS "$root/"
(cd "$root" && shasum -a 256 -c SHA256SUMS)
```

Add `-CrewVoiceRoot="$HOME/SlonkVoices"` to the Development editor's `-game` command. This runs the environment's interpreter with the repository worker. Use only a directory you trust. To disable it, remove the flag. Windows uses `.venv/Scripts/python.exe` and still needs native validation. Check frontend, voice and model distribution rights before packaging.

## What changes

- The officer actually on duty, including a named relief, supplies the identity for station reports. Post-incident watch remarks use their original witness. Incoming transmissions, anonymous reports and private debrief screens remain text. The full bridge log is always immediate.
- Name, home and species deterministically select a voice blend, pitch and rate. Pronouns select an initial voice pool, with a seeded choice for other pronouns. Rank, position, trust and mood never reroll the blend. Two identical profiles can share a voice. No save migration is needed.
- Emergencies take precedence. High stress relative to resolve gives an anxious reading. Low mood or low trust under pressure gives a frustrated one. Recovery lines can sound relieved. Other lines use the calm reading. Delivery uses punctuation, timing, pitch contours and emphasis. These are designed performances from a neutral TTS model, with no change to the officer's words.
- Human, Vulcan, Klingon, Andorian, Tellarite, Orion, Romulan and Caitian profiles alter resonance, pace or articulation. Unlisted species use the neutral treatment. Presets do not change roster generation or assign an accent to a species.
- Each routine line rotates through three takes per person and mood. The sequence restarts on launch. A single urgent reading permits preparing the tactical officer's red alert at startup. Priority stops routine playback and removes stale requests. An inference already running may finish before an uncached warning can be rendered.
- A local process writes 24 kHz mono PCM atomically. Unreal reads audio on a background thread and plays it through the game mixer. The queue holds up to three lines. Stale replies expire after eight seconds, alerts after twelve. Push-to-talk has priority over playback. During automatic listening, microphone input is silenced while crew speak. This is half duplex and has no acoustic echo cancellation.
- Local request files contain dialogue. The persistent clip cache under `Saved/CrewSpeech/v1/clips` is bounded to 96 MiB by creation time. Delete the cache with the game closed to forget the audio. Bump the cache version when replacing weights or changing the render recipe.

## Reproduce the bridge test

Run `Slonk.Crew.BridgeDelivery` in Unreal automation. Then use `-game -DeterministicAudio -NoMicrophone -CrewMixTest=33` alongside the voice flag and `-SlonkScript=<absolute path to bridge.txt>` in an isolated save directory. The optional test tap records only the game mixer, starting on the first voiced line. It writes `Saved/BridgeMix.f32` with the channel count and sample rate in the log. Repeat from the same save directory. Check `CrewSpeech play` keys, hit status, delay and alert interruption. The deterministic audio backend is for testing, so omit it for interactive listening.

## Listen and compare

From this folder, run the following with the environment created above.

```sh
"$root/.venv/bin/python" -B test_worker.py
"$root/.venv/bin/python" -B audition.py "$root" "$root/auditions"
```

Open `R153-Voices.html` from that output folder. The self-contained page and WAV reels use the same renderer as the game. The audition forces the delivery for comparison. Rhys Dahl and Sorek use the identities from the test crew. The other six performers use fixed example seeds. Compare the eight officers with the final group, which puts one voice through all eight presets.

For a short interruption recording use `-game -nullrhi -DeterministicAudio -NoMicrophone -DisablePython -CrewMixTest=12 -ExecCmds="t.MaxFPS 47"` with `interrupt.txt` as the script. The external voice process is independent of the Unreal Editor Python plugin. The non-realtime mixer advances in fixed buffers on engine ticks. Under heavy load the recording may run short, so verify its duration and the alert against the cached audio.
