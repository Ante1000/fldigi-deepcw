// Test harness: decode a mono 16-bit WAV with the DeepCW engine, feeding audio in small chunks like fldigi does.
// usage: deepcw_cli model.onnx model.onnx.json onnxruntime-lib file.wav [tone_hz]
#include "deepcw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include <stdint.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	if (argc < 5) { fprintf(stderr, "usage: %s model json ortlib wav [tone_hz]\n", argv[0]); return 2; }
	double tone = argc > 5 ? atof(argv[5]) : 800;
	double bw = argc > 6 ? atof(argv[6]) : 0;
	std::ifstream f(argv[4], std::ios::binary);
	std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (d.size() < 44 || memcmp(&d[0], "RIFF", 4)) { fprintf(stderr, "not a wav\n"); return 2; }
	int rate = 0; size_t pos = 12, dpos = 0, dlen = 0;
	while (pos + 8 <= d.size()) {
		uint32_t sz; memcpy(&sz, &d[pos + 4], 4);
		if (!memcmp(&d[pos], "fmt ", 4)) { uint32_t r; memcpy(&r, &d[pos + 12], 4); rate = r; }
		if (!memcmp(&d[pos], "data", 4)) { dpos = pos + 8; dlen = std::min<size_t>(sz, d.size() - dpos); break; }
		pos += 8 + sz + (sz & 1);
	}
	std::vector<double> x(dlen / 2);
	for (size_t i = 0; i < x.size(); i++) { int16_t s; memcpy(&s, &d[dpos + 2 * i], 2); x[i] = s / 32768.0; }
	fprintf(stderr, "%zu samples @ %d Hz, tone %.0f\n", x.size(), rate, tone);

	deepcw::engine e; std::string err;
	if (!e.load(argv[1], argv[2], argv[3], err)) { fprintf(stderr, "load failed: %s\n", err.c_str()); return 1; }
	std::string t;
	if (getenv("DEEPCW_DELAY")) e.set_delay(atoi(getenv("DEEPCW_DELAY")));
	size_t step = 512; unsigned seed = 12345; bool rnd = getenv("RANDCHUNK") != 0;
	for (size_t i = 0; i < x.size(); i += step) {
		if (rnd) { seed = seed * 1103515245u + 12345u; step = 64 + (seed >> 8) % 4000; }
		int n = (int)std::min<size_t>(step, x.size() - i);
		if (getenv("JITTER")) { seed = seed * 1103515245u + 12345u; tone = atof(argv[5]) + (double)((int)((seed >> 8) % 21) - 10); }
		e.process(&x[i], n, rate, tone, bw);
		if (getenv("REALTIME")) usleep((useconds_t)(1e6 * n / rate));
		if (e.get_text(t)) { if (getenv("STAMP")) fprintf(stdout, "[%.1fs]", (double)(i + n) / rate); fputs(t.c_str(), stdout); fflush(stdout); }
	}
	e.flush();
	if (e.get_text(t)) fputs(t.c_str(), stdout);
	fputc('\n', stdout);
	fprintf(stderr, "%s\n", e.stats().c_str());
	return 0;
}
