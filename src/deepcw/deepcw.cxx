// DeepCW neural CW decoder engine for fldigi.
// C++ port of the reference decoder in https://github.com/e04/deepcw-engine
// (examples/python/decode_morse.py, MIT license).

#include "deepcw.h"
// MinGW lacks some of the SAL annotations used by the ONNX Runtime header
#if defined(_WIN32) && !defined(_Frees_ptr_opt_)
#  define _Frees_ptr_opt_
#endif
#include "ort/onnxruntime_c_api.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>
#include <memory>
#include <atomic>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace deepcw {

namespace {

const double NOISE_LEVEL_MIN_RELATIVE_TO_PEAK = 1e-3;
const double NOISE_LEVEL_MIN = 1e-5;
const double MAX_SEGMENT_SECONDS = 12.0;
const double MIN_PENDING_SECONDS = 2.0;
const double STEP_SECONDS = 1.0;
const double STITCH_LEFT_CONTEXT_SECONDS = 4.0;
const double STITCH_FREEZE_GUARD_SECONDS = 2.0;
const double STITCH_LEFT_RAMP_SECONDS = 2.0;
const double STITCH_RIGHT_RAMP_SECONDS = 1.0;
const int    STITCH_DILATION_FRAMES = 1;
const int    WORD_BOUNDARY_BLANK_HOPS = 134;
const double MIN_VIEW_WEIGHT = 1e-3;
const float  UNCOVERED_LOG_PROB = -30.0f;


// ---------------------------------------------------------------- metadata
struct metadata {
	std::vector<std::string> chars;
	int blank_index;
	int sample_rate;
	int fft_length;
	int win_length;
	int hop_length;
	int output_time_stride;
	double min_hz, max_hz;
	int freq_bins;
	double noise_quantile;
	int num_classes;
	std::string input_name, output_name;
	bool normalization_ok;
};

static bool json_find(const std::string &s, const char *key, size_t &pos)
{
	std::string k = std::string("\"") + key + "\"";
	size_t f = s.find(k);
	if (f == std::string::npos) return false;
	f = s.find(':', f + k.size());
	if (f == std::string::npos) return false;
	pos = f + 1;
	return true;
}

static bool json_num(const std::string &s, const char *key, double &v)
{
	size_t p;
	if (!json_find(s, key, p)) return false;
	char *end;
	v = strtod(s.c_str() + p, &end);
	return end != s.c_str() + p;
}

static bool json_str(const std::string &s, const char *key, std::string &v)
{
	size_t p;
	if (!json_find(s, key, p)) return false;
	size_t a = s.find('"', p);
	if (a == std::string::npos) return false;
	size_t b = s.find('"', a + 1);
	if (b == std::string::npos) return false;
	v = s.substr(a + 1, b - a - 1);
	return true;
}

static bool parse_metadata(const std::string &s, metadata &m, std::string &err)
{
	double v;
	size_t p;
	if (!json_find(s, "chars", p)) { err = "metadata: no chars"; return false; }
	size_t a = s.find('[', p), b = s.find(']', a);
	// chars may contain ']' itself only if escaped as a string; our model has none. Parse quoted strings.
	if (a == std::string::npos) { err = "metadata: bad chars"; return false; }
	size_t i = a + 1;
	for (;;) {
		while (i < s.size() && s[i] != '"' && s[i] != ']') i++;
		if (i >= s.size() || s[i] == ']') break;
		i++;
		std::string item;
		while (i < s.size() && s[i] != '"') {
			if (s[i] == '\\' && i + 1 < s.size()) i++;
			item += s[i++];
		}
		i++;
		m.chars.push_back(item);
	}
	(void)b;
#define NUM(field, key, type) if (!json_num(s, key, v)) { err = std::string("metadata: missing ") + key; return false; } m.field = (type)v;
	NUM(blank_index, "blank_index", int)
	NUM(sample_rate, "sample_rate", int)
	NUM(fft_length, "fft_length", int)
	NUM(hop_length, "hop_length", int)
	NUM(min_hz, "spectrogram_min_freq_hz", double)
	NUM(max_hz, "spectrogram_max_freq_hz", double)
	NUM(freq_bins, "spectrogram_frequency_bins", int)
	NUM(num_classes, "num_classes", int)
#undef NUM
	m.win_length = m.fft_length;
	if (json_num(s, "win_length", v)) m.win_length = (int)v;
	m.output_time_stride = json_num(s, "output_time_stride", v) ? (int)v : 1;
	m.noise_quantile = json_num(s, "noise_level_quantile", v) ? v : 0.9;
	if (!json_str(s, "onnx_input_name", m.input_name)) m.input_name = "spectrogram";
	if (!json_str(s, "onnx_output_name", m.output_name)) m.output_name = "log_probs";
	std::string norm;
	json_str(s, "normalization", norm);
	m.normalization_ok = norm.compare(0, 7, "noise_q") == 0 &&
		norm.size() >= 6 && norm.compare(norm.size() - 6, 6, "_log1p") == 0;
	if (!m.normalization_ok) { err = "metadata: unsupported normalization '" + norm + "'"; return false; }
	if (m.win_length != m.fft_length) { err = "metadata: win_length != fft_length unsupported"; return false; }
	if ((m.fft_length & (m.fft_length - 1)) != 0) { err = "metadata: fft_length not power of 2"; return false; }
	if ((int)m.chars.size() + 1 > m.num_classes && (int)m.chars.size() > m.num_classes) { err = "metadata: chars/classes mismatch"; return false; }
	return true;
}

// ---------------------------------------------------------------- FFT / spectrogram
static void fft(std::vector<std::complex<float> > &x)
{
	const size_t n = x.size();
	for (size_t i = 1, j = 0; i < n; i++) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(x[i], x[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		double ang = -2.0 * M_PI / (double)len;
		std::complex<float> wl((float)cos(ang), (float)sin(ang));
		for (size_t i = 0; i < n; i += len) {
			std::complex<double> w(1.0, 0.0);
			std::complex<double> wld(cos(ang), sin(ang));
			for (size_t k = 0; k < len / 2; k++) {
				std::complex<float> wf((float)w.real(), (float)w.imag());
				std::complex<float> u = x[i + k], v = x[i + k + len / 2] * wf;
				x[i + k] = u + v;
				x[i + k + len / 2] = u - v;
				w *= wld;
			}
		}
		(void)wl;
	}
}

static int reflect_index(int i, int n)
{
	// numpy 'reflect' padding (edge not repeated)
	if (n == 1) return 0;
	int period = 2 * (n - 1);
	i %= period;
	if (i < 0) i += period;
	return i < n ? i : period - i;
}

// returns frames*bins row-major spectrogram (normalized); frames set. false if audio too short.
static bool audio_to_spectrogram(const float *audio, int len, const metadata &m,
                                 std::vector<float> &out, int &frames, int nb_lo, int nb_hi, int norm_mode, double noise_scale,
                                 double gate_db = 0.0, double *peak_ref = 0)
{
	const int N = m.fft_length, hop = m.hop_length;
	if (len < N) return false;
	const double bin_hz = (double)m.sample_rate / N;
	const int start_bin = (int)ceil(m.min_hz / bin_hz);
	const int stop_bin = (int)floor(m.max_hz / bin_hz) + 1;
	const int bins = stop_bin - start_bin;
	if (bins != m.freq_bins) return false;

	const int pad = N / 2;
	const int plen = len + 2 * pad;
	frames = 1 + (plen - N) / hop;
	out.assign((size_t)frames * bins, 0.f);

	std::vector<float> window(N);
	for (int i = 0; i < N; i++) window[i] = (float)(0.5 - 0.5 * cos(2.0 * M_PI * i / N)); // periodic hann

	std::vector<std::complex<float> > buf(N);
	for (int f = 0; f < frames; f++) {
		int s = f * hop;
		for (int i = 0; i < N; i++) {
			int idx = reflect_index(s + i - pad, len);
			buf[i] = std::complex<float>(audio[idx] * window[i], 0.f);
		}
		fft(buf);
		for (int b = 0; b < bins; b++)
			out[(size_t)f * bins + b] = std::abs(buf[start_bin + b]);
	}

	// normalise: noise level estimated from quantile (Rayleigh), then log1p
	if (norm_mode == 1 && nb_lo >= 0 && nb_hi >= nb_lo && nb_hi < bins && (nb_hi - nb_lo + 1) < bins) {
		// band-limited input: the model was trained on full-band noise, so estimate the noise level from the
		// pass band only (median, robust against the keyed tone) instead of from the whole (mostly empty) band
		std::vector<float> inb;
		inb.reserve((size_t)frames * (nb_hi - nb_lo + 1));
		for (int f = 0; f < frames; f++)
			for (int b = nb_lo; b <= nb_hi; b++) inb.push_back(out[(size_t)f * bins + b]);
		std::nth_element(inb.begin(), inb.begin() + inb.size() / 2, inb.end());
		double noise = std::max(noise_scale * (double)inb[inb.size() / 2] / sqrt(2.0 * log(2.0)), 1e-5);
		float pk = *std::max_element(out.begin(), out.end());
		noise = std::max(noise, (double)pk * NOISE_LEVEL_MIN_RELATIVE_TO_PEAK);
		// weak signal cut-off: a frame whose strongest in-band bin is more than gate_db below the strongest signal seen recently
		// (this window and the last seconds before it) is flattened to the noise level, so weak ghost pulses (echo, a distant
		// second station on the same tone, receiver noise bursts) are not read as dots. 0 = off.
		if (gate_db > 0.5) {
			std::vector<float> fpk((size_t)frames, 0.f);
			for (int f = 0; f < frames; f++) {
				float v = 0;
				for (int b = nb_lo; b <= nb_hi; b++) v = std::max(v, out[(size_t)f * bins + b]);
				fpk[(size_t)f] = v;
			}
			std::vector<float> srt(fpk);
			size_t qi = srt.size() * 97 / 100;
			std::nth_element(srt.begin(), srt.begin() + qi, srt.end());
			double ref = std::max((double)srt[qi], peak_ref ? *peak_ref : 0.0);
			// the reference is only meaningful when a real signal is present (well above the noise)
			if (ref > noise * 6.0) {
				const double thr = ref * pow(10.0, -gate_db / 20.0);
				const float flat = (float)(noise * 1.2);
				for (int f = 0; f < frames; f++) {
					if ((double)fpk[(size_t)f] >= thr) continue;
					for (int b = 0; b < bins; b++) { float &o = out[(size_t)f * bins + b]; if (o > flat) o = flat; }
				}
			}
			if (peak_ref) *peak_ref = std::max(ref * 0.93, (double)srt[qi]);	// forgets slowly (about 10 s half-life at 1 window per second)
		}
		for (size_t i = 0; i < out.size(); i++)
			out[i] = (float)log1p((double)out[i] / (float)noise);
		return true;
	}
	std::vector<float> sorted(out);
	size_t qi = (size_t)floor(m.noise_quantile * (double)(sorted.size() - 1));
	std::nth_element(sorted.begin(), sorted.begin() + qi, sorted.end());
	float qv = sorted[qi];
	float peak = *std::max_element(out.begin(), out.end());
	double rayleigh = sqrt(-2.0 * log(1.0 - m.noise_quantile));
	// the noise multiplier is also used here (a band filter as wide as the model band, e.g. 1000 Hz, ends up in this branch)
	double noise = std::max(std::max((double)qv / rayleigh * noise_scale, (double)peak * NOISE_LEVEL_MIN_RELATIVE_TO_PEAK), NOISE_LEVEL_MIN);
	for (size_t i = 0; i < out.size(); i++)
		out[i] = (float)log1p((double)out[i] / (float)noise);
	return true;
}

// ---------------------------------------------------------------- element S/N
// fine: band power per 10 ms block. Elements = runs of at least 30 ms above the middle (geometric) between the noise level
// (15 % quantile) and the signal level (92 % quantile). S/N = (mean power in the elements - mean power in the gaps) / mean gap power,
// the first / last blocks next to every edge are not counted (switching ramps), normalised to a 500 Hz noise bandwidth.
static bool element_snr_eval(const std::vector<float> &v, double ebw, double &db, int &n_el)
{
	const size_t m = v.size();
	if (m < 300) return false;
	std::vector<float> s(m);
	for (size_t i = 0; i < m; i++) {
		size_t a = i ? i - 1 : 0, b = i + 1 < m ? i + 1 : m - 1;
		s[i] = (v[a] + v[i] + v[b]) / 3.f;
	}
	std::vector<float> q(s);
	size_t lo = m * 15 / 100, hi = m * 92 / 100;
	std::nth_element(q.begin(), q.begin() + lo, q.end());
	double noise = std::max(1e-18, (double)q[lo]);
	std::nth_element(q.begin(), q.begin() + hi, q.end());
	double sig = (double)q[hi];
	if (sig < noise * 2.0) return false;				// less than 3 dB: no keyed signal
	const double thr = sqrt(noise * sig);
	std::vector<char> on(m);
	for (size_t i = 0; i < m; i++) on[i] = (double)s[i] > thr;
	// elements: runs of >= 3 blocks; shorter runs are noise spikes (dropped to "gap" but also excluded from the gap mean)
	std::vector<char> cls(m, 0);						// 0 = gap, 1 = element, 2 = excluded
	int n = 0;
	for (size_t i = 0; i < m; ) {
		size_t j = i;
		while (j < m && on[j] == on[i]) j++;
		size_t len = j - i;
		if (on[i]) {
			if (len >= 3) {
				n++;
				for (size_t k = i + 1; k + 1 < j; k++) cls[k] = 1;
				cls[i] = 2; cls[j - 1] = 2;
			} else for (size_t k = i; k < j; k++) cls[k] = 2;
		} else if (len >= 3) {
			for (size_t k = i + 1; k + 1 < j; k++) cls[k] = 0;
			cls[i] = 2; cls[j - 1] = 2;
		} else for (size_t k = i; k < j; k++) cls[k] = 2;
		i = j;
	}
	double pon = 0, poff = 0; size_t non = 0, noff = 0;
	for (size_t i = 0; i < m; i++) {
		if (cls[i] == 1) { pon += v[i]; non++; }
		else if (cls[i] == 0 && !on[i]) { poff += v[i]; noff++; }
	}
	if (non < 10 || noff < 20) return false;
	pon /= (double)non; poff = std::max(1e-18, poff / (double)noff);
	double lin = std::max(pon - poff, poff * 1e-3) / (poff * (500.0 / std::max(10.0, ebw)));
	db = 10 * log10(lin);
	n_el = n;
	return true;
}

static bool element_snr_calc(const std::deque<float> &fine, double ebw, double &db, int &n_el, double &win_s)
{
	const size_t N = fine.size();
	if (N < 300) return false;
	for (double w = 8.0; w <= 20.01; w += 4.0) {
		size_t m = std::min(N, (size_t)(w * 100.0));
		std::vector<float> v(fine.end() - (long)m, fine.end());
		double d = 0; int n = 0;
		if (element_snr_eval(v, ebw, d, n) && n >= 12) { db = d; n_el = n; win_s = (double)m / 100.0; return true; }
		if (m == N) break;
	}
	return false;
}


// ---------------------------------------------------------------- lexicon (word list) for the CTC search
// The beam search below prefers readings that spell words of the word list (abbreviations, ham words, names ...): where two
// readings of one letter are nearly as probable, the one that makes a known word wins. Call signs and reports get a smaller
// bonus; everything else is not penalised. Weight 0 switches it off (plain best-path decoding).
struct lexicon {
	std::vector<std::string> words;		// sorted
	bool has(const std::string &w) const { return std::binary_search(words.begin(), words.end(), w); }
	bool prefix(const std::string &p) const
	{
		std::vector<std::string>::const_iterator it = std::lower_bound(words.begin(), words.end(), p);
		return it != words.end() && it->compare(0, p.size(), p) == 0;
	}
};
std::mutex g_lex_mx;
std::shared_ptr<const lexicon> g_lex;
std::atomic<double> g_lex_w(getenv("DEEPCW_LEX") ? atof(getenv("DEEPCW_LEX")) : 0.0);

// shape of a call sign: 1-3 characters, one digit, 1-4 letters (the prefix with a digit already counts as one)
bool call_shape(const std::string &w)
{
	if (w.size() < 4 || w.size() > 7) return false;
	size_t d = std::string::npos;
	for (size_t i = 0; i < w.size(); i++) if (w[i] >= '0' && w[i] <= '9') { if (d != std::string::npos && i != d + 1) return false; d = i; }
	if (d == std::string::npos || d == 0 || d + 1 >= w.size()) return false;
	for (size_t i = d + 1; i < w.size(); i++) if (w[i] < 'A' || w[i] > 'Z') return false;
	return true;
}
// bonus (nats) of a finished word
double word_bonus(const lexicon &lx, const std::string &w)
{
	if (w.size() < 2) return (w == "K" || w == "R") ? 0.5 : 0.0;
	if (lx.has(w)) return 2.0;
	if (call_shape(w)) return 1.0;
	return 0.0;
}

// ---------------------------------------------------------------- stitcher
struct span { int ch; int start, end; };

struct lane_text { std::string text; bool prepend_space; std::vector<charinfo> info; };

static float smoothstep(double v)
{
	double t = std::min(1.0, std::max(0.0, v));
	return (float)(t * t * (3.0 - 2.0 * t));
}

static void log_softmax_row(float *v, int n)
{
	float peak = v[0];
	for (int i = 1; i < n; i++) peak = std::max(peak, v[i]);
	double sum = 0;
	for (int i = 0; i < n; i++) sum += exp((double)v[i] - peak);
	float lse = peak + (float)log(sum);
	for (int i = 0; i < n; i++) v[i] -= lse;
}

class stitcher {
public:
	explicit stitcher(const metadata &md) : m(md)
	{
		class_count = m.num_classes;
		blank = m.blank_index;
		space_index = -1;
		for (size_t i = 0; i < m.chars.size(); i++) if (m.chars[i] == " ") space_index = (int)i;
		hop = m.hop_length * m.output_time_stride;
		fps = (double)m.sample_rate / hop;
		max_segment_samples = (int)(MAX_SEGMENT_SECONDS * m.sample_rate);
		left_context_frames = (int)floor(STITCH_LEFT_CONTEXT_SECONDS * m.sample_rate / hop + 0.5);
		freeze_guard_frames = (int)floor(STITCH_FREEZE_GUARD_SECONDS * m.sample_rate / hop + 0.5);
		word_boundary_frames = (WORD_BOUNDARY_BLANK_HOPS + m.output_time_stride - 1) / m.output_time_stride;
		reset();
	}

	void reset()
	{
		row_base = 0; sums.clear(); weights.clear();
		covered_end = frozen_end = committed_end = 0;
		prev_symbol = 0; blank_frames = 0; has_committed = false; word_tail.clear();
	}

	// Text is committed once it is 'sec' seconds old (1..4): longer = fewer word-space errors, more delay.
	void set_delay_seconds(int sec)
	{
		sec = std::max(1, std::min(6, sec));
		freeze_guard_frames = (int)floor(sec * m.sample_rate / (double)hop + 0.5);
		// the delay plus the left context must fit the 12 s model window (6 s delay: 6 s context)
		left_context_frames = (int)floor(std::min((double)sec + 2.0, MAX_SEGMENT_SECONDS - sec) * m.sample_rate / (double)hop + 0.5);
	}
	int hop_length() const { return hop; }
	int max_seg_samples() const { return max_segment_samples; }
	int context_start_frame() const { return std::max(0, frozen_end - left_context_frames); }
	int window_start_frame(long end_sample) const
	{
		long a = (long)ceil((double)(end_sample - max_segment_samples) / hop);
		return (int)std::max((long)context_start_frame(), a);
	}

	void add_window(int start_frame, std::vector<float> &logits, int frame_count, bool is_final)
	{
		if (frame_count <= 0) {
			if (is_final) frozen_end = covered_end;
			return;
		}
		int end_frame = start_frame + frame_count;
		ensure_rows(end_frame);
		// log_softmax + dilation (max over +-radius, blank kept)
		const int C = class_count;
		for (int f = 0; f < frame_count; f++) log_softmax_row(&logits[(size_t)f * C], C);
		std::vector<float> dil((size_t)frame_count * C);
		for (int f = 0; f < frame_count; f++) {
			for (int c = 0; c < C; c++) {
				float mx = -std::numeric_limits<float>::infinity();
				for (int o = -STITCH_DILATION_FRAMES; o <= STITCH_DILATION_FRAMES; o++) {
					int g = f + o;
					if (g < 0 || g >= frame_count) continue;
					mx = std::max(mx, logits[(size_t)g * C + c]);
				}
				dil[(size_t)f * C + c] = mx;
			}
			dil[(size_t)f * C + blank] = logits[(size_t)f * C + blank];
			log_softmax_row(&dil[(size_t)f * C], C);
		}
		for (int f = std::max(0, frozen_end - start_frame); f < frame_count; f++) {
			double left = (start_frame == 0) ? 1e30 : f / fps;
			double right = is_final ? 1e30 : (frame_count - 1 - f) / fps;
			float w = (float)std::max(MIN_VIEW_WEIGHT,
				(double)smoothstep(left / STITCH_LEFT_RAMP_SECONDS) * smoothstep(right / STITCH_RIGHT_RAMP_SECONDS));
			size_t row = (size_t)(start_frame + f - row_base);
			for (int c = 0; c < C; c++) sums[row * C + c] += w * dil[(size_t)f * C + c];
			weights[row] += w;
		}
		covered_end = std::max(covered_end, end_frame);
		if (is_final) frozen_end = covered_end;
		else frozen_end = std::max(frozen_end, end_frame - freeze_guard_frames);
	}

	// returns committed text (may be empty)
	bool take(bool final, lane_text &committed)
	{
		int start_frame = committed_end;
		if (covered_end - start_frame <= 0) return false;

		bool starts_word = !has_committed || prev_symbol == 2;
		std::vector<span> spans;
		std::vector<int> argmax;
		std::vector<float> sc = read_scores(start_frame, covered_end);
		decode_ctc_greedy(sc, spans, argmax);
		for (size_t i = 0; i < spans.size(); i++) { spans[i].start += start_frame; spans[i].end += start_frame; }

		double commit_limit = final ? 1e30 : (double)frozen_end;
		size_t committed_count = 0;
		for (size_t i = 0; i < spans.size(); i++) {
			if ((double)(spans[i].end + 1) >= commit_limit) break;
			if (!is_space(spans[i].ch)) committed_count = i + 1;
		}

		bool got = false;
		if (committed_count > 0) {
			std::vector<span> head(spans.begin(), spans.begin() + committed_count);
			committed = to_lane_text(head, starts_word, sc, start_frame);
			if (committed.prepend_space) word_tail.clear();
			for (size_t q = 0; q < committed.text.size(); q++) { if (committed.text[q] == ' ') word_tail.clear(); else if (word_tail.size() < 30) word_tail += committed.text[q]; }
			has_committed = true;
			committed_end = spans[committed_count - 1].end + 1;
			prev_symbol = 1;
			blank_frames = 0;
			got = true;
		}

		double next_start = 1e30;
		for (size_t i = committed_count; i < spans.size(); i++)
			if (!is_space(spans[i].ch)) { next_start = spans[i].start; break; }
		double lim = std::min(final ? (double)covered_end : (double)frozen_end, next_start) - 1;
		int release_end = (int)lim;
		int ps = prev_symbol, bf = blank_frames;
		int frame = committed_end;
		while (frame < release_end) {
			if (argmax[frame - start_frame] == space_index) { ps = 2; bf = 0; word_tail.clear(); }
			else bf++;
			frame++;
		}
		if (release_end > committed_end) {
			prev_symbol = ps; blank_frames = bf;
			committed_end = release_end;
		}
		drop_rows_before(committed_end);
		return got;
	}

private:
	bool is_space(int ch) const { return ch >= 0 && ch < (int)m.chars.size() && m.chars[ch] == " "; }

	// confidence of a committed character and its two best alternatives: the highest posterior of each class
	// over the frames of the span (scores are log probabilities, row 0 = frame 'base')
	charinfo make_info(const span &sp, const std::vector<float> &sc, int base) const
	{
		const int C = class_count;
		charinfo ci; ci.conf = 0; ci.alt1 = ci.alt2 = 0; ci.p1 = ci.p2 = 0;
		int n = (int)(sc.size() / C);
		int f0 = std::max(0, sp.start - base), f1 = std::min(n - 1, sp.end - base);
		if (f1 < f0) return ci;
		std::vector<float> best(C, 0.f);
		for (int f = f0; f <= f1; f++)
			for (int c = 0; c < C; c++) {
				float p = (float)exp((double)sc[(size_t)f * C + c]);
				if (p > best[c]) best[c] = p;
			}
		ci.conf = best[sp.ch];
		for (int c = 0; c < C && c < (int)m.chars.size(); c++) {
			if (c == blank || c == sp.ch || is_space(c)) continue;
			if (best[c] > ci.p1) { ci.alt2 = ci.alt1; ci.p2 = ci.p1; ci.alt1 = m.chars[c][0]; ci.p1 = best[c]; }
			else if (best[c] > ci.p2) { ci.alt2 = m.chars[c][0]; ci.p2 = best[c]; }
		}
		return ci;
	}

	lane_text to_lane_text(const std::vector<span> &spans, bool prepend, const std::vector<float> &sc, int base)
	{
		lane_text r; r.prepend_space = prepend;
		bool pending = false, has_out = false;
		for (size_t i = 0; i < spans.size(); i++) {
			if (is_space(spans[i].ch)) {
				if (!has_out) r.prepend_space = true; else pending = true;
				continue;
			}
			if (pending) { r.text += ' '; r.info.push_back(charinfo()); pending = false; }
			r.text += m.chars[spans[i].ch];
			r.info.push_back(make_info(spans[i], sc, base));
			has_out = true;
		}
		return r;
	}

	void decode_ctc_greedy(const std::vector<float> &scores, std::vector<span> &spans, std::vector<int> &argmax)
	{
		const int C = class_count;
		int frame_count = (int)(scores.size() / C);
		argmax.resize(frame_count);
		for (int f = 0; f < frame_count; f++) {
			int best = 0;
			for (int c = 1; c < C; c++) if (scores[(size_t)f * C + c] > scores[(size_t)f * C + best]) best = c;
			argmax[f] = best;
		}
		std::vector<int> idx(argmax);
		{
			std::shared_ptr<const lexicon> lx;
			{ std::lock_guard<std::mutex> g(g_lex_mx); lx = g_lex; }
			const double lw = g_lex_w.load();
			if (lw > 0 && lx && !lx->words.empty()) { std::vector<int> bidx; if (beam_decode(scores, bidx, *lx, lw)) idx = bidx; }
		}
		if (space_index >= 0) {
			int previous = (prev_symbol == 1) ? -2 : (prev_symbol == 2 ? space_index : -1);
			int f = 0;
			while (f < frame_count) {
				if (idx[f] != blank) { previous = idx[f]; f++; continue; }
				int run_start = f;
				while (f < frame_count && idx[f] == blank) f++;
				int following = f < frame_count ? idx[f] : -1;
				int run_length = f - run_start + (run_start == 0 ? blank_frames : 0);
				if (run_length >= word_boundary_frames && previous != -1 && previous != space_index &&
				    following >= 0 && following != space_index)
					for (int k = run_start; k < f; k++) idx[k] = space_index;
			}
		}
		int previous_index = -1;
		int active = -1;
		for (int f = 0; f < frame_count; f++) {
			int index = idx[f];
			if (index == blank) { previous_index = -1; active = -1; continue; }
			if (index == previous_index) { if (active >= 0) spans[active].end = f; continue; }
			previous_index = index;
			if (index >= (int)m.chars.size()) { active = -1; continue; }
			span s; s.ch = index; s.start = s.end = f;
			spans.push_back(s);
			active = (int)spans.size() - 1;
		}
	}


	// ---- best-path decoding with a word list: a beam of hypotheses (CTC label paths); finished words of the list and the
	// prefixes of them earn a bonus. Returns the label of every frame (blank / character / space), like the arg-max path.
	struct hyp {
		float score; int parent, label, last, blank_run;
		std::string txt;			// characters of the current word (the committed part first)
		bool in_word_boundary_ok;		// a non-space character has been output before
		std::string key;
	};
	bool beam_decode(const std::vector<float> &scores, std::vector<int> &idx, const lexicon &lx, double w)
	{
		const int C = class_count;
		const int F = (int)(scores.size() / C);
		idx.assign(F, blank);
		if (F == 0) return true;
		const int BEAM = 16;
		hyp h0;
		h0.score = 0; h0.parent = -1; h0.label = blank;
		h0.last = (prev_symbol == 1) ? -2 : (prev_symbol == 2 ? space_index : -1);
		h0.blank_run = blank_frames;
		h0.txt = word_tail;
		h0.in_word_boundary_ok = (prev_symbol == 1);
		std::vector<std::vector<std::pair<int, int> > > bp((size_t)F);	// per frame: (parent index, label) of the beam entries
		std::vector<hyp> cur(1, h0), nxt;
		for (int f = 0; f < F; f++) {
			const float *lp = &scores[(size_t)f * C];
			// the characters worth trying: the best ones, not much less probable than the best
			int cand[5], nc = 0;
			float bestc = -1e30f;
			for (int c = 0; c < C; c++) if (c != blank && c < (int)m.chars.size() && lp[c] > bestc) bestc = lp[c];
			for (int k = 0; k < 4; k++) {
				int bi = -1; float bv = -1e30f;
				for (int c = 0; c < C; c++) {
					if (c == blank || c >= (int)m.chars.size()) continue;
					bool used = false; for (int q = 0; q < nc; q++) if (cand[q] == c) used = true;
					if (!used && lp[c] > bv) { bv = lp[c]; bi = c; }
				}
				if (bi < 0 || bv < bestc - 5.0f || bv < -9.0f) break;
				cand[nc++] = bi;
			}
			nxt.clear();
			std::vector<std::pair<int, int> > parents;
			for (size_t hi = 0; hi < cur.size(); hi++) {
				const hyp &h = cur[hi];
				// blank
				{
					hyp n = h; n.score = h.score + lp[blank]; n.label = blank; n.last = blank; n.blank_run = h.blank_run + 1;
					n.parent = (int)hi; nxt.push_back(n);
				}
				for (int q = 0; q < nc; q++) {
					const int c = cand[q];
					hyp n = h; n.parent = (int)hi; n.label = c; n.score = h.score + lp[c];
					if (c == h.last) {		// the same character goes on
						n.blank_run = 0; nxt.push_back(n); continue;
					}
					n.last = c; 
					const bool sp = is_space(c);
					if (sp) {
						if (h.txt.empty() && !h.in_word_boundary_ok) { n.blank_run = 0; nxt.push_back(n); continue; }
						n.score += (float)(w * word_bonus(lx, h.txt));
						n.txt.clear(); n.in_word_boundary_ok = false; n.blank_run = 0;
						nxt.push_back(n); continue;
					}
					// a new character; after a long blank the word has ended
					if (h.blank_run >= word_boundary_frames && h.in_word_boundary_ok && !h.txt.empty()) {
						n.score += (float)(w * word_bonus(lx, h.txt));
						n.txt.clear();
					}
					n.txt += m.chars[c];
					n.in_word_boundary_ok = true; n.blank_run = 0;
					if (lx.prefix(n.txt)) n.score += (float)(w * 0.3);
					nxt.push_back(n);
				}
			}
			// merge equal hypotheses (same word, same state) and keep the best BEAM of them
			for (size_t i = 0; i < nxt.size(); i++) {
				nxt[i].key = nxt[i].txt; nxt[i].key += (char)(nxt[i].last + 3); nxt[i].key += (char)std::min(nxt[i].blank_run, word_boundary_frames + 1);
				nxt[i].key += (char)(nxt[i].in_word_boundary_ok ? 1 : 0);
			}
			std::sort(nxt.begin(), nxt.end(), [](const hyp &a, const hyp &b) { return a.score > b.score; });
			cur.clear();
			std::vector<std::string> seen;
			for (size_t i = 0; i < nxt.size() && (int)cur.size() < BEAM; i++) {
				bool dup = false;
				for (size_t q = 0; q < seen.size(); q++) if (seen[q] == nxt[i].key) { dup = true; break; }
				if (dup) continue;
				seen.push_back(nxt[i].key);
				cur.push_back(nxt[i]);
			}
			bp[f].resize(cur.size());
			for (size_t i = 0; i < cur.size(); i++) bp[f][i] = std::make_pair(cur[i].parent, cur[i].label);
			for (size_t i = 0; i < cur.size(); i++) cur[i].parent = (int)i;	// parent index of the next frame: this beam entry
			// (the next frame's hypotheses take 'parent' = index in 'cur')
		}
		int best = 0;
		for (size_t i = 1; i < cur.size(); i++) if (cur[i].score > cur[best].score) best = (int)i;
		int bi = best;
		for (int f = F - 1; f >= 0; f--) { idx[f] = bp[f][bi].second; bi = bp[f][bi].first; if (bi < 0) bi = 0; }
		return true;
	}

	std::vector<float> read_scores(int start_frame, int end_frame)
	{
		const int C = class_count;
		int n = end_frame - start_frame;
		std::vector<float> scores((size_t)n * C, UNCOVERED_LOG_PROB);
		for (int f = 0; f < n; f++) scores[(size_t)f * C + blank] = 0.f;
		for (int f = 0; f < n; f++) {
			size_t row = (size_t)(start_frame + f - row_base);
			if (row < weights.size() && weights[row] > 0)
				for (int c = 0; c < C; c++) scores[(size_t)f * C + c] = sums[row * C + c] / weights[row];
		}
		return scores;
	}

	void ensure_rows(int end_frame)
	{
		long missing = (long)end_frame - row_base - (long)weights.size();
		if (missing <= 0) return;
		sums.resize(sums.size() + (size_t)missing * class_count, 0.f);
		weights.resize(weights.size() + (size_t)missing, 0.f);
	}

	void drop_rows_before(int frame)
	{
		long drop = std::min((long)frame - row_base, (long)weights.size());
		if (drop <= 0) return;
		sums.erase(sums.begin(), sums.begin() + (size_t)drop * class_count);
		weights.erase(weights.begin(), weights.begin() + drop);
		row_base += (int)drop;
	}

	const metadata &m;
	int class_count, blank, space_index, hop;
	double fps;
	int max_segment_samples, left_context_frames, freeze_guard_frames, word_boundary_frames;
	int row_base;
	std::vector<float> sums, weights;
	int covered_end, frozen_end, committed_end;
	int prev_symbol;			// 0 none, 1 char, 2 space
	int blank_frames;
	bool has_committed;
	std::string word_tail;		// letters of the word that is not finished yet (committed part)
};

// ---------------------------------------------------------------- ONNX runtime (dynamic)
struct ort_lib {
#ifdef _WIN32
	HMODULE h;
#else
	void *h;
#endif
	const OrtApi *api;
	ort_lib() : h(0), api(0) {}
};

#ifdef _WIN32
typedef wchar_t ort_char;
static std::basic_string<ort_char> to_ort_path(const std::string &s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, 0, 0);
	std::wstring w(n > 0 ? n - 1 : 0, L'\0');
	if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
	return w;
}
#else
typedef char ort_char;
static std::basic_string<ort_char> to_ort_path(const std::string &s) { return s; }
#endif

} // anonymous namespace

