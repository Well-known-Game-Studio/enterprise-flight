# Local bridge speech

R156 is an opt-in source-build experiment for a trusted checkout. It uses the game's existing crew and bridge messages. It does not replace the captain's speech recognition, send dialogue to a service or bundle Python or model weights with the game. Shipping, dedicated servers, commandlets and runs with `-NoSound` skip the worker.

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
- Local request files contain dialogue. The persistent clip cache under `Saved/CrewSpeech/v3/clips` is bounded to 96 MiB by creation time. Delete the cache with the game closed to forget the audio. Bump the cache version when replacing weights or changing the render recipe.

## R155 crew timing and a second voice model

Direct reports have priority. A second, quieter channel allows one short watch remark under a different officer's report. It uses a low-pass filter and a lower playback level. It cannot speak over an alert, duplicate the foreground officer or start more than two seconds late. Warnings clear routine requests and fade both conversations rapidly. A second warning waits for the first. The next clip is loaded while the current one plays. Tense responses have shorter pauses than a relieved response. Push-to-talk stops both channels.

For Kokoro, a deterministic aspiration sound fits into a quiet interior interval of at least 140 ms. The effect adds no samples and never delays an alarm. Qwen uses its own synthesized breaths.

### Offline bank comparison on Apple Silicon

The normal game worker uses Kokoro. A separate development tool can prepare exact performances for a finite script. This keeps the larger model off the game thread and out of the running game. A bank is never populated by remote calls during play. The optional [MLX conversion](https://huggingface.co/mlx-community/Qwen3-TTS-12Hz-1.7B-CustomVoice-4bit) uses the [Qwen3-TTS CustomVoice model](https://huggingface.co/Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice). The stock speakers differ from Kokoro. Compare performances within one cast as well as between casts.

From this directory after the Kokoro setup, use a separate Python 3.12 environment on an Apple Silicon Mac.

```sh
python3.12 -m venv "$root/mlx"
"$root/mlx/bin/python" -m pip install -r requirements-mlx.txt
"$root/mlx/bin/hf" download mlx-community/Qwen3-TTS-12Hz-1.7B-CustomVoice-4bit --revision f35faf19b0cc2160865af64ecf0f22f83d335135 --local-dir "$root/qwen" --include '*.json' '*.safetensors' '*.txt'
"$root/.venv/bin/python" bank.py kokoro "$root" drill.json "$root/Banks/Local"
HF_HUB_OFFLINE=1 "$root/mlx/bin/python" bank.py qwen "$root/qwen" drill.json "$root/Banks/Directed"
```

The bank builder prints row index, key, render seconds, audio seconds and delivery. Use `--only 21 24` to regenerate specific rows. Review every take before enabling it. A retry changes the sampling seed. The manifest contains authored dialogue, built-in speaker choices and the roster fingerprints of the drill, with no actor recordings in the manifest. The optional bank must be a trusted subfolder of `Banks` containing 24 kHz mono signed 16-bit little-endian PCM. The filename matches the full runtime request including the stable officer seed, style, species, mood, take and original text. A missing, empty, odd-sized or oversized entry falls back to the local worker. A different save can have different officers or home worlds, so a new campaign may not hit these entries. A partial bank can change the apparent speaker between lines. Use the bank for scripted comparisons only.

### Replaying the ensemble

Use the same isolated crew save for both runs. Select `-CrewVoiceBank=Local` with `ensemble.txt` and `-CrewMixTest=53 -FPS=32`, or `-CrewVoiceBank=Directed` with `ensemble-directed.txt` and `-CrewMixTest=68 -FPS=32`. Use the absolute path to the script. Include `-CrewVoiceRoot` as above and `-game -nullrhi -DeterministicAudio -DisablePython -NoMicrophone -UseFixedTimeStep`. The scripts have the same words and three overlapping responses. The cues differ to fit the performances. Inspect `CrewSpeech play` for `source=bank` and `lane=aside`. A fixed time step is for reviewing cached performances only. Allow the normal worker real time on a cache miss. The synthetic clock does not measure live model latency. The non-realtime mixer can drift from the script clock as frame rate and machine load change. Verify the actual audio as well as the log. Expect 16 direct reports, three asides and one interruption as tactical cuts off helm. An early warning can truncate the end of a report and the mixer may drop an aside when another report is queued.

For the six-delivery comparison, listen to rows 20 through 25 in manifest order. Each uses the same engineer and sentence within that model. On the development Mac, median render times for rows 0 through 15 after model load were about 0.90 s for Kokoro and 3.00 s for Qwen. This was a local audition with varying machine load and different utterance lengths. It measures generation of a whole clip, not time to first audio. Two Qwen comparison takes needed retries for clarity. Keep the bank optional until matching voice identity across spontaneous and prepared dialogue is solved.

## R156 live Qwen on Apple Silicon

Use the separate MLX environment and model from the offline comparison above. Run the Development game with `-CrewVoiceRoot=<absolute root> -CrewQwen`. Qwen needs only `mlx/bin/python`, the packages in `requirements-mlx.txt` and the local `qwen` model folder. The worker runs offline. Leave off `-CrewQwen` for the Kokoro worker. A game using Qwen ignores `-CrewVoiceBank` to avoid mixing casts. If Qwen fails, the bridge log stays available. The experiment has no Shipping or Windows backend.

The officer seed and voice bank choose one of four stock speakers. Reassignment and promotion keep that speaker. Stress, phrasing and take number can change delivery or sampling. The drill’s four officers have distinct voices. Other rosters can share speakers. These are model presets with no actor recordings. Qwen has its own intonation and does not apply Kokoro’s species filters.

- The worker estimates one gain from the first 960 ms of speech. It publishes that prefix and appends 480 ms chunks while Unreal plays. Short lines and background remarks can use completed clips. A chunk is a transport unit, never a new utterance.
- A private job ID keeps an interrupted take separate from a later request. Unreal reads only new samples from the active file and continues at the same byte offset when the worker publishes the completed clip. A cancelled or failed generation leaves no partial cache entry.
- Startup prepares the head of tactical’s red alert. Calling red alert predicts the same officer’s next all-clear. Predictions do not change captions, issue orders or advance take rotation. Unrelated speech can preempt a prediction between chunks. Different duty officers or changes in delivery can miss the prediction.
- Completed clips occupy up to 96 MiB under `Saved/CrewSpeech/qwen1/clips`. They contain dialogue and survive restarts. Clear this folder with the game closed after changing models or voice settings. Change the cache namespace when changing the render recipe.

### Reproducing the live and restart comparison

Run `python -B -m unittest test_worker test_live_qwen` in the Kokoro environment. The protocol tests need no MLX device. For the game exercise use an isolated save directory, a crew on duty and an empty Qwen cache. Use the same directory and crew after quitting. Run `stream.txt` first with `-CrewMixTest=53`, then `replay.txt` with `-CrewMixTest=52`. Both scripts use the same dialogue, with time for initial synthesis in the first run.

In the Development editor use `-game -nullrhi -NoMicrophone -DisablePython -DeterministicAudio -CrewMixClock -ini:Engine:[Audio]:UseAudioThread=false -ExecCmds="au.nrt.RenderEveryTick 0" -SlonkScript=<absolute script path>` plus the voice and duration flags. Leave fixed time stepping off. This opt-in recorder advances Unreal’s non-realtime renderer by elapsed frame time. Without it the renderer takes its interval from engine startup and can lose words during slow frames.

Check the mixer recording and the `CrewSpeech` log together. `source=stream` logs seconds initially buffered, with final duration at `complete`. `source=qwen` plays a finished clip. Delay includes queue time and ends at the playback request, before output-device latency. Expect red alert to interrupt helm. After a restart, verify cache hits and identical PCM hashes for complete lines. Silence between lines can be shorter in mixer recordings when submixes automatically turn off. Add `au.NeverDisableSubmixes 1` to the comma-separated `-ExecCmds` list to preserve those gaps. For a shorter comparison, use `takes.txt` with `-CrewMixTest=17` after the first run. The engineer repeats one report three times. The first should be cached, followed by two new takes for the same officer.

The live drill on this Mac started ten on-demand lines in a median 0.77 s once the model was loaded. The predicted red alert started in 43 ms and the all-clear in 175 ms. This is a single scripted exercise with graphics disabled. With other editor instances running, an uncached line took over five seconds and an alert interrupted a report unexpectedly. Keep critical information in the immediate bridge log. The measured timings do not establish performance under GPU load in a rendered scene.

## Extended bridge exercise

Rerun the requirements install when upgrading from R153. The worker now needs the ONNX graph library in addition to ONNX Runtime.

Run `Slonk.Crew.BridgePersonality` and `Slonk.Crew.BridgeDelivery` in automation. Use an isolated save with `-game -nullrhi -DeterministicAudio -DisablePython -NoMicrophone -CrewMixTest=59 -ExecCmds="t.MaxFPS 47" -SlonkScript=<absolute path to emergency.txt>` and the voice flag above. The editor's own Python plugin is independent of the voice process.

The exercise uses 14 development-only `bridgecue` calls interleaved with real red alert and stand-down orders. The cues read the actual roster, copy each officer and set mood and stress on the copy only. The dialogue describes a simulated collision and repair. It does not cause a hull strike or simulate the repair machinery. The drill tests queueing, interruption, the effect of stress on the same pilot and engineer, and the return to routine speech. Repeat on the same save for a warm-cache run. Add `-UseFixedTimeStep` and use `-CrewMixTest=56` for the recorded replay after the cache is populated. The first run needs real time for the background process.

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
