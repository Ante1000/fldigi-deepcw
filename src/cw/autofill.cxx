#include <config.h>

#include <string>
#include <atomic>
#include <vector>
#include <set>
#include <mutex>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <regex>

#include "autofill.h"
#include "callid.h"
#include "spacefix.h"
#include "names.h"
#include "dxcc.h"
#include "configuration.h"
#include "waterfall.h"
#include "modem.h"
#include "trx.h"
#include "fl_digi.h"
#include "qrunner.h"

extern waterfall *wf;

namespace autofill {

static std::mutex mx;
static bool en = false;
static bool have_ref = false;		// a signal has been received since the last clear
static double ref_f = 0;		// cursor + VFO of that signal
static long long hold_until = 0;	// QSY button: ignore frequency changes until then ...
static bool rebase = false;		// ... and take the new frequency as reference afterwards
static std::string buf;			// received text (upper case)
static std::vector<callid::cc> binfo;	// per character of 'buf': confidence + alternatives (conf < 0: not known)
static std::string w_call, w_name, w_qth, w_rst, w_loc;	// what has been written to the fields
static bool snr_reset_flag = false;
static int locked = 0;			// fields edited by the operator (mask like upd::mask): left alone

static long long now_ms()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

static double cur_f()
{
	double a = active_modem ? active_modem->get_freq() : 0;
	double rf = wf ? (double)wf->rfcarrier() : 0;
	if (rf <= 0) return a;			// no CAT: only the cursor frequency counts
	return (wf->USB() ? rf + a : rf - a);
}

int s_units(double snr, int &plus)
{
	plus = 0;
	snr += 7.5 + progdefaults.CWsmeterCal;	// built-in compensation + user calibration (Configure / Modem / CW, default 0)
	if (snr < 0) return 1;
	if (snr < 30.0) {
		int n = 1 + (int)(snr / 3.75);
		return n > 8 ? 8 : n;
	}
	double p = (snr - 30.0) / 15.0 * 60.0;
	plus = (int)(p + 0.5);
	if (plus > 60) plus = 60;
	return 9;
}

std::string s_text(double snr)
{
	int plus;
	int n = s_units(snr, plus);
	char b[16];
	if (n < 9) snprintf(b, sizeof(b), "S%d", n);
	else if (plus > 0) snprintf(b, sizeof(b), "S9+%d", plus);
	else snprintf(b, sizeof(b), "S9");
	return b;
}

std::string rst_for(double snr)
{
	int plus;
	int n = s_units(snr, plus);
	if (n < 4) n = 4;
	char b[8];
	snprintf(b, sizeof(b), "5%d9", n);
	return b;
}

// ---------------------------------------------------------------------------------------------
// text analysis

static bool is_call(const std::string &w)
{
	return callid::is_call_rx(w);	// BASE, BASE/SUFFIX or PREFIX/BASE; RX text only: prefixes that never appear are rejected
}

// Maidenhead locator: AA00 or AA00aa (field letters A-R, subsquare letters A-X)
static bool is_loc(const std::string &w)
{
	if (w.size() != 4 && w.size() != 6) return false;
	if (w[0] < 'A' || w[0] > 'R' || w[1] < 'A' || w[1] > 'R') return false;
	if (!isdigit((unsigned char)w[2]) || !isdigit((unsigned char)w[3])) return false;
	if (w.size() == 6 && (w[4] < 'A' || w[4] > 'X' || w[5] < 'A' || w[5] > 'X')) return false;
	return true;
}

static bool is_word(const std::string &w, size_t lo, size_t hi)
{
	if (w.size() < lo || w.size() > hi) return false;
	static const std::set<std::string> stop = {
		"IS", "ES", "AND", "THE", "HR", "HERE", "MY", "UR", "RST", "QTH", "NAME", "OP", "OPERATOR", "DE",
		"CQ", "PSE", "PLS", "K", "KN", "BK", "AR", "SK", "TNX", "TKS", "FB", "ANT", "RIG", "WX", "PWR",
		"TEMP", "QSL", "QRZ", "TEST", "RPT", "AGE", "HW", "CPY", "GM", "GA", "GE", "GN", "CUL", "TU", "VY",
		"WID", "WITH", "IN", "AT", "NR", "SRI", "SORRY", "QRM", "QRN", "QSB", "QRP", "QRO"
	};
	if (stop.count(w)) return false;
	for (size_t i = 0; i < w.size(); i++)
		if (w[i] < 'A' || w[i] > 'Z') return false;
	return true;
}

static std::vector<std::string> split(const std::string &s)
{
	std::vector<std::string> v;
	std::string cur;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == ' ') { if (!cur.empty()) { v.push_back(cur); cur.clear(); } }
		else cur += s[i];
	}
	if (!cur.empty()) v.push_back(cur);
	return v;
}

