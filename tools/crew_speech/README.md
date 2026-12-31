# Local bridge speech

R154 is an opt-in source-build experiment for a trusted checkout. It uses the game's existing crew and bridge messages. It does not replace the captain's speech recognition, send dialogue to a service or bundle Python or model weights with the game. Shipping, dedicated servers, commandlets and runs with `-NoSound` skip the worker.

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
- Emergencies take precedence. A clear stand-down or a return to safe limits overrides lingering stress. High stress relative to resolve gives an anxious reading. Low mood or low trust under pressure gives a frustrated one. Recovery lines can sound relieved. Moderate stress adds tension before panic. The remaining lines use the calm reading.
- Strong discipline favors measured phrasing. High empathy favors warmth. Bold or reserved crew can be brisk. Other speakers use a steady delivery. Temperament controls rate, pitch range, pauses and the starting choice for four authored versions of grid advice, securing overdrive and standing down. Both the log and voice get the same wording. Other reports keep the original text.
- The worker extends the pinned ONNX graph in memory. It scales predicted phoneme durations before rounding, uses the resulting alignment to map accents onto acoustic frames, then adjusts the predicted fundamental frequency before harmonic generation. This keeps the original speaker blend across stress levels. High-pressure readings also mix a second rhythm profile into the predictor half of the style vector. The decoder voice and weights on disk are unchanged. Different exports may require different graph connections. The emotion curves are hand-authored and do not use any actor recordings.
- The speech-only pronunciation pass expands rank abbreviations, reads three-digit bearings and registry numbers digit by digit, and applies an editable phonetic lexicon to names and equipment. Edit `PRONUNCIATION` in `prosody.py` for alternate readings. Keep a clean copy of the original report for the bridge log.
- Human, Vulcan, Klingon, Andorian, Tellarite, Orion, Romulan and Caitian profiles alter resonance, pace or articulation. Unlisted species use the neutral treatment. Presets do not change roster generation or assign an accent to a species.
- Each routine line rotates through four takes per person and mood. The sequence restarts on launch. A single urgent reading permits preparing the tactical officer's red alert at startup. Priority stops routine playback and removes stale requests. An inference already running may finish before an uncached warning can be rendered.
- A local process writes 24 kHz mono PCM atomically. Unreal reads audio on a background thread and plays it through the game mixer. The queue holds up to three lines. Stale replies expire after eight seconds, alerts after twelve. Push-to-talk has priority over playback. During automatic listening, microphone input is silenced while crew speak. This is half duplex and has no acoustic echo cancellation.
- Local request files contain dialogue. The persistent clip cache under `Saved/CrewSpeech/v2/clips` is bounded to 96 MiB by creation time. Delete the cache with the game closed to forget the audio. Bump the cache version when replacing weights or changing the render recipe.

## Extended bridge exercise

Rerun the requirements install when upgrading from R153. The worker now needs the ONNX graph library in addition to ONNX Runtime.

Run `Slonk.Crew.BridgePersonality` and `Slonk.Crew.BridgeDelivery` in automation. Use an isolated save with `-game -nullrhi -DeterministicAudio -DisablePython -NoMicrophone -CrewMixTest=59 -ExecCmds="t.MaxFPS 47" -SlonkScript=<absolute path to emergency.txt>` and the voice flag above. The editor's own Python plugin is independent of the voice process.

The exercise uses 14 development-only `bridgecue` calls interleaved with real red alert and stand-down orders. The cues read the actual roster, copy each officer and set mood and stress on the copy only. The dialogue describes a simulated collision and repair. It does not cause a hull strike or simulate the repair machinery. The drill tests queueing, interruption, the effect of stress on the same pilot and engineer, and the return to routine speech. Repeat on the same save for a warm-cache run. Add `-UseFixedTimeStep -FPS=40` and use `-CrewMixTest=56` for the recorded replay after the cache is populated. The first run needs real time for the background process.

## Reproduce the bridge test

Run `Slonk.Crew.BridgeDelivery` in Unreal automation. Then use `-game -DeterministicAudio -NoMicrophone -CrewMixTest=33` alongside the voice flag and `-SlonkScript=<absolute path to bridge.txt>` in an isolated save directory. The optional test tap records only the game mixer, starting on the first voiced line. It writes `Saved/BridgeMix.f32` with the channel count and sample rate in the log. Repeat from the same save directory. Check `CrewSpeech play` keys, hit status, delay and alert interruption. The deterministic audio backend is for testing, so omit it for interactive listening.

## Listen and compare

From this folder, run the following with the environment created above.

```sh
"$root/.venv/bin/python" -B test_worker.py
"$root/.venv/bin/python" -B audition.py "$root" "$root/auditions"
```

Open `R154-Voices.html` from that output folder. The self-contained page and WAV reels use the same renderer as the game. The audition forces the delivery for comparison. Rhys Dahl, T’Lara and Sorek use the identities from the test crew. Dahl uses the Luna, Tycho City profile. A new campaign can assign a different home, so matching names across independent saves need not share a voice. The other six performers use fixed example seeds. Compare the eight officers with the final group, which puts one voice through all eight presets.

For a short interruption recording use `-game -nullrhi -DeterministicAudio -NoMicrophone -DisablePython -CrewMixTest=12 -ExecCmds="t.MaxFPS 47"` with `interrupt.txt` as the script. The external voice process is independent of the Unreal Editor Python plugin. The non-realtime mixer advances in fixed buffers on engine ticks. Under heavy load the recording may run short, so verify its duration and the alert against the cached audio.
