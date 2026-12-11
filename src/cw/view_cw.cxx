// ----------------------------------------------------------------------------
// view_cw.cxx
//
// (c) 2014  Mauri Niininen, AG1LE
// (c) 2017  Dave Freese, W1HKJ
//
// This file is part of fldigi.
//
// Fldigi is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Fldigi is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with fldigi.  If not, see <http://www.gnu.org/licenses/>.
// ----------------------------------------------------------------------------

// viewpsk is a multi channel psk decoder which allows the parallel processing
// of the complete audio spectrum from 400 to 1150 Hz in equal 25 Hz
// channels.  Each channel is separately decoded and the decoded characters
// passed to the user interface routines for presentation.  The number of
// channels can be up to and including 30.

#include <config.h>

#include <stdlib.h>
#include <stdio.h>
#include <iostream>

#include "cw.h"
#include "view_cw.h"
#include "waterfall.h"
#include "fl_digi.h"
#include <chrono>
#include <cmath>

#include "pskeval.h"
#include "pskcoeff.h"
#include "pskvaricode.h"
#include "misc.h"
#include "configuration.h"
#include "Viewer.h"
#include "qrunner.h"
#include "status.h"
#include "waterfall.h"
#include <vector>
#include <algorithm>
#include <math.h>

extern void viewer_auto_sql_display(double thr);

// Squelch threshold (dB above the noise floor) of the channels: the manual setting (slider) plus,
// when "Auto" is on, a slowly adapting correction vcw_off (never replaces the manual setting)
static double vcw_off = 0.0;
static inline double vcw_squelch()
{
	double t = progStatus.VIEWER_cwsquelch;
	if (progdefaults.CWviewAutoSql) t += vcw_off;
	return t < 3.0 ? 3.0 : (t > 40.0 ? 40.0 : t);
}

// Garbage = noise decoded as morse: mostly E/T (single elements), or many invalid patterns
bool CW_CHANNEL::garbage() const
{
	if (ev_n < 24) return false;
	int et = 0, bad = 0;
	for (int i = 0; i < ev_n; i++) {
		if (ev[i] == 1) et++;
		else if (ev[i] == 2) bad++;
	}
	double n = ev_n;
	// only clear nonsense counts: mostly E/T ("E E T T E"), or E/T together with invalid patterns
	return (et / n >= 0.70) || ((et + bad) / n >= 0.80);
}

// Real text: enough characters, at most 40% E/T, few invalid patterns and at least 6 different characters
bool CW_CHANNEL::good() const
{
	if (ev_n < 12) return false;
	int et = 0, bad = 0;
	unsigned char seen[256] = {0};
	int distinct = 0;
	for (int i = 0; i < ev_n; i++) {
		if (ev[i] == 1) et++;
		else if (ev[i] == 2) bad++;
		unsigned char c = (unsigned char)evc[i];
		if (c && !seen[c]) { seen[c] = 1; distinct++; }
	}
	double n = ev_n;
	return et / n <= 0.40 && bad / n <= 0.20 && distinct >= 6;
}

extern waterfall *wf;

#define CH_SPACING 100
#define VCW_FFT_SIZE 2048 // must be a factor of 2

#define	VCW_DEC_RATIO	16
#define VCW_SAMPLERATE	 8000

// VKWPM conversion factor 
// # samples per dot = VKWPM / wpm
// 30 samples @ 20 wpm
// 15 samples @ 40 wpm
//#define VKWPM			600 // ((12 * VCW_SAMPLERATE/10) / VCW_DEC_RATIO)
#define VKWPM			((12 * VCW_SAMPLERATE/10) / VCW_DEC_RATIO)

enum {READY, NOT_READY};

cMorse *CW_CHANNEL::morse = 0;

CW_CHANNEL::CW_CHANNEL() {
	bitfilter.setLength(10);
	trackingfilter.setLength(16);

	if (!morse) morse = new cMorse;

	VCW_filter = new fftfilt ((CH_SPACING * 0.6) / VCW_SAMPLERATE, VCW_FFT_SIZE);

	smpl_ctr = dec_ctr = 0;
	phi1 = phi2 = 0;
	ev_clear();
	ev_total = 0;
	is_open = false;
	mute = 0;

	}

