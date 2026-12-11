# Fldigi 4.2.13 + DeepCW

Fork of [fldigi](https://github.com/w1hkj/fldigi) 4.2.13 (source tarball from SourceForge) with an additional CW decoder
based on the [DeepCW](https://github.com/e04/deepcw-engine) neural network (MIT). Windows build includes Hamlib 4.6.2 (static).

* Engine (C++ port of the reference decoder, ONNX Runtime loaded dynamically): `src/deepcw/`
* Enable: *Configure → Modem → CW → Receive → "DeepCW AI decoder"*
* While enabled (CW mode): the status label reads `DeepAI Rx`, the classic-only controls are greyed out,
  the bottom bar shows `BW` (band filter around the cursor, Hz) and `Delay` (seconds, accuracy vs. latency)
  in place of AFC/SQL, and the level indicator shows the S/N of the band around the cursor.
* The waterfall cursor frame shows the DeepAI band (BW) while DeepAI is on.
* Channels (CW viewer): "Auto" next to the squelch slider does not replace the manual setting, it adds a slow correction to it:
  garbage (mostly E/T or invalid patterns) raises it, nothing decoded for 20 s lowers it towards the noise (>= 3 dB).
* DeepAI noise estimate: with the band filter active the noise level is estimated (median) from the pass band only.
* DeepAI is independent of signal level, squelch and the RX speed setting (the model normalises the noise floor itself).
* Files looked up in `<settings folder>/deepcw/` (default `%USERPROFILE%\fldigi-deepcw.files`, changeable with `--config-dir`), `<exe dir>/deepcw/`, `<pkgdatadir>/deepcw/`:
  `model.onnx`, `model.onnx.json`, `onnxruntime.dll` / `libonnxruntime.so`
* Model band 400-1200 Hz: other tones are shifted automatically; audio is resampled 8000 -> 3200 Hz.
* Windows needs the Microsoft Visual C++ 2015-2022 x64 Redistributable (for onnxruntime.dll).
* Diagnostics: stats every 10 s in the Events log; an empty `deepcw/capture.txt` in the settings folder records `capture.wav` (3 min).
* Standalone test: `src/deepcw/deepcw_cli.cxx`.
* Windows installer script: `data/win32/fldigi-deepcw.nsi`.
