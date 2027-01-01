# Local bridge speech

R165 is an opt-in feature for playtesting in a trusted source checkout. It uses the game's existing crew and bridge messages. It does not replace the captain's speech recognition, send dialogue to a service or bundle Python or model weights with the game. Shipping, dedicated servers, commandlets and runs with `-NoSound` skip the worker.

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

On Windows, in PowerShell from the same directory:

```powershell
$root = "$HOME\SlonkVoices"
python -m venv "$root\.venv"
& "$root\.venv\Scripts\python.exe" -m pip install -r requirements.txt
$base = "https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0"
Invoke-WebRequest "$base/kokoro-v1.0.int8.onnx" -OutFile "$root\kokoro.onnx"
Invoke-WebRequest "$base/voices-v1.0.bin" -OutFile "$root\voices.bin"
Get-FileHash "$root\kokoro.onnx", "$root\voices.bin"   # compare with SHA256SUMS
```

Add `-CrewVoiceRoot="$HOME/SlonkVoices"` to the Development editor's `-game` command. This runs the environment's interpreter with the repository worker. Use only a directory you trust. To disable it, remove the flag. Windows uses `.venv/Scripts/python.exe`. Check frontend, voice and model distribution rights before packaging.

## R165 playtest

Use a Development build and a separate test save. [Kokoro setup](#set-up) runs locally on CPU. For the more expressive voices on Apple Silicon, use the [MLX setup](#offline-bank-comparison-on-apple-silicon) and select `-CrewVoiceModel=qwen`. The captain's microphone can stay off. The following drills use typed orders and developer cues. They change ship settings, so keep them away from a campaign save.

### On a new watch

1. Launch with `-game -CrewVoiceRoot=<absolute root> -CrewVoiceModel=qwen` and set crew reports to Direct or All. Assigning a crew starts a local worker. It prioritizes red alert and prepares yellow alert, stand-down, balanced power, and seven power transfers with replies from the receiving stations. An officer taking over a post refreshes the list. The game resolves the actual on-duty officer, tone, wording and next take without advancing the conversation, changing the log or issuing orders.
2. While the bridge is quiet, background requests run one at a time. Live orders and alarms take priority. The Qwen frame budget pauses speculative work under sustained load. A displaced line can be retried once. Completed clips survive restarts in the bounded game cache. Check for `CrewSpeech watch queue drained missing=0` for the routine list. Red alert runs separately. A fresh roster may use different voices even for familiar names.
3. For a repeatable preparation run on a slow machine, add `-nullrhi -CrewVoiceUnthrottled -NoMicrophone -SlonkScript=<absolute path to watch-prepare.txt>` to the game launch. This disables rendering for this run. It waits a minute, then exits. Check the log and repeat if the machine needs longer. Keep sound enabled. Remove those flags for regular play.
4. Restart with the same save, voice settings and cache. Run `-NoMicrophone -SlonkScript=<absolute path to watch-conversation.txt>`. Listen for engineering and station handoffs, a science and helm exchange, a bearing with elevation, an EPS failure, a warp limit and both alerts. Use a fresh cache for live synthesis measurements. Repeating a cue can use the cache. Check `CrewSpeech play` hits, misses, delays and sources, plus any expired lines, stream starvation or mixer underruns.

For a device recording in a Mac Development editor run, add `-CrewMixDeviceTest -NoMicrophone -CrewMixTest=69` to step 4. Recording starts on the first spoken request. The log gives the sample rate and channel count for `Saved/BridgeMix.f32`. Use a separate user directory for each comparison so that the second run preserves the first recording. Copy the same test save and prepared clip cache into that directory if you want the same cast and timings.

### Controls and limitations

- `-CrewVoiceOnDemand` skips the automatic routine list and avoids loading a model for a fully cached crew. A missing red alert still has priority. Off suppresses voice requests. Emergencies skips routine calls. Direct skips asides.
- A named bank retains its low-load behavior. Add `-CrewVoicePrepare` alongside `-CrewVoiceBank=Watch` to load the fallback model and fill missing routine lines in the game cache. The bank remains read-only. Silent collection and on-demand mode take precedence.
- Qwen revision 8 and Kokoro revision 5 spell out navigational marks, fractional warp factors, NX registries and common abbreviations only for speech. Captions keep the original technical notation. Rebuild older Qwen banks for the new revision. A legacy flat Kokoro bank must be regenerated explicitly to pick up changed readings.
- When a routine reply takes more than 690 ms to produce its first audio block, the worker buffers up to one extra block before playback. This trades a little start latency for continuity. Emergency calls keep the short buffer.
- The game never infers that a weapon is ready or shields are raised from a power transfer. It only adds a confirmation if the system actually gained power and is intact. Live synthesis can still miss a deadline. The bridge log remains available.

### When nobody speaks

**Settings → Bridge audio → Spoken reports** says whether the voices run and, if not, why. The game's log has the same reason on a `CrewSpeech` line. The worker's own output, with the whole Python traceback, is in `Saved/CrewSpeech/<model>/<revision>/worker.log` and is replaced each time it starts. A missing package or model file is named there. After a failure the session goes on with prepared clips and text until the game is restarted. A worker that ended by itself, for instance because the computer slept, starts again with the next new line.

### Failure checks with a disposable save

- **Truncated audio.** After the preparation run, replace a routine response in a copy of the game cache with a two-byte file. With no named bank selected, repeat preparation. Check that the file is regenerated and the response plays. Unreal, the worker and the offline builder accept only whole 16-bit samples between 200 ms and 24 seconds inclusive. The size check cannot detect all corrupt audio.
- **Worker unavailable.** Use the same roster with a copy of just the prepared watch clips in a named bank. Use a separate voice root with the Python environment and no weights. Run `-CrewVoiceBank=Review -SlonkScript=<absolute path to watch-fallback.txt>` with that bank named Review. The yellow alert should play. The unprepared bearing should still appear in the bridge log. If the worker exits, the shield transfer, receiving officer's confirmation, red alert and stand-down should all play from the bank. The session stays in prepared playback mode until restart. This drill changes power and alert settings.

### Mac playtest result

With a clean cache for the test crew, the preparation run with rendering disabled filled 18 clips in about 28 seconds. After a restart the rendered game reused 12 prepared lines, synthesized six new lines and played both alerts from cache. At 110% pace, median start delay for standalone or opening lines was 90 ms cached and 1.54 seconds live. All six handoffs were between 131 and 324 ms in the mix. All 18 lines were present. The speech stream had no underruns, though the audio device logged six. These are measurements for one roster and machine. Sustained low frame rates can leave a watch partly prepared during ordinary gameplay.

## R164 rehearsals and degrees of fear

An officer under increasing stress now moves through tense, worried and anxious delivery. Resolve shifts both escalation thresholds. Worry begins at `0.52 + 0.23 × resolve` and panic at `0.77 + 0.12 × resolve`, with both inputs normalized to 0–1. Emergency orders still take precedence. The speech mixer gives worried officers the same short handoff as tense officers. Kokoro has a new contour for this level. Qwen uses speaker-specific direction.

Qwen revision 7 keeps the same sampling seed across repeated takes of projected reports for a particular officer, line and mood. Small temperature changes vary expression. Projected recovery reports keep temperature fixed and vary clause spacing and pace instead. This reduces changes in accent and avoids losing the last words of some all-clears. The four cache keys remain distinct. Other reports still use independent draws. A different officer, wording or stress level can produce a different performance.

### Prepare a watch outside gameplay

Use the Apple Silicon setup below and a development build. This opt-in workflow uses local speech data and the existing Python installation for any live fallback. Keep the same crew save in separate rehearsal and playback directories. The example scripts change alert and power settings. Use disposable copies for testing.

1. Launch with `-game -CrewVoiceRoot=<absolute root> -CrewVoiceModel=qwen -CrewVoiceCollect -SlonkScript=<absolute path to rehearsal.txt>` and reports set to All. The game writes exact requests, including predictions, to `Saved/CrewSpeech/qwen/8/requests` in the rehearsal directory. It suppresses crew audio and starts no model. This flag also works during a custom rehearsal. Each request contains text, seed, voice pool, species, style, tone, take and optional speech act. These files can include private dialogue. Keep them local and omit the flag during normal play.
2. After exiting, set `requests` to that directory. Run the command below in this tools directory. The builder verifies each file against its runtime key. The result goes under `$root/Banks/Watch/qwen/8`. A second run skips valid clips and loads no model if everything is ready. Use `--replace` to deliberately regenerate selected clips.

```sh
"$root/mlx/bin/python" -B bank.py qwen "$root" "$requests" --bank Watch
```

3. Start another copy of the same save with `-CrewVoiceRoot=<absolute root> -CrewVoiceModel=qwen -CrewVoiceBank=Watch -SlonkScript=<absolute path to listening.txt>`. For the rendered Mac recording use the device setup below, 110% pace and `-CrewMixTest=69`. Check for `source=bank` on all 22 calls and no `CrewSpeech started synthesis worker`. The script includes two takes for each officer at the worried and frightened levels. The collection script uses shorter waits but keeps the same sequence.
4. Use a fresh copy with `bank-fallback.txt` and `-CrewMixTest=16` to hear a prepared call, an unfamiliar all-clear, then a prepared call. A miss first checks the regular cache and then starts the selected local model. The first uncached line can be slow. An explicitly selected bank suppresses speculative work, except preparation of a missing red alert. Removing the bank flag restores normal prediction.

The bank is finite. It covers only collected takes, roster assignments, wording and delivery. New saves, watch changes and new reports can need live synthesis. This development workflow does not package models or audio for distribution.

To extend the watch, collect `watch-orders.txt` in another disposable copy and repeat step 2 with its request directory and the same bank name. This covers alert changes, engineering advice, balancing power and transfers to seven systems. On the test roster, 6 of 24 requests reused the first rehearsal and 18 were new. Listen before using the new clips. To retake specific lines, supply a JSON list of just those requests with a positive integer `retry` on each and use `--bank Watch --replace`. Qwen changes its sampling seed while retaining the lookup key. Keep a local copy of that list for rebuilds.

The rendered Mac test played all 22 prepared lines without starting the model. Median delay for the 19 calls that did not wait for another speaker was 88 ms. A separate test took about 6 seconds to play the first unprepared line, then resumed bank playback. These timings depend on the machine and game load.

## R163 projected speech and rendering load

Helm and science can deliver the same report under different stress levels. The Qwen adapter retains the roster's speaker, cadence, species and take. It directs a tense update as a controlled report and a frightened update as a projected call. The Sohee and Vivian presets respond differently to those instructions. Sohee uses lower sampling temperature for these calls. Recovery uses a clear speaking voice. A readout, question, command or emergency warning retains its own handling. The Qwen cache revision is 6. Kokoro remains on 4.

For directed and inferred versions of the same projected line, sampling uses the resolved speech act. Independent cache keys remain compatible with the game protocol. Each request generates at most one take. A small gain adjustment at the start of anxious and relieved lines preserves the relative level across syllables. Directions avoid asking for gasps, sighs or breathless replies. Unfamiliar lines and later takes can still vary in accent or emphasis.

### Prediction budget

Qwen uses wall time and rendered game frame progression as an indirect measure of load. Two successive windows of at least half a second below 22 fps suspend optional predictions. Two windows at 26 fps or higher resume them. The gap prevents rapid toggling. A frame cap below 22 fps also suspends predictions. This is a conservative policy and cannot distinguish a CPU bottleneck from Metal contention.

When paused, Unreal discards unclaimed optional work. The worker notices cancellation at a block boundary. A queued matching request keeps its prediction. Direct speech, cached playback and the emergency warmup remain available. This can increase the wait for a future uncached order. The worker and model remain resident. Use `-CrewVoiceUnthrottled` to disable the frame budget for comparison. `-CrewVoiceOnDemand` still disables routine predictions altogether.

### Reproduce the comparison

Use the Mac development device setup below with Qwen, **All**, 110% pace, identical starting saves, and separate user directories. Use the same two cached tactical calls for yellow and red alert, leaving the rest of the clip directory empty. Run `Slonk.Crew.SpeechBudget` for the threshold and recovery tests.

1. Run `pressure.txt` with `-CrewMixTest=17 -CrewVoiceUnthrottled`. Yellow alert makes the two shield power reports likely. Red alert makes stand-down likely. Neither order actually requests those replies.
2. Run `projection.txt` with `-CrewMixTest=78` and the default budget. Both scripts deliberately cap the first exercise at 18 fps and restore the test cap to 30. Compare the first CSV capture, the prediction log and cache contents for the two runs.
3. The longer exercise follows with three reports apiece from helm and science, then two linked exchanges between engineering and helm. The stress values apply to copies of the actual officers. This tests speaking style without changing the saved roster or simulating a relay failure. The waits separate the calls for listening. They are independent of the response gaps inside an exchange.

### Rendered Mac check

The pressure exercise used the same two cached calls in three isolated saves. All three runs played both calls. When unrestricted, the worker also synthesized three unused replies. Both runs with the budget skipped all three. The first CSV capture in each session covered the same alert exercise.

| Prediction budget | Extra clips | Average fps | Median GPU time | 95th percentile GPU time |
| --- | --- | --- | --- | --- |
| Disabled | 3 | 6.71 | 23.2 ms | 100.1 ms |
| Enabled, first run | 0 | 7.61 | 26.3 ms | 89.8 ms |
| Enabled, second run | 0 | 7.12 | 22.1 ms | 37.1 ms |

These samples show that the budget avoids unused synthesis. System load varied between sessions and the mixer reported underruns. The GPU column measures the game's frames and does not isolate the cost of the external MLX process. These timings cannot establish a repeatable speedup.

## R162 situational delivery and predicted replies

The Qwen adapter gives a station order two clear beats, uses a short acknowledgment for a confirmed feed and keeps a recovery report audible. The Sohee preset uses a different deterministic sampling seed for short tense acknowledgments, recovery and some distressed replies. It generates one performance per request. The officer identity, caption, chosen take and urgency are unchanged. A request for help retains its own delivery. Qwen uses cache revision 5. Kokoro remains on revision 4.

For Sohee, inferred and explicit recovery cues now use the same sampling seed for the same officer, text and take. Their request keys remain separate. When streaming a routine recovery report, the worker waits for 1.38 seconds of audio or the end of the clip, whichever comes first. This extra block helps keep an all-clear intact under rendering load. Priority calls retain the 690 ms threshold.

The game prepares only a few likely lines in addition to the red alert and stand-down predictions.

| Event | Candidate speech |
| --- | --- |
| Tactical officer assigned at startup | Yellow alert |
| Captain orders yellow alert | Engineering diverts power to shields and tactical confirms receipt |
| Power increases on a working system | Engineering reports power balanced |

A prediction never issues an order, changes the bridge log or advances a take. The real report still requires the order and any applicable power checks. A new watch, emotional state or take can produce a different cache key. The player hears only the actual officer’s current line.

The queue prioritizes emergency calls, regular lines, red alert preparation, then speculative work. At most four distinct speculative requests are outstanding. The worker waits 400 ms after processing foreground jobs before starting a speculative job and pauses briefly between its blocks. A matching foreground request can use the result. An unrelated higher-priority request displaces the prediction at a block boundary. Displaced speculative work is discarded. This trades some extra background synthesis for faster likely replies. It cannot guarantee a reduction in total GPU work.

Selecting **Off** or **Emergencies** drops outstanding routine predictions. Use `-CrewVoiceOnDemand` to skip non-emergency predictions including stand-down. A missing startup red alert can still start the worker.

### Reproduce the readiness exercise

Use the Mac device setup below, an isolated save with a crew on duty, **All**, 110% pace, `readiness.txt` and `-CrewMixTest=45`. Use another empty cache with the same starting roster and `-CrewVoiceOnDemand` for comparison. The script routes typed orders through the game’s order handler. Three additional helm cues use copies of the pilot, beginning steady and progressing through strain and recovery. The exercise is scripted and does not simulate an actual helm failure. Compare `CrewSpeech predicted` keys with `CrewSpeech play` hits and the order log. Measure the start of an exchange separately from its reply, which waits for the first officer to finish.

### R162 Mac listening check

With the same roster in separate empty caches, the first voices for yellow alert, divert power to shields and balance power began after 161, 77 and 538 ms with prediction. Two runs with `-CrewVoiceOnDemand` took 1973, 843 and 739 ms and 3261, 1565 and 1045 ms respectively. These are log delays from request to playback, excluding microphone and hardware output latency. The tactical acknowledgment was also prepared and waited for engineering to finish. The script gives preparation several seconds between orders. Consecutive orders or a different watch may miss the cache.

The rendered command drill streamed ten uncached lines. Comparing the game mix with the generated waveforms at 110% pace gave gaps of 103–206 ms between linked voices. The corrected pilot all-clear in the readiness exercise took 2.48 seconds and finished before the alert. There were no speech stream starvation messages in these runs. The Mac device mixer still logged underruns and the rendered frame rate varied substantially. Use these samples to judge delivery and order timing. They do not establish a frame rate improvement or guarantee uninterrupted hardware output.

## R161 commands and battle reports

The shared speech planner recognizes station addresses, maneuver orders and damage reports. A request to fire torpedoes and an incoming torpedo call have different delivery. Explicit speech acts still take precedence. The planner changes how a line sounds. The game continues to decide which lines are emergencies and when a reply is allowed.

Qwen separates a location warning from an impact order. A sharp instruction, a strained request for help and a relieved report have distinct directions. These are original performances using the stock voices. The reference listening informed the phrasing and pauses only. Both model caches move to revision 4 because the shared planner changed. Existing audio is left in its original folder.

Qwen decodes ten codec frames in one 800 ms block. The worker can publish this first block after gain and cadence processing if at least 690 ms is available. R160 needed two six-frame blocks before playback. A longer block reduces decoder invocations and can delay cancellation of ongoing model work until the next block. Unreal still interrupts the playing audio immediately.

The normal startup alert prediction prepares synthesis even when the alert itself is cached. **Off** suppresses this prediction. Enabling speech later can incur a cold start. For an already populated cache, add `-CrewVoiceOnDemand` to skip launching Python until the first uncached request or prediction. This saves loading model weights during a fully cached session. A miss can take several seconds to load the model, so use the default for live play with unfamiliar lines. Once started, the worker stays available until shutdown.

### Reproduce the command drill

Use the R159 Mac device setup below with an isolated save directory, `command.txt` and `-CrewMixTest=35`. Choose **All** at **110%**. Run once with a fresh cache and again in the same directory with `-CrewVoiceOnDemand`. The second pass should have ten cache hits and no `CrewSpeech started synthesis worker` line. A different crew or an unrelated new report can require new synthesis.

The six scripted triggers use copies of the current officers. Their four replies are linked to their initiating turns. The test exercises spoken commands, a warning, a power failure and recovery without issuing flight orders. For a comparison that changes actual power and alert state, use `exchanges.txt` with `-CrewMixTest=49`.

### R161 measurements

The 14-line Mac reference run at 110% used an empty cache, 1280 × 720 rendering at 85% screen percentage, and a 30 FPS cap. Across the seven uncached lines initiating exchanges or alerts, median request-to-play time was 668 ms versus 793 ms in R160. The five reply gaps measured in the recorded mix had a median of 221 ms versus 266 ms. The render averaged 14.6 FPS versus 13.5 FPS. The game mixer reported two underrun warnings versus one. Neither run exhausted a crew speech stream. These are individual runs with variable system load.

A fully cached command drill with on-demand loading played ten lines without launching the model. The six opening calls had a median delay of 64 ms. With only the startup alert cached, on-demand loading delayed the first order by 4.24 seconds and a warning interrupted the exchange. That is why the startup prediction still loads the worker by default.

One mixed-cache run exhausted the speech buffer during a frame stall. A repeat with the same setup and only the alert cached played all ten new lines, with a median delay of 768 ms for the six opening calls. The speech stream stayed fed, but the mixer reported three underrun warnings and the render averaged 8.9 FPS. The game-only recordings measure the engine mix, not physical speaker output. Faster startup does not guarantee smooth rendering or uninterrupted audio under load.

## R160 player preferences

Open **Settings → Bridge audio**. The game saves choices on this computer. Existing saves start with **All** at **110%**. The separate **Orders by voice** control still governs the microphone. Spoken reports need the local voice setup above.

| Spoken reports | What you hear |
| --- | --- |
| Off | No crew speech. The bridge log and ordinary game sounds continue. |
| Emergencies | Only what is urgent: a ship charging weapons or firing, hits, a lost shield, a system knocked out, an overload, failing life support, a collision, an ambush and red alert. Routine acknowledgements and stand-down remain in the log. |
| Direct | Station reports, direct replies and emergency calls. Background watch remarks are silent. |
| All | Direct speech and eligible background remarks. An emergency can still interrupt a routine exchange. |

How urgent a report is, is given with it (`EReportGrade` in `ShipSystemsComponent.h`), never read from its color or wording. A new report that has to be heard at once needs `EReportGrade::Urgent`. When three lines already wait, the least urgent gives way, and the oldest among equals.

Changing the filter drops newly excluded queued lines and stops excluded voices. Changing **Crew pace** takes effect on the next line. Choose 85%, 100%, 110%, 120% or 130%. At 100% the samples pass through unchanged. At 120% a three-second call takes 2.5 seconds. The control changes delivery within each line. It leaves order timing and turn-taking rules intact.

The speech worker stores original 24 kHz mono clips. Unreal applies waveform similarity overlap-add in `CrewTempo.h` after reading a cache hit, a performance bank or a live stream. The voice model, pitch and cache key stay independent of pace. Each live utterance keeps its own input cursor and overlap history. The mixer deadline counts output samples. Faster playback can use up a slow worker's head start sooner.

For calm Qwen acknowledgements with a short lead-in and a single finding, the adapter groups the two parts into one breath. Direction for the Vivian preset moves emphasis toward the finding. This is a spoken-only change. Captions, urgent warnings, tense replies, and readouts retain their own boundaries. Qwen cache revision 3 regenerates these performances separately from older clips. No film audio or speaker samples are used by the game.

### Check the preferences

Run `Slonk.Crew.BridgePreferences` to test filtering, timing, tone frequency and byte equality between streamed and whole clips. In a development game with automation tests enabled, use `crewprefs <mode> <percent>` in a Slonk script with an isolated user directory. Modes 0 through 3 follow the table in order. This command writes the same settings as the panel. Restart with the same directory to check persistence. Use `bridgecue 19` for a two-officer exchange, `bridgecue 14` for a background remark and `bridgecue 7` for the same urgent take at each pace. Leave a few seconds between triggers. Compare the bridge log against `CrewSpeech play` and listen to the mix.

On a development Mac, the rendered R160 exercise used the R159 script with a fresh Qwen cache, 110% pace and a 30 FPS cap for the test only. All fourteen lines started, eleven by streaming. Median audible gap across five replies was 266 ms. The first cold call took 2.23 s to start. The prepared red alert interrupted the routine report and started in 49 ms. The speech queue never ran dry, but the mixer logged one underrun warning and captured 48.73 seconds of the requested 49. The render averaged 13.5 FPS, so frame time and device stability still need work. A cached two-second warning played in 2.353, 2.000, 1.818, 1.667 and 1.538 seconds across the five settings. Background remarks keep their existing two-second age limit and can be skipped if synthesis is slow.

## R159 bridge conversations

A successful power change can now prompt two officers to speak. Engineering reports the order. The receiving station confirms the feed only when the system has integrity and power actually increased. The reply never claims the shields are raised or a weapon is ready. A diversion, a named transfer and emergency battery power share this path. Tactical handles shields and weapons, helm handles engines, science handles sensors and operations handles life support. The existing station lookup resolves the current officer or acting relief.

Each accepted line has a local turn number. An answer names its parent turn and must come from a different officer. The worker prefers emergencies, then direct speech, then predictions. Within a priority it uses file modification time so generating a reply normally starts after generating the question. Unreal can read ahead while the first officer talks. It checks the parent again before playing an answer and drops an orphan if the question failed, expired or was cut off. Alerts can clear the whole exchange. The log remains immediate, so a canceled spoken confirmation can still be visible.

The new `acknowledgement` act has its own cache identity. Turn numbers never affect the speaker, take or cache. Kokoro gets a short clause interval and a slightly quicker tempo. Qwen gets speaker-specific direction and shorter gaps between clauses. Existing acts retain their prior keys and controls.

### Exercise on the Mac audio device

Use the R158 rendered setup below with an isolated user directory and `exchanges.txt`. Keep `-NoMicrophone`. Replace `-DeterministicAudio -CrewMixClock -CrewMixTest=48 -ini:Engine:[Audio]:UseAudioThread=false` with `-CrewMixDeviceTest -CrewMixTest=49`. Remove `au.nrt.RenderEveryTick 0`. This plays game audio through the normal output device. The opt-in test records only the game's master mix, starting with the first queued line. Read channel count, sample rate and actual sample count from the BridgeMix log entry. The test does not measure physical speaker latency or record other applications.

Cues 19, 21 and 23 queue pairs of lines using copies of the current officers. The signal and steering incident are scripted. The `say` commands pass through the actual order handler and change ship state. On the reference crew, expect five completed exchanges, one interrupted power report, red alert, the impact warning and stand-down. The shield acknowledgement should never play after red alert. Timing can vary with the roster, cache and machine load. Check both mixer underruns and speech buffer warnings before judging a run.

In isolated Mac editor runs at 1280 × 720, the five audible reply gaps had a median of 167 ms with a fresh cache and 210 ms on replay. Frame rates averaged 19.3 and 26.6 FPS respectively. All 14 lines played in each run and red alert interrupted the power report earlier in the fresh run. The speech stream never ran dry. CoreAudio still reported a sample-rate query warning at startup and mixer underruns during both recordings. The fresh mix captured 47.27 seconds out of a requested 49 and the cached mix captured 48.92. These measurements describe the engine mix and do not certify glitch-free device output.

## R158 voices and speaking habits

The officer seed sets a small, repeatable variation in pace, clause spacing and consonant brightness. Species set the baseline. A change of station, mood or take keeps those habits. Warning and readout delivery bypasses the extra variation to protect the timing of urgent calls and groups of digits. The game still chooses the officer and urgency. All model-specific casting and direction stay inside the adapters.

- Kokoro has eight base pairs in each voice pool, with a continuous blend per officer. The shared tempo and pause adjustments feed its phoneme controls. Its existing pitch, presence and resonance settings remain separate.
- Qwen offers Vivian, Sohee, Ryan, Aiden, Dylan and Uncle Fu. It uses natural-language direction plus continuous processing of the audio. Playback rate also shifts pitch slightly. An 80 ms guard keeps the spacing adjustment away from brief consonant closures. The first prefix uses 800 ms of model output, and the worker accepts 690 ms of processed audio so a faster speaker can begin without waiting another generation step.
- The four reference officers keep their base voices. Expanding the pools recasts about half the Qwen male pool and a quarter of Kokoro assignments once. There is no change to save data. Model revisions isolate generated clips. Manually selected audio banks still use exact request keys, so rebuild them to match the new voices.

### Audition and verify

Run the following in this directory with the corresponding environments installed. The first six entries of `casting.json` have the same calm report and the next six have the same warning. Compare entry 4 with 10 and 5 with 11 to hear the new Qwen presets. These example officers only affect the offline audition.

```sh
"$root/.venv/bin/python" -B -m unittest discover
"$root/.venv/bin/python" -B bank.py kokoro "$root" casting.json "$root/auditions/kokoro"
"$root/mlx/bin/python" -B bank.py qwen "$root" casting.json "$root/auditions/qwen"
```

For a rendered drill use the Development editor with an isolated save, the same crew, the Entry map with SlonkGameMode and the flags below. Substitute absolute paths. This runs the bridge and crew with background system generation disabled. Allow wall-clock time for inference. Keep screenshots outside the measured interval because GPU readback can stall the game.

```sh
-game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -ForceRes -NoVSync \
-DisablePython -NoMicrophone -CrewVoiceRoot="<root>" -CrewVoiceModel=qwen \
-DeterministicAudio -CrewMixClock -CrewMixTest=48 -ini:Engine:[Audio]:UseAudioThread=false \
-SlonkScript="<path to rendered-bridge.txt>" \
-ExecCmds="set SlonkGameMode bSpawnStarSystems False,set SlonkGameMode bSpawnShowcaseMoons False,slonk.Land.Erosion 0,r.DynamicGlobalIlluminationMethod 0,r.ReflectionMethod 0,r.MotionBlurQuality 0,r.ScreenPercentage 85,t.MaxFPS 60,au.nrt.RenderEveryTick 0,au.NeverDisableSubmixes 1"
```

Check the ten `CrewSpeech play` events and `Saved/BridgeMix.f32`. Red alert should cut off helm, then the remaining reports should finish. Verify the tactical impact warning and the digits in the science report. Check the profiler CSV under `Saved/Profiling/CSV`. This captures the Unreal mixer with the renderer active. It does not measure hardware audio latency.

On the development Mac with Unreal 5.8 and Metal, the first 48-second Qwen mix had eight live calls with median time to playback of 708 ms and a maximum of 1.36 s. Red alert and stand-down were prepared in advance and started in 84 and 49 ms. After restarting, all ten keys matched and cached playback took a median of 78 ms. Both recordings contained nine complete lines and the intended interruption. No stream starvation was logged.

The profiler averaged 17.3 FPS on the first run and 19.8 FPS on replay at 1280 × 720 with 85% screen percentage. These are two offscreen editor runs with the deterministic mixer. Frame time varied substantially even on replay. Use an interactive run with hardware audio to investigate performance before drawing conclusions about the cost of synthesis.

## R157 speech and intonation interface

Use `-CrewVoiceRoot=<absolute root>` and choose `-CrewVoiceModel=kokoro` (default) or `-CrewVoiceModel=qwen` on an Apple Silicon Mac. The existing `-CrewQwen` flag still works. The explicit model flag wins. Install only the chosen model's environment for live play. If the worker exits or its interpreter is missing, existing cache and bank entries remain playable. Unavailable lines stay in the crew log. No silent change of speaker or model is attempted.

`UCrewSpeech::Speak` still owns scheduling, speaker identity, take rotation and emergency priority. Its final optional `ECrewSpeechAct` argument describes intent. Gameplay may specify a report, question, warning, order, readout or recovery, or leave it on automatic. A warning can interrupt because of its scheduling priority. Changing the delivery by itself never issues an order or changes gameplay.

`speech.plan` turns this into an immutable `Performance`. It keeps the original caption separate from the spoken form. It expands ranks, percentages, registrations and three-digit headings. It then combines the officer’s emotional state and style with the line’s intent to choose an ending, relative tempo, intensity and clause spacing. A pressured officer can slow down for digits. A yes/no question can rise while a factual report falls. The explicit act contributes to the cache key. Automatic delivery keeps the existing seven-field identity so reviewed banks still match.

Kokoro maps the plan to syllable timing, stressed vowels and the final pitch curve. Qwen uses a stock speaker, sampling seed, punctuation and natural-language instructions. Model controls are approximate. The same direction may sound different across speakers and engines. R157 changes the helm preset from Serena to Sohee. Sorek’s impact warning retains the previous speaker, seed and instruction.

### Adding a local model

1. Create a Python module beside `worker.py`. Implement `load(root: Path) -> Adapter`. Load the model once and return a callable taking a `Performance`. Map the stable `voice` to a speaker, map `delivery` to supported controls and render `spoken`. Keep provider-specific changes here. Use `sample_seed` for repeatability when available.
2. Yield one or more nonempty blocks of signed 16-bit little-endian mono PCM at 24 kHz. Resample inside the adapter if necessary. The whole performance must be audible and between 0.2 and 24 seconds. Raise on failure: the text of the exception is what the player and the log are told. If the first block is the whole line, set `whole_line = True` on the callable. Its work is done by then, so the worker keeps the clip even when the game has dropped the request meanwhile. Clean up generators when interrupted. The worker owns queuing, cancellation, validation, partial-file publication and the bounded cache.
3. Register a lower-case model ID in `models.ini` with `Adapter` (module name), `Environment` (virtual environment directory under the voice root), and `Revision` (integer). Use `MacOnly=yes` where required. Use `Banks=versioned` to isolate prepared clips by model and revision. The legacy `Banks=yes` layout shares a flat directory. The virtual environment needs NumPy and the model's dependencies. Run trusted adapters only. Bump the revision after changing weights, speaker mapping or delivery rules. Old cache directories remain separate.
4. Run `python -B -m unittest discover` in the Kokoro environment. `test_speech.py` includes an example third adapter with no model weights. Build a bank with `bank.py <model ID> <voice root> drill.json <output>`. Listen before enabling it. Then run the game with the new ID. New adapters using the existing contract require no changes to the Unreal mixer or gameplay.

### Comparing deliveries

Use the editor recording setup below with `delivery.txt`, `-CrewMixTest=49` and `-ExecCmds="au.nrt.RenderEveryTick 0,au.NeverDisableSubmixes 1"`. Run each model with the same isolated roster. The first two reports have identical captions, voice, mood and take index. The first is a statement and the second a question. Compare the warning, navigation readout and recovery across models. The drill deliberately leaves space after each cue for synthesis. Measure delay from the log and verify the mixer output for truncation.

## What changes

- The officer actually on duty, including a named relief, supplies the identity for station reports. Post-incident watch remarks use their original witness. Incoming transmissions, anonymous reports and private debrief screens remain text. The full bridge log is always immediate.
- Name, home and species deterministically select a voice blend, pitch and rate. Pronouns select an initial voice pool, with a seeded choice for other pronouns. Rank, position, trust and mood never reroll the blend. Two identical profiles can share a voice. No save migration is needed.
- Emergencies take precedence. A clear stand-down or a return to safe limits overrides lingering stress. High stress relative to resolve gives an anxious reading. Low mood or low trust under pressure gives a frustrated one. Recovery lines can sound relieved. Moderate stress adds tension before panic. The remaining lines use the calm reading.
- Strong discipline favors measured phrasing. High empathy favors warmth. Bold or reserved crew can be brisk. Other speakers use a steady delivery. Temperament controls rate, pitch range, pauses and the starting choice for four authored versions of grid advice, securing overdrive and standing down. Both the log and voice get the same wording. Other reports keep the original text.
- The Kokoro adapter extends the pinned ONNX graph in memory. It scales predicted phoneme durations before rounding, uses the resulting alignment to map accents onto acoustic frames, then adjusts the predicted fundamental frequency before harmonic generation. This keeps the original speaker blend across stress levels. High-pressure readings also mix a second rhythm profile into the predictor half of the style vector. The decoder voice and weights on disk are unchanged. Different exports may require different graph connections. The emotion curves are hand-authored and do not use any actor recordings.
- The speech-only pronunciation pass expands rank abbreviations, reads three-digit bearings and registry numbers digit by digit, and applies an editable phonetic lexicon to names and equipment. Edit `PRONUNCIATION` in `prosody.py` for alternate readings. Keep a clean copy of the original report for the bridge log.
- Human, Vulcan, Klingon, Andorian, Tellarite, Orion, Romulan and Caitian profiles alter resonance, pace or articulation. Unlisted species use the neutral treatment. Presets do not change roster generation or assign an accent to a species.
- Each routine line rotates through four takes per person and mood. The sequence restarts on launch. A single urgent reading permits preparing the tactical officer's red alert at startup. Priority stops routine playback and removes stale requests. An inference already running may finish before an uncached warning can be rendered.
- A local process writes 24 kHz mono PCM atomically. Unreal reads audio on a background thread and plays it through the game mixer. The queue holds up to three lines. Stale replies expire after eight seconds, alerts after twelve. Push-to-talk has priority over playback. During automatic listening the crew wait for the captain to finish, and for the answer to a question the ship has asked. An emergency breaks in after three seconds. While a crew member speaks nothing is recognized, and an order begun meanwhile is dropped whole, since the rest of it could be a different order. The strip says so. Listening resumes after 240 ms of quiet, or 700 ms if the captain was heard to begin. This is half duplex and has no acoustic echo cancellation.
- Local request files contain dialogue. The persistent clip cache under `Saved/CrewSpeech/kokoro/5/clips` is bounded to 96 MiB by creation time. Delete the cache with the game closed to forget the audio. Bump the cache version when replacing weights or changing the render recipe.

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
HF_HUB_OFFLINE=1 "$root/mlx/bin/python" bank.py qwen "$root" drill.json --bank Directed
```

The bank builder prints row index, key, render seconds, audio seconds and delivery. Use `--only 21 24 --replace` to regenerate specific rows. Review every take before enabling it. A retry changes the sampling seed. The manifest records expected Qwen speaker assignments as test data. The adapter chooses the voice from each officer’s seed and voice pool. The optional bank must be a trusted subfolder of `Banks` containing 24 kHz mono signed 16-bit little-endian PCM. The filename matches the full runtime request including the stable officer seed, style, species, mood, take and original text. If a clip is missing, has an odd number of bytes or falls outside the 200 ms to 24 second range, the game uses the local worker when available. A different save can have different officers or home worlds, so a new campaign may not hit these entries. A partial bank can change the apparent speaker between lines. Use the bank for scripted comparisons only.

### Replaying the ensemble

Use the same isolated crew save for both runs. Select `-CrewVoiceBank=Local` with `ensemble.txt` and `-CrewMixTest=53 -FPS=32`, or `-CrewVoiceModel=qwen -CrewVoiceBank=Directed` with `ensemble-directed.txt` and `-CrewMixTest=68 -FPS=32`. Use the absolute path to the script. Include `-CrewVoiceRoot` as above and `-game -nullrhi -DeterministicAudio -DisablePython -NoMicrophone -UseFixedTimeStep`. The scripts have the same words and three overlapping responses. The cues differ to fit the performances. Inspect `CrewSpeech play` for `source=bank` and `lane=aside`. A fixed time step is for reviewing cached performances only. Allow the normal worker real time on a cache miss. The synthetic clock does not measure live model latency. The non-realtime mixer can drift from the script clock as frame rate and machine load change. Verify the actual audio as well as the log. Expect 16 direct reports, three asides and one interruption as tactical cuts off helm. An early warning can truncate the end of a report and the mixer may drop an aside when another report is queued.

For the six-delivery comparison, listen to rows 20 through 25 in manifest order. Each uses the same engineer and sentence within that model. On the development Mac, median render times for rows 0 through 15 after model load were about 0.90 s for Kokoro and 3.00 s for Qwen. This was a local audition with varying machine load and different utterance lengths. It measures generation of a whole clip, not time to first audio. Two Qwen comparison takes needed retries for clarity. Keep the bank optional until matching voice identity across spontaneous and prepared dialogue is solved.

## R156 live Qwen on Apple Silicon

Use the separate MLX environment and model from the offline comparison above. Run the Development game with `-CrewVoiceRoot=<absolute root> -CrewQwen`. Qwen needs only `mlx/bin/python`, the packages in `requirements-mlx.txt` and the local `qwen` model folder. The worker runs offline. Leave off `-CrewQwen` for the Kokoro worker. Since R164, Qwen accepts a named bank in its own revision directory. If Qwen fails, the bridge log stays available. The experiment has no Shipping or Windows backend.

The officer seed and voice bank choose one of six stock speakers. Reassignment and promotion keep that speaker. Stress, phrasing and take number can change delivery or sampling. The drill’s four officers have distinct voices. Other rosters can share speakers. These are model presets with no actor recordings. Qwen has its own intonation and does not apply Kokoro’s species filters.

- The worker estimates one gain from the first 800 ms of speech. It processes that prefix and appends later audio from 800 ms model chunks while Unreal plays. Short lines and background remarks can use completed clips. A chunk is a transport unit, never a new utterance.
- A private job ID keeps an interrupted take separate from a later request. Unreal reads only new samples from the active file and continues at the same byte offset when the worker publishes the completed clip. A cancelled or failed generation leaves no partial cache entry.
- Startup prepares the head of tactical’s red alert. Calling red alert predicts the same officer’s next all-clear. Predictions do not change captions, issue orders or advance take rotation. Unrelated speech can preempt a prediction between chunks. Different duty officers or changes in delivery can miss the prediction.
- Completed clips occupy up to 96 MiB under `Saved/CrewSpeech/qwen/8/clips`. They contain dialogue and survive restarts. Clear this folder with the game closed after changing models or voice settings. Change the cache namespace when changing the render recipe.

### Reproducing the live and restart comparison

Run `python -B -m unittest discover` in the Kokoro environment. The protocol tests need no MLX device. For the game exercise use an isolated save directory, a crew on duty and an empty Qwen cache. Use the same directory and crew after quitting. Run `stream.txt` first with `-CrewMixTest=53`, then `replay.txt` with `-CrewMixTest=52`. Both scripts use the same dialogue, with time for initial synthesis in the first run.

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