CW_CHANNEL::~CW_CHANNEL() {
	if (morse) {
		delete morse;
		morse = 0;
	}
	delete VCW_filter;
}

void CW_CHANNEL::init(int _ch, double _freq)
{
	ch_freq = _freq;
	ch = _ch;
	phase = 0.0;
	phase_increment = TWOPI * ch_freq / VCW_SAMPLERATE;
	agc_peak = 0.0;
	sig_avg = 0.5;
	timeout = 0;
	smpl_ctr = 0;
	dec_ctr = 0;
	space_sent = true;
	last_element = 0;
	curr_element = 0;
	bitfilter.reset();
	two_dots = 2 * VKWPM / progdefaults.CWspeed;

	sync_parameters();
}

void CW_CHANNEL::reset()
{
	space_sent = true;
	last_element = 0;
	curr_element = 0;
	decode_str.clear();
	two_dots = 2 * VKWPM / progdefaults.CWspeed;
	bitfilter.reset();
	trackingfilter.reset();
	ev_clear();
}

void CW_CHANNEL::update_tracking(int dur_1, int dur_2)
{
static int min_dot = (VKWPM / 60) / 2;
static int max_dash = 6 * VKWPM / 10;
	if ((dur_1 > dur_2) && (dur_1 > 4 * dur_2)) return;
	if ((dur_2 > dur_1) && (dur_2 > 4 * dur_1)) return;
	if (dur_1 < min_dot || dur_2 < min_dot) return;
	if (dur_2 > max_dash || dur_2 > max_dash) return;

	two_dots = trackingfilter.run((dur_1 + dur_2) / 2);
}

inline int CW_CHANNEL::sample_count(unsigned int earlier, unsigned int later)
{
	return (earlier >= later) ? 0 : (later - earlier);
}

void CW_CHANNEL::sync_parameters()
{
	trackingfilter.reset();
}

enum {KEYDOWN, KEYUP, POST_TONE, QUERY };

