// ----------------------------------------------------------------------------
// view_cw.h  --  cw modem
//
// Copyright (C) 2008
//		Dave Freese, W1HKJ
// Modified for CW decoder
// Copyright (C) 2014
//		Mauri Niininen, AG1LE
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

#ifndef _VIEWCW_H
#define _VIEWCW_H

#include <iostream>

#include "complex.h"
#include "modem.h"
#include "globals.h"
#include "filters.h"
#include "fftfilt.h"

#include "morse.h"

#define VCW_MAXCH		30

class view_cw;

struct CW_CHANNEL {

	static cMorse	*morse;

	fftfilt			*VCW_filter; // linear phase finite impulse response bpf
	Cmovavg			bitfilter;
	Cmovavg			trackingfilter;

	int				ch;

	double			phase;
	double			phase_increment;
	double			ch_freq;
	double			agc_peak;
	double			sig_avg;
	double			value;

	double			phi1;
	double			phi2;

	int				smpl_ctr;
	int				dec_ctr;

	cmplx			zout;
	int				timeout;

	std::string		decode_str;

	std::string rx_rep_buf;

	int cw_receive_state;
	int two_dots;

	double		norm_sig;
	double		CWupper;
	double		CWlower;
	double		noise_floor;

	int cw_rr_start_timestamp;
	int cw_rr_end_timestamp;
	int curr_element;
	int last_element;
	int space_sent;

	int clrcount;

	int _ch;
	double metric;

	// content analysis for the automatic squelch: kind of the last decoded events
	// (0 = other character, 1 = E or T, 2 = invalid morse pattern)
	char ev[32];
	int ev_n, ev_pos;
	long ev_total;		// all events since start (activity measure)
	bool is_open;
	int mute;		// seconds left during which the channel is kept closed (spill-over of a strong neighbour)
	char evc[32];		// the decoded characters belonging to ev[] (0 = unknown)
	void ev_add(char kind, char c = 0) { ev_total++; ev[ev_pos] = kind; evc[ev_pos] = c; ev_pos = (ev_pos + 1) & 31; if (ev_n < 32) ev_n++; }
	void ev_clear() { ev_n = 0; ev_pos = 0; }
	bool garbage() const;
	bool good() const;	// looks like real text (QSO): varied letters, not mostly E/T

	double lowerwpm;
	double upperwpm;

	CW_CHANNEL();
	~CW_CHANNEL();

	int cw_lower_limit;
	int cw_upper_limit;

	void	init(int ch, double freq);
	void	update_tracking(int dot, int dash);
	inline	int sample_count(unsigned int earlier, unsigned int later);
	void	sync_parameters();
	void	reset();

	int		decode_state(int cw_event);
	void	detect_tone();
	void 	rx_process(const double *value, int len);

	double	avg_signal() { return sig_avg; }
	double	get_metric() { return metric; }
	void	set_noise_floor(double nf) { noise_floor = nf; }
	double	get_chfreq() { return ch_freq; }

};

#define PEAKS_SIZE 4000

struct PEAKS {
	double 	mx[PEAKS_SIZE];
	double 	mn[PEAKS_SIZE];
	int 	mxpos[PEAKS_SIZE];
	int 	mnpos[PEAKS_SIZE];
	int 	mxcount;
	int		mncount;
};

class view_cw {
private:
	trx_mode	viewmode;

	double		bandwidth;

	int			nchannels;

	// automatic squelch: slow correction of the manual squelch setting (see auto_tick)
	int			ctrl_samples;
	int			quiet_ticks;
	int			idle_ticks;
	long		last_total;
	unsigned long long last_rf;
	long long	rf_freeze_until;
	void		auto_tick();

public:
	CW_CHANNEL	channel[VCW_MAXCH];

	view_cw();
	~view_cw();
	void init();
	void restart();
	void rx_init(){};
	void tx_init(SoundBase *sc){};
	int rx_process(const double *buf, int len);
	int get_freq(int n);

	void clear();
	void clearch(int n);

};

#endif