struct upd { int mask; std::string call, name, qth, rst, loc; };

// ui glue lives in fl_digi.cxx
static void post(const upd &u)
{
	REQ(&autofill_ui_apply, u.mask, new std::string(u.call), new std::string(u.name),
		new std::string(u.qth), new std::string(u.rst), new std::string(u.loc));
}

// my own call sign, also with /P /M ... or a prefix: never taken for the correspondent
static bool is_mine(const std::string &c, const std::string &my)
{
	return !my.empty() && (c == my || callid::same_station(c, my));
}
// the suffix after the last slash of a call sign (empty if there is none)
static std::string call_sfx(const std::string &c)
{
	size_t q = c.rfind('/');
	return q == std::string::npos ? std::string() : c.substr(q + 1);
}

static bool plausible_call(const std::string &c)
{
	// without the cty.dat table nothing is known about the prefixes: everything is plausible
	static const char *probe[] = { "W1AW", "DL1ABC", "SP9ABC", "JA1ABC", "VK2ABC" };
	bool loaded = false;
	for (size_t i = 0; i < sizeof(probe) / sizeof(probe[0]); i++) if (dxcc_lookup(probe[i])) loaded = true;
	if (!loaded) return true;
	return dxcc_lookup(c.c_str()) != 0;
}

// called with 'mx' held, right after a word has been completed
static void parse()
{
	std::vector<std::string> w = split(buf);
	// "AI text corr.": the words are looked at as the correction would show them (a call sign broken into pieces: O E 3 W MA)
	if (progdefaults.CWspacefix) {
		std::vector<std::string> fw = split(spacefix::retro(buf, std::string()));
		if (!fw.empty()) w = fw;
	}
	const bool tail_open = !buf.empty() && buf[buf.size() - 1] != ' ';	// the last word is still being received
	std::string call, name, qth, loc;
	std::string mycall;
	for (size_t i = 0; i < progdefaults.myCall.size(); i++)
		mycall += (char)toupper((unsigned char)progdefaults.myCall[i]);
	std::vector<std::string> wc = w;
	if (tail_open && !wc.empty()) wc.pop_back();
	for (size_t i = 0; i < w.size(); i++) {
		if (w[i] == "DE" && i + 1 < w.size() && is_call(w[i + 1]) && !is_mine(w[i + 1], mycall))
			call = w[i + 1];
		if (w[i] == "CQ") {	// CQ CQ SP9ABC / CQ DX SP9ABC
			size_t j = i + 1;
			while (j < w.size() && (w[j] == "CQ" || w[j] == "DX" || w[j] == "TEST")) j++;
			if (j < w.size() && is_call(w[j]) && !is_mine(w[j], mycall)) call = w[j];
		}
		// glued "CQIK6NHA" -> IK6NHA
		if (w[i].size() > 4 && w[i].compare(0, 2, "CQ") == 0 && is_call(w[i].substr(2)) && !is_mine(w[i].substr(2), mycall) && call.empty())
			call = w[i].substr(2);
		if (i >= wc.size()) continue;
		if (wc[i] == "NAME" || wc[i] == "OP" || wc[i] == "OPERATOR") {
			size_t j = i + 1;
			while (j < wc.size() && (wc[j] == "IS" || wc[j] == "=")) j++;
			if (j < wc.size() && is_word(wc[j], 2, 12)) name = wc[j];
		}
		if (wc[i] == "LOC" || wc[i] == "QRA" || wc[i] == "GRID" || wc[i] == "LOCATOR" || wc[i] == "LOC:" || wc[i] == "GL") {
			size_t j = i + 1;
			while (j < wc.size() && (wc[j] == "IS" || wc[j] == "=" || wc[j] == "HR")) j++;
			if (j < wc.size() && is_loc(wc[j])) loc = wc[j];
		}
		if (wc[i] == "QTH") {
			size_t j = i + 1;
			while (j < wc.size() && (wc[j] == "IS" || wc[j] == "HR" || wc[j] == "=")) j++;
			if (j < wc.size() && is_word(wc[j], 2, 15)) {
				qth = wc[j];
				if (j + 1 < wc.size() && is_word(wc[j + 1], 2, 15)) qth += " " + wc[j + 1];
			}
		}
	}
	// Advanced identification: several (differently, erroneously decoded) readings of the call sign are compared with
	// the typical CW decoding errors (callid.cxx); the best supported reading wins over the first guess.
	if (progdefaults.CWspacefix) {	// "AI text corr."
		double sup = 0;
		// Character voting: the call-like words with a known confidence are aligned and every character is decided by the
		// summed posterior of the chosen letters and of the decoder's alternatives; the result is one more reading.
		std::vector<std::string> wv = w;
		std::string vote_call;
		{
			std::vector<std::vector<callid::cc> > toks;
			size_t i = 0, nbuf = std::min(buf.size(), binfo.size());
			while (i < nbuf) {
				while (i < nbuf && buf[i] == ' ') i++;
				size_t j = i;
				while (j < nbuf && buf[j] != ' ') j++;
				bool complete = j < nbuf || !tail_open;
				if (j > i && complete && j - i >= 4 && j - i <= 8) {
					bool dig = false, alp = false, known = true;
					for (size_t k = i; k < j; k++) {
						if (isdigit((unsigned char)buf[k])) dig = true; else if (isalpha((unsigned char)buf[k])) alp = true;
						if (binfo[k].conf < 0) known = false;
					}
					if (dig && alp && known && !is_mine(buf.substr(i, j - i), mycall))
						toks.push_back(std::vector<callid::cc>(binfo.begin() + i, binfo.begin() + j));
				}
				i = j;
			}
			std::string voted = callid::vote_call(toks, plausible_call);
			if (!voted.empty() && !is_mine(voted, mycall) && is_call(voted)) { wv.push_back(voted); vote_call = voted; }
		}
		std::string best = callid::best_call(wv, mycall, plausible_call, &sup);
		if (!vote_call.empty()) {	// the consensus of >= 2 readings with confidence is the evidence itself
			best = vote_call;
			sup = std::max(2.3, callid::support_of(wv, vote_call, mycall, plausible_call));
		}
		if (!best.empty() && sup >= 2.2 && best != call) {
			double cur = call.empty() ? 0 : callid::support_of(wv, call, mycall, plausible_call);
			if (sup > cur + 0.5) call = best;
		}
	} else
	// A call sign that is repeated (also broken up by the decoder: "IK 6 NHA", "LA4E JA") wins over the
	// first guess: candidates are 1..3 consecutive words joined, counted over the whole text.
	{
		std::vector<std::pair<std::string, int> > cand;
		for (size_t i = 0; i < w.size(); i++) {
			std::string j;
			for (size_t k = 0; k < 3 && i + k < w.size(); k++) {
				j += w[i + k];
				if (j.size() > 12) break;
				std::string c2 = j;
				if (c2.compare(0, 2, "CQ") == 0 && k == 0 && c2.size() > 4) c2 = c2.substr(2);
				if (!is_call(c2) || is_mine(c2, mycall)) continue;
				bool found = false;
				for (size_t q = 0; q < cand.size(); q++)
					if (cand[q].first == c2) { cand[q].second++; found = true; }
				if (!found) cand.push_back(std::make_pair(c2, 1));
			}
		}
		std::string best; int bc = 1;
		for (size_t q = 0; q < cand.size(); q++)
			if (cand[q].second > bc || (cand[q].second == bc && cand[q].second >= 2 && cand[q].first.size() > best.size())) {
				best = cand[q].first; bc = cand[q].second;
			}
		if (!best.empty() && bc >= 2) call = best;
	}
	// A portable / mobile call sign (/P /M /MM /AM /A /QRP) is trusted at once: one reception is enough, no DE and no repetition needed.
	// It is taken when there is no call sign yet or when it is the same station (SP9ABC -> SP9ABC/P).
	{
		std::string port;
		for (size_t i = 0; i < w.size(); i++) {
			if (i >= wc.size() && tail_open) continue;		// the word is still being received
			if (w[i].find('/') != std::string::npos && callid::portable_suffix(call_sfx(w[i])) && is_call(w[i]) && !is_mine(w[i], mycall)) port = w[i];
		}
		if (!port.empty() && (call.empty() || callid::same_station(call, port))) call = port;
	}
	// the fuller call sign stays: SP9ABC/P was found before, now only SP9ABC is read (the same station, the suffix was not repeated)
	if (!w_call.empty() && !call.empty() && call != w_call && callid::same_station(call, w_call) &&
	    callid::portable_suffix(call_sfx(w_call)) && call_sfx(call).empty() && call.find('/') == std::string::npos)
		call = w_call;
	// Name guess (risky, only a fallback): the call sign was received at least twice but no "NAME/OP/OPERATOR x" was
	// found - the most frequent first name from names.cxx in the received text is taken (a unique maximum only).
	if (name.empty() && !call.empty() && !(locked & 2)) {
		int seen = 0;
		for (size_t i = 0; i < wc.size(); i++) if (wc[i] == call) seen++;
		if (seen >= 2) {
			std::string my;
			for (size_t i = 0; i < progdefaults.myName.size(); i++)
				my += (char)toupper((unsigned char)progdefaults.myName[i]);
			name = names::guess(wc, my);
		}
	}
	upd u; u.mask = 0;		// fields edited by the operator (locked) are left alone
	if (!call.empty() && call != w_call && !(locked & 1)) { u.mask |= 1; u.call = w_call = call; }
	if (!name.empty() && name != w_name && !(locked & 2)) { u.mask |= 2; u.name = w_name = name; }
	if (!qth.empty() && qth != w_qth && !(locked & 4)) { u.mask |= 4; u.qth = w_qth = qth; }
	if (!loc.empty() && loc != w_loc && !(locked & 16)) { u.mask |= 16; u.loc = w_loc = loc; }
	if (u.mask) post(u);
}