// ================================================================ engine impl
struct engine::impl {
	ort_lib lib;
	OrtEnv *env;
	OrtSession *session;
	OrtMemoryInfo *meminfo;
	metadata md;
	stitcher *st;
	bool is_loaded;

	// input conditioning (tone shift + resampler)
	double in_phase;
	std::vector<double> hist, histq;	// mixed (I/Q) input history for the resampler
	std::vector<double> zi, zq;		// resampled complex baseband history (for the band filter)
	std::vector<double> taps;		// band filter (lowpass) taps @ model rate
	double taps_bw;				// bandwidth the taps were designed for
	long kout;				// output sample counter (phase of the 800 Hz re-modulation)
	double out_pos;				// next output sample position (in hist index units)
	long hist_base;				// absolute index of hist[0]
	int cur_in_rate;

	// statistics (diagnostics)
	std::atomic<long> st_windows, st_fail, st_chars, st_in_samples;
	std::atomic<double> st_ms, st_in_rms, st_band_rms, st_snr_db, st_snr500, st_snr500_win;
	std::atomic<bool> snr500_ok, snr_reset_req;
	int snr500_cnt;
	double blk_acc; int blk_n; std::deque<float> blk_ring, blk_long;	// band power per 50 ms block (S/N estimate)
	double fine_acc; int fine_n, el_cnt; std::deque<float> fine;		// band power per 10 ms block (element S/N)
	std::atomic<bool> el_ok; double st_el_db, st_el_win; int st_el_n;
	std::string last_err;
	std::atomic<int> delay_req;
	std::atomic<int> nb_lo, nb_hi;	// pass band (spectrogram bins) used for the noise estimate
	int norm_mode;
	std::atomic<double> noise_scale_a;
	std::atomic<double> gate_db_a;
	double peak_ref;
	double noise_scale;
	int cur_delay;
	std::atomic<bool> reset_req;