int CW_CHANNEL::decode_state(int cw_state)
{
	switch (cw_state) {
		case KEYDOWN:
		{
			if (cw_receive_state == KEYDOWN)
				return NOT_READY;
// first tone in idle state reset audio sample counter
			if (cw_receive_state == KEYUP) {
				smpl_ctr = 0;
				rx_rep_buf.clear();
			}
// save the timestamp
			cw_rr_start_timestamp = smpl_ctr;
// Set state to indicate we are inside a tone.
			cw_receive_state = KEYDOWN;
			return NOT_READY;
			break;
		}
		case KEYUP:
		{
// The receive state is expected to be inside a tone.
			if (cw_receive_state != KEYDOWN)
				return NOT_READY;
// Save the current timestamp
			curr_element = sample_count( cw_rr_start_timestamp, smpl_ctr );
			cw_rr_end_timestamp = smpl_ctr;

// If the tone length is shorter than any noise cancelling
// threshold that has been set, then ignore this tone.
			if (curr_element < two_dots / 10) {
				cw_receive_state = KEYUP;
				return NOT_READY;
			}

// Set up to track speed on dot-dash or dash-dot pairs for this test to
// work, we need a dot dash pair or a dash dot pair to validate timing
// from and force the speed tracking in the right direction.
			if (last_element > 0) update_tracking( last_element, curr_element );

			last_element = curr_element;
// a dot is anything shorter than 2 dot times
			if (curr_element <= two_dots) {
				rx_rep_buf += '.';
			} else {
				rx_rep_buf += '-';
			}
// We just added a representation to the receive buffer.
// If it's full, then reset everything as it is probably noise
			if (rx_rep_buf.length() > MAX_MORSE_ELEMENTS) {
				cw_receive_state = KEYUP;
				rx_rep_buf.clear();
				smpl_ctr = 0;		// reset audio sample counter
				return NOT_READY;
			}
// All is well.  Move to the more normal after-tone state.
			cw_receive_state = POST_TONE;
			return NOT_READY;
			break;
		}
		case QUERY:
		{
// this should be called quite often (faster than inter-character gap) It looks after timing
// key up intervals and determining when a character, a word space, or an error char '*' should be returned.
// READY is returned when there is a printable character. Nothing to do if we are in a tone
			if (cw_receive_state == KEYDOWN)
				return NOT_READY;
// in this call we expect a pointer to a char to be valid
			if (cw_state == KEYDOWN || cw_state == KEYUP) {
// else we had no place to put character...
				cw_receive_state = KEYUP;
				rx_rep_buf.clear();
// reset decoding pointer
				return NOT_READY;
			}
// compute length of silence so far
//			sync_parameters();
			curr_element = sample_count( cw_rr_end_timestamp, smpl_ctr );
// SHORT time since keyup... nothing to do yet
			if (curr_element < two_dots)
				return NOT_READY;
// MEDIUM time since keyup... check for character space
// one shot through this code via receive state logic
			if ((curr_element > two_dots)
				&& (curr_element < 2 * two_dots) ) {
//				&& cw_receive_state == POST_TONE) {

				std::string code = morse->rx_lookup(rx_rep_buf);
				if (code.empty()) {
					ev_add(2);
					decode_str.clear();
					cw_receive_state = KEYUP;
					rx_rep_buf.clear();
					space_sent = false;
					return NOT_READY ;
				}

				decode_str = code;
				cw_receive_state = KEYUP;
				rx_rep_buf.clear();
				space_sent = false;
				return READY;
			}
// LONG time since keyup... check for a word space
			if ((curr_element > 2 * two_dots) && !space_sent) {
				decode_str = " ";
				space_sent = true;
				return READY;
			}
			break;
		}
	}
	return NOT_READY;
}

//bool record = false;
//int  rec_count = 0;

void CW_CHANNEL::detect_tone()
{
	norm_sig = 0;
	CWupper = 0;
	CWlower = 0;

	sig_avg = decayavg(sig_avg, value, 1000);

	if (value > sig_avg)  {
		if (value > agc_peak)
			agc_peak = decayavg(agc_peak, value, 100);
		else
			agc_peak = decayavg(agc_peak, value, 1000); 
	}

	if (!agc_peak) return;

	value /= agc_peak;
	norm_sig = sig_avg / agc_peak;

//	metric = 0.8 * metric;
//	metric += 0.2 * clamp(20*log10(sig_avg / noise_floor) , 0, 40);
	metric = clamp(20*log10(sig_avg / noise_floor) , 0, 40);

	CWupper = norm_sig + 0.1;
	CWlower = norm_sig - 0.1;

	if (mute <= 0 && metric > vcw_squelch()) {
		is_open = true;

		if ((value >= CWupper) && (cw_receive_state != KEYDOWN))
			decode_state(KEYDOWN);
		if ((value < CWlower) && (cw_receive_state == KEYDOWN))
			decode_state(KEYUP);
		if ((decode_state(QUERY) == READY) ) {
			for (size_t n = 0; n < decode_str.length(); n++) {
				char dc = decode_str[n];
				if (dc != ' ') ev_add((dc == 'E' || dc == 'T') ? 1 : 0, dc);
			}
			for (size_t n = 0; n < decode_str.length(); n++)
				REQ(&viewaddchr,
					ch, 
					(int)ch_freq, 
					decode_str[n], (int)MODE_CW);
			// lines with real text (QSO) stay 4x longer than nonsense lines (E E T T Z Z ...)
			timeout = progdefaults.VIEWERtimeout * VCW_SAMPLERATE / WF_BLOCKSIZE * (good() ? 4 : 1);
			decode_str.clear();
			rx_rep_buf.clear();
		}
	} else if (is_open) {
		is_open = false;
		ev_clear();
	}
}