// ---------------------------------------------------------------------------------------------

bool enabled() { return en; }

static void clear_written_locked()
{
	upd u; u.mask = 0;
	if (!w_call.empty() && !(locked & 1)) u.mask |= 1;
	if (!w_name.empty() && !(locked & 2)) u.mask |= 2;
	if (!w_qth.empty() && !(locked & 4)) u.mask |= 4;
	if (!w_rst.empty() && !(locked & 8)) u.mask |= 8;
	if (!w_loc.empty() && !(locked & 16)) u.mask |= 16;
	w_call.clear(); w_name.clear(); w_qth.clear(); w_rst.clear(); w_loc.clear();
	if (!(locked & 2)) u.mask |= 2;	// the operator field goes back to "OM" (unless the operator typed a name)
	locked = 0;			// another station: what the operator typed belongs to the previous one, the auto-fill may write again
	post(u);
}

void enable(bool on)
{
	std::lock_guard<std::mutex> g(mx);
	if (on == en) return;
	en = on;
	have_ref = false;
	buf.clear(); binfo.clear();
	rebase = false;
	if (!on) clear_written_locked();
	snr_reset_flag = true;
}

static void rx_char_impl(int c, const callid::cc &ci)
{
	if (!en) return;
	std::lock_guard<std::mutex> g(mx);
	if (!en) return;
	if (c == '\n' || c == '\r') c = ' ';
	if (c < ' ' || c > 'z') return;
	if (!have_ref) { have_ref = true; ref_f = cur_f(); }
	c = toupper(c);
	if (c == ' ' && (buf.empty() || buf[buf.size() - 1] == ' ')) return;
	buf += (char)c;
	callid::cc x = ci; x.ch = (char)c;
	binfo.push_back(x);
	if (buf.size() > 600) { buf.erase(0, buf.size() - 600); binfo.erase(binfo.begin(), binfo.end() - buf.size()); }
	if (c == ' ') parse();
}