	// shared audio buffer @ model rate
	std::mutex mtx;
	std::condition_variable cv;
	std::vector<float> audio;
	long audio_base;			// absolute sample index of audio[0]
	long total_samples;
	long next_end;
	bool stop, final_req, idle;
	std::deque<std::string> out_text;
	std::deque<std::vector<charinfo> > out_info;
	bool transcript_nonempty;
	std::thread worker;
	unsigned generation;

	impl() : env(0), session(0), meminfo(0), st(0), is_loaded(false), in_phase(0), out_pos(0), hist_base(0),
		cur_in_rate(0), taps_bw(-1), kout(0), audio_base(0), total_samples(0), next_end(0), stop(false), final_req(false), idle(true),
		transcript_nonempty(false), generation(0)
	{
		st_windows = 0; st_fail = 0; st_chars = 0; st_in_samples = 0;
		st_ms = 0; st_in_rms = 0; st_band_rms = 0; st_snr_db = 0; st_snr500 = 0; st_snr500_win = 0; snr500_ok = false; snr_reset_req = false; snr500_cnt = 0; nb_lo = -1; nb_hi = -1; noise_scale_a = getenv("DEEPCW_NK") ? atof(getenv("DEEPCW_NK")) : 1.0; gate_db_a = getenv("DEEPCW_GATE") ? atof(getenv("DEEPCW_GATE")) : 0.0; peak_ref = 0.0; noise_scale = 1.0; norm_mode = getenv("DEEPCW_NORM") ? atoi(getenv("DEEPCW_NORM")) : 1; blk_acc = 0; blk_n = 0; fine_acc = 0; fine_n = 0; el_cnt = 0; el_ok = false; st_el_db = 0; st_el_win = 0; st_el_n = 0; delay_req = 0; reset_req = false; cur_delay = 1;
	}