void CW_CHANNEL::rx_process(const double *buf, int len)
{
	cmplx z, *zp;
	int n = 0;

	while (len-- > 0) {

		z = cmplx ( *buf * cos(phase), *buf * sin(phase) );
		buf++;

		phase += phase_increment;
		if (phase > TWOPI) phase -= TWOPI;

		n = VCW_filter->run(z, &zp);

		if (n) {
			for (int i = 0; i < n; i++) {
				if (++dec_ctr < VCW_DEC_RATIO) continue;
				dec_ctr = 0;
				smpl_ctr++;
				value = bitfilter.run(abs(zp[i]));
				detect_tone();
			}
		}
	}
}

//======================================================================
// view_cw
//======================================================================

view_cw::view_cw()
{
	ctrl_samples = 0; quiet_ticks = 0; idle_ticks = 0; last_total = 0; last_rf = wf ? wf->rfcarrier() : 0; rf_freeze_until = 0;
	for (int i = 0; i < VCW_MAXCH; i++) channel[i].reset();

	viewmode = MODE_CW;
}

view_cw::~view_cw()
{
}

void view_cw::init()
{
	nchannels = progdefaults.VIEWERchannels;

	for (int i = 0; i < VCW_MAXCH; i++) {
		channel[i].init(i, 400.0 + CH_SPACING * i);
	}
	for (int i = 0; i < nchannels; i++)
		REQ(&viewclearchannel, i);
}

void view_cw::restart()
{
	for (int i = 0; i < VCW_MAXCH; i++) {
		channel[i].space_sent = true;
		channel[i].last_element = 0;
		channel[i].curr_element = 0;
		channel[i].two_dots = 2 * VKWPM / progdefaults.CWspeed;
	}
	init();
}

void view_cw::clearch(int n)
{
	REQ( &viewclearchannel, n);
	REQ( &viewaddchr, n, (int)NULLFREQ, 0, viewmode);
}

void view_cw::clear()
{
	for (int i = 0; i < VCW_MAXCH; i++) clearch(i);
}

