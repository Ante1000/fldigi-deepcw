# Fldigi + DeepCW

Fork of [fldigi](https://github.com/w1hkj/fldigi) (upstream 61b97f4) with an additional CW decoder
based on the [DeepCW](https://github.com/e04/deepcw-engine) neural network (MIT).

* Engine (C++ port of the reference decoder, ONNX Runtime loaded dynamically): `src/deepcw/`
* Enable: *Configure → Modem → CW → Receive → "DeepCW AI decoder"*
* Files looked up in `<settings folder>/deepcw/` (default `%USERPROFILE%\fldigi-deepcw.files`, changeable with `--config-dir`), `<exe dir>/deepcw/`, `<pkgdatadir>/deepcw/`:
  `model.onnx`, `model.onnx.json`, `onnxruntime.dll` / `libonnxruntime.so`
* Model band 400-1200 Hz: other tones are shifted automatically; audio is resampled 8000 -> 3200 Hz.
* Windows needs the Microsoft Visual C++ 2015-2022 x64 Redistributable (for onnxruntime.dll).
* Standalone test: `src/deepcw/deepcw_cli.cxx`.
* Windows installer script: `data/win32/fldigi-deepcw.nsi`.