void rx_char(int c)
{
	callid::cc ci; ci.ch = 0; ci.conf = -1; ci.a1 = ci.a2 = 0; ci.p1 = ci.p2 = 0;
	rx_char_impl(c, ci);
}

void rx_char_conf(int c, float conf, char a1, float p1, char a2, float p2)
{
	callid::cc ci; ci.ch = 0; ci.conf = conf; ci.a1 = a1; ci.p1 = p1; ci.a2 = a2; ci.p2 = p2;
	rx_char_impl(c, ci);
}

void snr_update(double snr)
{
	if (!en) return;
	std::lock_guard<std::mutex> g(mx);
	if (!en || !have_ref) return;
	if (locked & 8) return;			// the operator typed the outgoing RST
	std::string r = rst_for(snr);
	if (r == w_rst) return;
	w_rst = r;
	upd u; u.mask = 8; u.rst = r;
	post(u);
}

void tick()
{
	if (!en) return;
	std::lock_guard<std::mutex> g(mx);
	if (!en || !have_ref) return;
	long long t = now_ms();
	if (!buf.empty() && buf[buf.size() - 1] != ' ') parse();	// call sign at the end of the text, word not finished yet
	if (t < hold_until) return;
	double f = cur_f();
	if (rebase) { rebase = false; ref_f = f; return; }
	if (fabs(f - ref_f) > HZ) {
		// the cursor was moved or the VFO was tuned: another station
		clear_written_locked();
		have_ref = false;
		buf.clear(); binfo.clear();
		snr_reset_flag = true;
	}
}