// Automatic squelch correction, called once per second of audio. The manual squelch setting is the base;
// "Auto" only adds a small, slowly changing correction to it:
// - raised (+1 dB per detection, at most +15 dB) ONLY when at least three open channels decode clear nonsense
//   (mostly E/T or invalid patterns) and it is not the spill-over of a stronger neighbour station;
//   ordinary signals, strong or weak, never raise it
// - lowered (1 dB every 15 s, never below 3 dB above the noise floor, counting the manual setting) whenever
//   nothing is decoded and no nonsense appears; not for 60 s after a raise
// - while text is decoded fine, a raised correction relaxes by 1 dB per 60 s
void view_cw::auto_tick()
{
	const double OFF_MAX = 15.0;
	double manual = progStatus.VIEWER_cwsquelch;

	// While the radio is being tuned the viewer sees pieces of many emissions that decode as nonsense
	// (E E T T A E). Freeze the adaptation while the rig frequency changes and for 1000 ms after the last change.
	{
		unsigned long long rf = wf ? wf->rfcarrier() : 0;
		long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
		bool changed = (rf != last_rf);
		last_rf = rf;
		if (changed) rf_freeze_until = now_ms + 1000;
		if (changed || now_ms < rf_freeze_until) {
			for (int n = 0; n < nchannels; n++) channel[n].ev_clear();
			quiet_ticks = 0;
			idle_ticks = 0;
			last_total = 0;
			for (int n = 0; n < nchannels; n++) last_total += channel[n].ev_total;
			REQ(&viewer_auto_sql_display, vcw_off);
			return;
		}
	}
	double eff = manual + vcw_off;
	bool tones_closed = false;
	int gcount = 0;
	int gidx[64];
	long total = 0;
	for (int n = 0; n < nchannels; n++) {
		CW_CHANNEL &c = channel[n];
		total += c.ev_total;
		if (c.mute > 0) c.mute--;
		if (c.is_open) {
			if (c.garbage()) {
				// A station far above the threshold that decodes badly is a decoder problem (speed tracking,
				// ringing), not noise leaking through the squelch: raising the squelch cannot fix that and
				// would only push the correction up because of a real signal. Leave such a channel alone.
				if (c.metric > eff + 8.0) { c.ev_clear(); continue; }
				// a clearly stronger channel within +-2 channels: this is spill-over of that station
				// (keying sidebands / filter skirts), not noise -> keep this channel closed for a while,
				// but do not raise the squelch correction because of it
				bool spill = false;
				for (int k = std::max(0, n - 2); k <= std::min(nchannels - 1, n + 2); k++)
					if (k != n && channel[k].is_open && channel[k].metric > c.metric + 3.0) spill = true;
				if (spill) { c.mute = 30; c.reset(); }
				else if (gcount < 64) gidx[gcount++] = n;	// decided below
			}
		} else if (c.metric > 8.0 && c.metric < eff) {
			tones_closed = true;
		}
	}
	// Nonsense on a single channel is usually a piece of a real call sign / weak signal, not leaking noise.
	// Raise the squelch only when AT LEAST THREE channels produce nonsense at the same time.
	// "at the same time" = within a window of 2 s (this and the previous tick)
	static unsigned long tick_no = 0;
	static unsigned long gtick[VCW_MAXCH];
	tick_no++;
	for (int i = 0; i < gcount; i++) if (gidx[i] < VCW_MAXCH) gtick[gidx[i]] = tick_no;
	int recent = 0;
	for (int n = 0; n < nchannels && n < VCW_MAXCH; n++)
		if (gtick[n] && gtick[n] + 1 >= tick_no) recent++;
	bool garbage_seen = (recent >= 3);
	if (garbage_seen) {
		for (int n = 0; n < nchannels && n < VCW_MAXCH; n++)
			if (gtick[n] && gtick[n] + 1 >= tick_no) { channel[n].reset(); gtick[n] = 0; }
	}
	long delta = total - last_total;
	last_total = total;
	if (garbage_seen) {
		vcw_off = std::min(OFF_MAX, vcw_off + 1.0);
		quiet_ticks = 0;
		idle_ticks = -45;	// no lowering for 60 s after a raise
	} else if (delta > 0) {
		// text is being decoded fine: a raised correction relaxes slowly
		if (idle_ticks > 0) idle_ticks = 0;
		if (vcw_off > 0 && ++quiet_ticks >= 60) {
			quiet_ticks = 0;
			vcw_off = std::max(0.0, vcw_off - 1.0);
		}
	} else {
		// nothing decoded and no nonsense: slowly lower the correction (1 dB per 15 s) down to
		// about 3 dB above the noise floor (manual setting + correction)
		quiet_ticks = 0;
		if (++idle_ticks >= 15) {
			idle_ticks = 0;
			vcw_off -= 1.0;
		}
	}
	if (manual + vcw_off < 3.0) vcw_off = std::ceil(3.0 - manual);
	REQ(&viewer_auto_sql_display, vcw_off);
}

int view_cw::rx_process(const double *buf, int len)
{
	if (nchannels != progdefaults.VIEWERchannels) init();

	double nf = 1e8;
	for (int n = 0; n < nchannels; n++) {
		channel[n].rx_process(buf, len);
		if (nf > channel[n].avg_signal() &&
			channel[n].avg_signal() > 1e-3) nf = channel[n].avg_signal();
		if (channel[n].timeout)
			if (! --channel[n].timeout)
				clearch(n);
	}
	if (nf <= 1e-3) nf = 1e-3;
	for (int n = 0; n < nchannels; n++) channel[n].set_noise_floor(nf);

	if (progdefaults.CWviewAutoSql) {
		ctrl_samples += len;
		if (ctrl_samples >= VCW_SAMPLERATE) {
			ctrl_samples -= VCW_SAMPLERATE;
			auto_tick();
		}
	} else
		vcw_off = 0.0;

	return 0;
}

int view_cw::get_freq(int n)
{
	return (int)channel[n].ch_freq;
}