	void reset_locked()
	{
		audio.clear(); audio_base = 0; total_samples = 0;
		next_end = (long)(MIN_PENDING_SECONDS * md.sample_rate);
		hist.clear(); histq.clear(); zi.clear(); zq.clear(); kout = 0; hist_base = 0; out_pos = 0; in_phase = 0;
		reset_req = true;			// the worker thread resets the stitcher state itself
		out_text.clear(); out_info.clear();
		generation++;
	}

	bool run_model(const std::vector<float> &spec, int frames, std::vector<float> &logits, int &out_frames)
	{
		const OrtApi *a = lib.api;
		int64_t shape[4] = { 1, 1, frames, md.freq_bins };
		OrtValue *in = 0, *out = 0;
		if (a->CreateTensorWithDataAsOrtValue(meminfo, (void *)spec.data(), spec.size() * sizeof(float),
				shape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in)) return false;
		const char *in_names[1] = { md.input_name.c_str() };
		const char *out_names[1] = { md.output_name.c_str() };
		OrtStatus *s = a->Run(session, 0, in_names, &in, 1, out_names, 1, &out);
		a->ReleaseValue(in);
		if (s) {
			{ std::lock_guard<std::mutex> g(mtx); last_err = std::string("Run: ") + a->GetErrorMessage(s); }
			a->ReleaseStatus(s);
			return false;
		}
		float *data = 0;
		a->GetTensorMutableData(out, (void **)&data);
		OrtTensorTypeAndShapeInfo *info = 0;
		a->GetTensorTypeAndShape(out, &info);
		size_t nd = 0;
		a->GetDimensionsCount(info, &nd);
		std::vector<int64_t> dims(nd);
		a->GetDimensions(info, dims.data(), nd);
		a->ReleaseTensorTypeAndShapeInfo(info);
		// layout: [batch, time, class]
		int T = nd >= 2 ? (int)dims[nd - 2] : 0;
		int C = nd >= 1 ? (int)dims[nd - 1] : 0;
		bool ok = (C == md.num_classes);
		if (ok) { out_frames = T; logits.assign(data, data + (size_t)T * C); }
		a->ReleaseValue(out);
		return ok;
	}

