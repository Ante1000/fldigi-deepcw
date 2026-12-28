// DeepCW neural CW decoder engine for fldigi.
// Model + algorithm: https://github.com/e04/deepcw-engine (MIT)
// ONNX Runtime is loaded dynamically at run time (onnxruntime.dll / libonnxruntime.so).
#ifndef DEEPCW_H
#define DEEPCW_H

#include <string>
#include <vector>


namespace deepcw {

// per decoded character: posterior of the chosen letter and of its two best alternatives (0 for spaces)
struct charinfo { float conf; char alt1, alt2; float p1, p2; charinfo() : conf(1.f), alt1(0), alt2(0), p1(0.f), p2(0.f) {} };

class engine {
public:
	engine();
	~engine();

	// Load ONNX runtime library, model and metadata json. Returns false and sets err on failure.
	bool load(const std::string &model_path, const std::string &json_path,
	          const std::string &runtime_path, std::string &err);
	bool loaded() const;
	void unload();

	// Feed audio. 'in_rate' is the sample rate of 'buf' (e.g. 8000);
	// 'tone_hz' is the CW tone frequency (waterfall cursor): it is moved to the centre of the model band.
	// 'bw_hz' > 0 band-limits the audio around the tone (ignores neighbouring stations); 0 = no filter.
	void process(const double *buf, int len, int in_rate, double tone_hz, double bw_hz = 0);

	// Fetch decoded text produced so far (non-blocking). Returns false if none.
	bool get_text(std::string &out);
	// same, plus one charinfo per character of 'out' (spaces included)
	bool get_text(std::string &out, std::vector<charinfo> &info);

	// Accuracy/delay trade-off: seconds of look-ahead before text is committed (1..5, default 2).
	void set_delay(int seconds);

	// Noise level multiplier of the input normalisation (0.2..5, default 1 = estimated level).
	void set_noise_scale(double k);
	// Word list for the CTC search (upper case words); weight 0 = off (plain best path), about 1 = normal, larger = stronger preference.
	void set_lexicon(const std::vector<std::string> &words);
	void set_lexicon_weight(double w);
	void set_gate_db(double db);		// weak signal cut-off: dB below the strongest recent signal (0 = off)

	// Estimated signal-to-noise ratio (dB) of the band around the cursor (peak vs. gap power, last 6 s).
	double snr_db() const;

	// Signal-to-noise ratio normalised to a 500 Hz noise bandwidth (dB), averaged over the signal history:
	// no value (returns false) during the first 3 s, then the averaging window grows with the reception time
	// up to 20 s. Updated about once per second.
	bool snr500(double &db, double &window_s) const;
	void snr_reset();	// forget the S/N history (cursor moved to another station)

	// Element S/N (dB, normalised to 500 Hz): mean power while a dot / dash is keyed against the mean power of the gaps between
	// them, over the last 8 s, the window grows (up to 20 s) until at least 12 elements (dots / dashes) are in it. Returns false while
	// there is no valid value (less than 3 s of data, no signal, fewer than 12 elements). Updated once per second.
	bool element_snr(double &db, int &elements, double &window_s) const;

	// Human readable statistics / last error, for the log.
	std::string stats();

	// Reset decoder state, dropping pending audio.
	void reset();

	// Finish decoding of everything fed so far (blocks until done) - used by tests.
	void flush();

private:
	struct impl;
	impl *p;
	engine(const engine &);
	engine &operator=(const engine &);
};

}
#endif