void qsy_event()
{
	std::lock_guard<std::mutex> g(mx);
	hold_until = now_ms() + 4000;	// the rig answers with a delay (CAT poll)
	rebase = true;
}

static std::atomic<bool> hist_req(false);
void history_request() { hist_req = true; }
bool take_history_request() { return hist_req.exchange(false); }

void new_station()
{
	std::lock_guard<std::mutex> g(mx);
	if (!en) return;
	clear_written_locked();
	buf.clear(); binfo.clear();
	have_ref = true;
	ref_f = cur_f();
	rebase = false;
	snr_reset_flag = false;
}

bool qsy_recent()
{
	std::lock_guard<std::mutex> g(mx);
	return now_ms() < hold_until;
}

void reset_state()
{
	std::lock_guard<std::mutex> g(mx);
	w_call.clear(); w_name.clear(); w_qth.clear(); w_rst.clear(); w_loc.clear();
	locked = 0;
	have_ref = false;
	buf.clear(); binfo.clear();
	snr_reset_flag = true;
}

void user_edit(int mask, bool edited)
{
	std::lock_guard<std::mutex> g(mx);
	if (edited) locked |= mask; else locked &= ~mask;
}

bool take_snr_reset()
{
	std::lock_guard<std::mutex> g(mx);
	bool r = snr_reset_flag;
	snr_reset_flag = false;
	return r;
}

}