	// run one window; audio window copied by caller
	void run_window(const std::vector<float> &win, int start_frame, bool is_final)
	{
		std::vector<float> spec, logits;
		int frames = 0, T = 0;
		noise_scale = noise_scale_a;
		if (!audio_to_spectrogram(win.data(), (int)win.size(), md, spec, frames, nb_lo, nb_hi, norm_mode, noise_scale, gate_db_a, &peak_ref)) {
			if (is_final) st->add_window(start_frame, logits, 0, true);
			return;
		}
		std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
		if (!run_model(spec, frames, logits, T)) { st_fail++; return; }
		st_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		st_windows++;
		st->add_window(start_frame, logits, T, is_final);
		lane_text lt;
		if (st->take(is_final, lt) && !lt.text.empty()) {
			bool pre = lt.prepend_space && transcript_nonempty;
			std::string t = (pre ? " " : "") + lt.text;
			if (pre) lt.info.insert(lt.info.begin(), charinfo());
			transcript_nonempty = true;
			st_chars += (long)t.size();
			std::lock_guard<std::mutex> g(mtx);
			out_text.push_back(t);
			out_info.push_back(lt.info);
		}
	}

	void worker_loop()
	{
		std::unique_lock<std::mutex> lk(mtx);
		for (;;) {
			cv.wait(lk, [&] { return stop || final_req || total_samples >= next_end; });
			if (stop) return;
			if (int w = delay_req.exchange(0)) st->set_delay_seconds(w);
			if (reset_req.exchange(false)) { st->reset(); transcript_nonempty = false; peak_ref = 0.0; }
			unsigned gen = generation;
			bool is_final_pass = false;
			long end_sample;
			if (total_samples >= next_end) {
				end_sample = next_end;
				next_end += (long)(STEP_SECONDS * md.sample_rate);
			} else {
				// finalize: loop windows until we reach the end of audio
				is_final_pass = true;
				end_sample = total_samples;
			}
			int start_frame;
			long start_sample, ws;
			std::vector<float> win;
			if (!is_final_pass) {
				start_frame = st->window_start_frame(end_sample);
			} else {
				start_frame = st->context_start_frame();
				end_sample = std::min(total_samples, (long)start_frame * st->hop_length() + st->max_seg_samples());
			}
			bool last = is_final_pass && end_sample >= total_samples;
			start_sample = (long)start_frame * st->hop_length();
			ws = start_sample - audio_base;
			if (ws < 0) ws = 0;
			long we = end_sample - audio_base;
			if (we > (long)audio.size()) we = (long)audio.size();
			if (we > ws) win.assign(audio.begin() + ws, audio.begin() + we);
			idle = false;
			lk.unlock();
			run_window(win, start_frame, last);
			lk.lock();
			if (gen == generation) {
				// drop audio that can no longer be used
				long keep_from = (long)st->context_start_frame() * st->hop_length();
				if (keep_from > audio_base) {
					long drop = std::min(keep_from - audio_base, (long)audio.size());
					audio.erase(audio.begin(), audio.begin() + drop);
					audio_base += drop;
				}
			}
			if (last) { final_req = false; }
			if (!final_req && total_samples < next_end) idle = true;
			cv.notify_all();
		}
	}

