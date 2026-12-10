// DeepCW neural CW decoder engine for fldigi.
// Model + algorithm: https://github.com/e04/deepcw-engine (MIT)
// ONNX Runtime is loaded dynamically at run time (onnxruntime.dll / libonnxruntime.so).
#ifndef DEEPCW_H
#define DEEPCW_H

#include <string>

namespace deepcw {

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
	// 'tone_hz' is the CW tone frequency: it is shifted into the model band if needed.
	void process(const double *buf, int len, int in_rate, double tone_hz);

	// Fetch decoded text produced so far (non-blocking). Returns false if none.
	bool get_text(std::string &out);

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