	void start() { stop = false; worker = std::thread(&impl::worker_loop, this); }
	void shutdown()
	{
		if (worker.joinable()) {
			{ std::lock_guard<std::mutex> g(mtx); stop = true; }
			cv.notify_all();
			worker.join();
		}
	}
};

engine::engine() : p(new impl) {}
engine::~engine() { unload(); delete p; }

bool engine::loaded() const { return p->is_loaded; }

void engine::unload()
{
	if (!p->is_loaded) return;
	p->shutdown();
	const OrtApi *a = p->lib.api;
	if (p->session) a->ReleaseSession(p->session);
	if (p->meminfo) a->ReleaseMemoryInfo(p->meminfo);
	if (p->env) a->ReleaseEnv(p->env);
	p->session = 0; p->meminfo = 0; p->env = 0;
	delete p->st; p->st = 0;
	// keep library mapped (safe: other ORT threads may linger)
	p->is_loaded = false;
}

bool engine::load(const std::string &model_path, const std::string &json_path,
                  const std::string &runtime_path, std::string &err)
{
	unload();
	std::ifstream jf(json_path.c_str(), std::ios::binary);
	if (!jf) { err = "cannot open " + json_path; return false; }
	std::stringstream ss; ss << jf.rdbuf();
	p->md = metadata();
	if (!parse_metadata(ss.str(), p->md, err)) return false;

	if (!p->lib.h) {
#ifdef _WIN32
		std::basic_string<ort_char> rp = to_ort_path(runtime_path);
		p->lib.h = LoadLibraryExW(rp.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!p->lib.h) {
			err = "cannot load " + runtime_path + " (error " + std::to_string((int)GetLastError()) +
			      "). onnxruntime.dll needs the Microsoft Visual C++ 2015-2022 x64 Redistributable.";
			return false;
		}
		typedef const OrtApiBase *(ORT_API_CALL *getbase_t)(void);
		getbase_t gb = (getbase_t)GetProcAddress(p->lib.h, "OrtGetApiBase");
#else
		p->lib.h = dlopen(runtime_path.c_str(), RTLD_NOW | RTLD_LOCAL);
		if (!p->lib.h) { err = std::string("cannot load ") + runtime_path + ": " + dlerror(); return false; }
		typedef const OrtApiBase *(*getbase_t)(void);
		getbase_t gb = (getbase_t)dlsym(p->lib.h, "OrtGetApiBase");
#endif
		if (!gb) { err = "OrtGetApiBase not found in " + runtime_path; return false; }
		p->lib.api = gb()->GetApi(ORT_API_VERSION);
		if (!p->lib.api) { err = "ONNX Runtime too old (need API v" + std::to_string(ORT_API_VERSION) + ")"; return false; }
	}
	const OrtApi *a = p->lib.api;
	OrtStatus *s;
	if ((s = a->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "deepcw", &p->env))) { err = a->GetErrorMessage(s); a->ReleaseStatus(s); return false; }
	OrtSessionOptions *so = 0;
	a->CreateSessionOptions(&so);
	a->SetIntraOpNumThreads(so, 2);
	a->SetSessionGraphOptimizationLevel(so, ORT_ENABLE_ALL);
	std::basic_string<ort_char> mp = to_ort_path(model_path);
	s = a->CreateSession(p->env, mp.c_str(), so, &p->session);
	a->ReleaseSessionOptions(so);
	if (s) { err = a->GetErrorMessage(s); a->ReleaseStatus(s); a->ReleaseEnv(p->env); p->env = 0; p->session = 0; return false; }
	a->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &p->meminfo);
	p->st = new stitcher(p->md);
	p->is_loaded = true;
	{
		std::lock_guard<std::mutex> g(p->mtx);
		p->final_req = false;
		p->reset_locked();
	}
	p->start();
	return true;
}

void engine::set_delay(int seconds)
{
	if (!p->is_loaded) return;
	seconds = std::max(1, std::min(6, seconds));
	if (p->cur_delay != seconds) {
		p->cur_delay = seconds;
		p->delay_req = seconds;
		p->cv.notify_all();
	}
}

void engine::set_lexicon(const std::vector<std::string> &w)
{
	std::shared_ptr<lexicon> lx(new lexicon);
	lx->words = w;
	std::sort(lx->words.begin(), lx->words.end());
	lx->words.erase(std::unique(lx->words.begin(), lx->words.end()), lx->words.end());
	std::lock_guard<std::mutex> g(g_lex_mx);
	g_lex = lx;
}
void engine::set_lexicon_weight(double w) { g_lex_w = w < 0 ? 0 : (w > 6 ? 6 : w); }
void engine::set_gate_db(double db) { p->gate_db_a = db < 0 ? 0 : (db > 40 ? 40 : db); }
void engine::set_noise_scale(double k) { p->noise_scale_a = k < 0.1 ? 0.1 : (k > 6 ? 6 : k); }

double engine::snr_db() const { return p->st_snr_db; }

bool engine::element_snr(double &db, int &elements, double &window_s) const
{
	if (!p->el_ok) return false;
	db = p->st_el_db; elements = p->st_el_n; window_s = p->st_el_win;
	return true;
}

bool engine::snr500(double &db, double &window_s) const
{
	if (!p->snr500_ok) return false;
	db = p->st_snr500;
	window_s = p->st_snr500_win;
	return true;
}

void engine::snr_reset() { p->snr_reset_req = true; }

std::string engine::stats()
{
	char b[256];
	std::string e;
	{ std::lock_guard<std::mutex> g(p->mtx); e = p->last_err; }
	snprintf(b, sizeof(b), "in %.0f s, level %.1f dBFS (band %.1f dBFS, S/N %.1f dB), windows %ld (last %.0f ms), failures %ld, chars %ld%s%s",
		(double)p->st_in_samples / std::max(1, p->cur_in_rate),
		20 * log10(std::max(1e-9, (double)p->st_in_rms)), 20 * log10(std::max(1e-9, (double)p->st_band_rms)), (double)p->st_snr_db,
		(long)p->st_windows, (double)p->st_ms, (long)p->st_fail, (long)p->st_chars,
		e.empty() ? "" : ", last error: ", e.c_str());
	return b;
}

void engine::reset()
{
	if (!p->is_loaded) return;
	std::unique_lock<std::mutex> lk(p->mtx);
	p->reset_locked();
}

void engine::process(const double *buf, int len, int in_rate, double tone_hz, double bw_hz)
{
	if (!p->is_loaded || len <= 0 || in_rate <= 0) return;
	impl &d = *p;
	const double out_rate = d.md.sample_rate;

	if (d.cur_in_rate != in_rate) {
		d.hist.clear(); d.histq.clear(); d.hist_base = 0; d.out_pos = 0; d.cur_in_rate = in_rate;
	}

	// 1. complex mix: move the tone (waterfall cursor) to DC. A complex mixer has no mirror image,
	//    so a station on the other side of the cursor cannot fold into the pass band.
	size_t first = d.hist.size();
	d.hist.resize(first + len);
	d.histq.resize(first + len);
	const double inc = 2.0 * M_PI * tone_hz / in_rate;
	{
		double ss = 0;
		for (int i = 0; i < len; i++) ss += buf[i] * buf[i];
		double r = sqrt(ss / len);
		d.st_in_rms = 0.9 * (double)d.st_in_rms + 0.1 * r;
		d.st_in_samples += len;
	}
	for (int i = 0; i < len; i++) {
		d.hist[first + i]  = buf[i] * cos(d.in_phase);
		d.histq[first + i] = -buf[i] * sin(d.in_phase);
		d.in_phase += inc;
		if (d.in_phase > 2 * M_PI) d.in_phase -= 2 * M_PI;
	}

	// 2. windowed-sinc resampler in_rate -> out_rate on I and Q (cutoff 0.43*out_rate)
	const double ratio = (double)in_rate / out_rate;
	const double fc = std::min(0.5, 0.43 * out_rate / in_rate);
	const int L = 24;
	for (;;) {
		long c0 = (long)floor(d.out_pos);
		if (c0 + L + 1 >= (long)d.hist.size()) break;
		double ai = 0, aq = 0;
		for (long k = c0 - L + 1; k <= c0 + L; k++) {
			if (k < 0) continue;
			double x = (double)k - d.out_pos;
			double sinc = fabs(x) < 1e-9 ? 1.0 : sin(2 * M_PI * fc * x) / (2 * M_PI * fc * x);
			double w = 2 * fc * sinc * (0.5 + 0.5 * cos(M_PI * x / L));
			ai += d.hist[k] * w;
			aq += d.histq[k] * w;
		}
		d.zi.push_back(ai);
		d.zq.push_back(aq);
		d.out_pos += ratio;
	}
	long trim = (long)floor(d.out_pos) - L - 2;
	if (trim > 0) {
		d.hist.erase(d.hist.begin(), d.hist.begin() + trim);
		d.histq.erase(d.histq.begin(), d.histq.begin() + trim);
		d.out_pos -= trim;
		d.hist_base += trim;
	}

	// 3. band filter around the cursor (complex baseband lowpass, +-bw/2), then re-modulate to the
	//    centre of the model band: real output y[k] = Re{ z[k] * exp(j*2*pi*800/3200*k) }
	const double mid = 0.5 * (d.md.min_hz + d.md.max_hz);
	const bool filt = bw_hz > 0 && bw_hz < out_rate * 0.9;
	if (filt && fabs(d.taps_bw - bw_hz) > 0.5) {
		double fcut = 0.5 * bw_hz / out_rate;			// cycles/sample
		int N = (int)(3.5 * out_rate / std::max(40.0, 0.5 * bw_hz)) | 1;	// transition ~ bw/2 (Blackman)
		N = std::min(std::max(N, 31), 801);
		d.taps.assign(N, 0.0);
		double sum = 0;
		for (int i = 0; i < N; i++) {
			double x = i - (N - 1) / 2.0;
			double sinc = fabs(x) < 1e-9 ? 2 * fcut : sin(2 * M_PI * fcut * x) / (M_PI * x);
			double w = 0.42 - 0.5 * cos(2 * M_PI * i / (N - 1)) + 0.08 * cos(4 * M_PI * i / (N - 1));
			d.taps[i] = sinc * w;
			sum += d.taps[i];
		}
		for (int i = 0; i < N; i++) d.taps[i] /= sum;
		d.taps_bw = bw_hz;
	}
	{
		const double bin_hz = out_rate / d.md.fft_length;
		int lo = 0, hi = d.md.freq_bins - 1;
		if (filt) {
			lo = (int)floor((mid - 0.5 * bw_hz - d.md.min_hz) / bin_hz);
			hi = (int)ceil((mid + 0.5 * bw_hz - d.md.min_hz) / bin_hz);
			lo = std::max(lo, 0); hi = std::min(hi, d.md.freq_bins - 1);
		}
		d.nb_lo = lo; d.nb_hi = hi;
	}
	const int NT = filt ? (int)d.taps.size() : 1;
	std::vector<float> produced;
	static const double TWO_PI = 2.0 * M_PI;
	// zi/zq hold [older history (up to NT-1 samples) | new samples]; kout counts samples already output
	size_t older = (size_t)std::min<long>(d.kout, NT - 1);
	for (size_t n = older; n < d.zi.size(); n++, d.kout++) {
		double yi, yq;
		if (filt) {
			yi = yq = 0;
			for (int t = 0; t < NT; t++) {
				long idx = (long)n - t;
				if (idx < 0) break;
				yi += d.taps[t] * d.zi[idx];
				yq += d.taps[t] * d.zq[idx];
			}
		} else { yi = d.zi[n]; yq = d.zq[n]; }
		d.blk_acc += yi * yi + yq * yq;
		d.fine_acc += yi * yi + yq * yq;
		if (++d.fine_n >= (int)(out_rate * 0.01)) {
			d.fine.push_back((float)(d.fine_acc / d.fine_n));
			d.fine_acc = 0; d.fine_n = 0;
			if (d.fine.size() > 2000) d.fine.pop_front();	// last 20 s
			if (++d.el_cnt >= 100) {	// once per second
				d.el_cnt = 0;
				double ebw = filt ? bw_hz : (d.md.max_hz - d.md.min_hz);
				double db = 0, win = 0; int n = 0;
				if (element_snr_calc(d.fine, ebw, db, n, win)) { d.st_el_db = db; d.st_el_n = n; d.st_el_win = win; d.el_ok = true; }
				else d.el_ok = false;
			}
		}
		if (++d.blk_n >= (int)(out_rate * 0.05)) {
			if (d.snr_reset_req.exchange(false)) { d.blk_ring.clear(); d.blk_long.clear(); d.snr500_ok = false; d.snr500_cnt = 0; d.fine.clear(); d.el_ok = false; d.el_cnt = 0; }
			d.blk_ring.push_back((float)(d.blk_acc / d.blk_n));
			if (d.blk_ring.size() > 120) d.blk_ring.pop_front();	// last 6 s
			d.blk_long.push_back((float)(d.blk_acc / d.blk_n));
			if (d.blk_long.size() > 400) d.blk_long.pop_front();	// last 20 s
			if (d.blk_long.size() >= 60 && ++d.snr500_cnt >= 20) {	// from 3 s of data, once per second
				d.snr500_cnt = 0;
				std::vector<float> v(d.blk_long.begin(), d.blk_long.end());
				size_t lo = v.size() * 15 / 100, hi = v.size() * 90 / 100;
				std::nth_element(v.begin(), v.begin() + lo, v.end());
				double noise = std::max(1e-18, (double)v[lo]);
				std::nth_element(v.begin(), v.begin() + hi, v.end());
				double sig = (double)v[hi];
				// (signal + noise) / noise -> signal / noise, then scale the noise to a 500 Hz bandwidth
				double ebw = filt ? bw_hz : (d.md.max_hz - d.md.min_hz);
				double lin = std::max(sig - noise, noise * 1e-3) / (noise * (500.0 / std::max(10.0, ebw)));
				d.st_snr500 = 10 * log10(lin);
				d.st_snr500_win = v.size() * 0.05;
				d.snr500_ok = true;
			}
			d.blk_acc = 0; d.blk_n = 0;
			if (d.blk_ring.size() >= 40) {
				std::vector<float> v(d.blk_ring.begin(), d.blk_ring.end());
				size_t lo = v.size() * 15 / 100, hi = v.size() * 90 / 100;
				std::nth_element(v.begin(), v.begin() + lo, v.end());
				float noise = v[lo];
				std::nth_element(v.begin(), v.begin() + hi, v.end());
				float sig = v[hi];
				double snr = 10 * log10(std::max(1e-18, (double)sig) / std::max(1e-18, (double)noise));
				d.st_snr_db = 0.8 * (double)d.st_snr_db + 0.2 * snr;
			}
		}
		double ph = TWO_PI * mid / out_rate * (double)(d.kout % (long)(out_rate * 4));	// keep the phase small
		produced.push_back((float)(2.0 * (yi * cos(ph) - yq * sin(ph))));
	}
	if ((long)d.zi.size() > NT - 1) {
		size_t drop = d.zi.size() - (size_t)(NT - 1);
		d.zi.erase(d.zi.begin(), d.zi.begin() + drop);
		d.zq.erase(d.zq.begin(), d.zq.begin() + drop);
	}
	if (produced.empty()) return;
	{
		double ss = 0;
		for (size_t i = 0; i < produced.size(); i++) ss += (double)produced[i] * produced[i];
		d.st_band_rms = 0.9 * (double)d.st_band_rms + 0.1 * sqrt(ss / produced.size());
	}

	{
		std::lock_guard<std::mutex> g(d.mtx);
		d.audio.insert(d.audio.end(), produced.begin(), produced.end());
		d.total_samples += (long)produced.size();
	}
	d.cv.notify_all();
}

bool engine::get_text(std::string &out)
{
	std::vector<charinfo> dummy;
	return get_text(out, dummy);
}

bool engine::get_text(std::string &out, std::vector<charinfo> &info)
{
	std::lock_guard<std::mutex> g(p->mtx);
	if (p->out_text.empty()) return false;
	out.clear(); info.clear();
	while (!p->out_text.empty()) {
		out += p->out_text.front(); p->out_text.pop_front();
		std::vector<charinfo> &v = p->out_info.front();
		info.insert(info.end(), v.begin(), v.end());
		p->out_info.pop_front();
	}
	return true;
}

void engine::flush()
{
	if (!p->is_loaded) return;
	std::unique_lock<std::mutex> lk(p->mtx);
	p->final_req = true;
	p->cv.notify_all();
	p->cv.wait(lk, [&] { return p->idle && !p->final_req; });
}

} // namespace deepcw
