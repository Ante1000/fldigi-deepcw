#include <config.h>
#include "callid.h"
#include <map>
#include <cmath>
#include <regex>
#include <set>
#include <algorithm>
#include <cstring>

namespace callid {

bool split_base(const std::string &s, std::string &pre, std::string &digit, std::string &suf)
{
	// 3DA0 (Eswatini) is the one prefix with three characters before its digit
	static const std::regex re("^([A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9]|3DA)([0-9])([A-Z]{1,4})$");
	std::smatch m;
	if (!std::regex_match(s, m, re)) return false;
	if (m[1] == "3DA" && m[2] != "0") return false;
	pre = m[1]; digit = m[2]; suf = m[3];
	return true;
}

bool split_prefix(const std::string &s, std::string &core, std::string &digit, std::string &tail)
{
	// letters (1-2) | digit+letter | letter+digit, then an optional digit and an optional letter (VK9X, 3D2, T88)
	static const std::regex re1("^([A-Z]{1,2})([0-9])?([A-Z])?$");
	static const std::regex re2("^([0-9][A-Z])([0-9])?([A-Z])?$");
	static const std::regex re3("^([A-Z][0-9])([0-9])([A-Z])?$");
	static const std::regex re4("^(3DA)(0)$");
	std::smatch m;
	if (s.size() > 5 || !(std::regex_match(s, m, re1) || std::regex_match(s, m, re2) || std::regex_match(s, m, re3) || std::regex_match(s, m, re4))) return false;
	core = m[1]; digit = m[2]; tail = m[3];
	if (digit.empty() && !tail.empty()) return false;	// a letter after the core without a digit is not a prefix (XYZ)
	return true;
}

bool portable_suffix(const std::string &s)
{
	return s == "P" || s == "M" || s == "MM" || s == "AM" || s == "A" || s == "QRP";
}

std::string base_call(const std::string &call)
{
	parts p;
	if (split_call(call, p) && !p.base.empty()) return p.base;
	return call;
}

bool same_station(const std::string &a, const std::string &b)
{
	return !a.empty() && !b.empty() && base_call(a) == base_call(b);
}

static bool suffix_ok(const std::string &b)
{
	if (b.empty() || b.size() > 4) return false;
	for (size_t i = 0; i < b.size(); i++) if (!((b[i] >= 'A' && b[i] <= 'Z') || (b[i] >= '0' && b[i] <= '9'))) return false;
	return true;
}

bool split_call(const std::string &w, parts &p, bool (*known)(const std::string &))
{
	p = parts();
	std::vector<std::string> v;
	size_t st = 0;
	for (;;) {
		size_t q = w.find('/', st);
		v.push_back(w.substr(st, q == std::string::npos ? std::string::npos : q - st));
		if (q == std::string::npos) break;
		st = q + 1;
	}
	if (v.size() > 4) return false;
	for (size_t i = 0; i < v.size(); i++) if (v[i].empty()) return false;
	std::string a, b, c;
	if (v.size() == 1) {
		if (!split_base(v[0], a, b, c)) return false;
		p.base = v[0];
		return true;
	}
	// PREFIX/BASE(/SUFFIX(/SUFFIX)): the part left of the slash is a prefix, the part after it a call sign. A left part that
	// is itself a call sign (EA8A/DL8E) is read as BASE/SUFFIX - the same as before; the DXCC lookup of the whole string
	// still finds the prefix country in that case.
	size_t first_suffix;				// index of the first suffix in v
	if (split_base(v[1], a, b, c) && !split_base(v[0], a, b, c)) {
		std::string core, digit, tail;
		if (!split_prefix(v[0], core, digit, tail)) return false;
		if (known && !known(v[0])) return false;
		p.prefix = v[0]; p.core = core; p.digit = digit; p.tail = tail;
		p.base = v[1];
		first_suffix = 2;
	} else if (split_base(v[0], a, b, c)) {		// BASE/SUFFIX(/SUFFIX): DL8E/P, DL8E/QRP/P
		p.base = v[0];
		first_suffix = 1;
	} else
		return false;
	if (v.size() - first_suffix > 2) return false;	// at most two suffixes
	for (size_t i = first_suffix; i < v.size(); i++) {
		if (!suffix_ok(v[i])) return false;
		p.suffix += (i > first_suffix ? "/" : "") + v[i];
	}
	if (p.prefix.empty() && p.suffix.empty()) return false;
	return true;
}

bool is_call(const std::string &w)
{
	parts p;
	return split_call(w, p);
}

// ---------------------------------------------------------------------------------------------------------------
// PREFIX LISTS (source: the list of "defunct" prefixes supplied by the user). To correct them later edit ONLY the
// arrays below; every entry is the beginning of a call sign, the longest matching entry decides.
// Priority at the same length: D (allowed) > C (penalty) > B (never).
// ---------------------------------------------------------------------------------------------------------------

// GROUP A (rules, not a list): the call sign starts with Q (not a prefix, Q codes) or with two digits (an international
// prefix needs a letter among its first two characters). See prefix_class().

// GROUP B: unassigned by ITU / historical prefixes: they must NEVER appear on the air -> such "call signs" are rejected.
// (D5, 5M and 6Z - historical Liberia prefixes - were moved to group C because they are rarely but really used.)
const char *const GROUP_B[] = {
	"A1", "C1", "E1", "E8", "E9", "H1", "J1", "J9", "L1", "P1", "V1", "V9", "Y1", "Z1", "Z4", "Z5", "Z7", "Z9",
	"S3", "S4", "S8", "H5", "T1", "T9", "4N", "YZ", "ZE",
	"O2", "O3", "O4", "O5", "O6", "O7", "O8", "O9",
	"X1", "X2", "X3", "X4", "X5", "X6", "X7", "X8", "X9",
	"Y2", "Y3", "Y4", "Y5", "Y6", "Y7", "Y8", "Y9",
	"PK", "PL", "PM", "PN", "PO",
	"VP1", "VP3", "VP4", "VP7", "VQ1", "VQ2", "VQ3", "VQ4", "VQ5", "VQ6", "VQ7", "VQ8",
	"VR1", "VR3", "VR4", "VR5", "VR6", "VR7", "VR8", "VR9",
	"VS1", "VS2", "VS3", "VS4", "VS5", "VS6", "VS7", "VS8", "VS9",
	"ZC1", "ZC2", "ZC3", "ZC5", "ZC6", "ZC7", "ZC8", "ZC9", "ZD1", "ZD2", "ZD3", "ZD4", "ZD5", "ZD6",
	0
};

// GROUP C: allocated by ITU but not used for amateur radio, or very rarely used: the reading is accepted but weakened.
const char *const GROUP_C[] = {
	"D5", "5M", "6Z",					// historical Liberia prefixes (rarely used)
	"BB", "BC", "BE", "BF", "BK", "XS",			// China
	"3H", "3J", "3K", "3L", "3M", "3N", "3O", "3P", "3Q", "3R", "3S", "3T", "3U",
	"4Y", "C7",						// ICAO, WMO
	"GA", "GF", "GG", "GK", "GL", "GY", "GZ",		// United Kingdom
	"MA", "MB", "MF", "MG", "MK", "ML", "MY", "MZ",
	"2B", "2F", "2G", "2H", "2K", "2L", "2N", "2P", "2S", "2T", "2X", "2Y", "2Z",
	"ZH", "ZI", "ZJ", "ZN", "ZO", "ZQ",
	"JB", "JC", "8L", "JZ",					// Japan, Indonesia
	"HM", "HN", "P6", "P7", "P8", "P9",			// North Korea, Iraq
	"6A", "6B", "6P", "6Q", "6R", "6S", "6T", "6U", "6X", "7R", "8O",	// Egypt, Pakistan, Sudan, Madagascar, Algeria, Botswana
	"FI", "FL", "FN", "FQ", "FU", "FV", "FZ", "TH", "TQ", "TV", "TW",	// France
	"VH", "VM", "VN", "VZ",					// Australia
	0
};

// GROUP D: really used, never penalised (they also win over a shorter B / C entry).
const char *const GROUP_D[] = {
	"A8", "5O", "D3", "L2", "L3", "L4", "L5", "L6", "L7", "L8", "L9", "5Q", "6O", "XW", "RB", "9E", "9F", "5S", "6C",
	"ZC4", "ZD7", "ZD8", "ZD9", "T4", "Z6", "O1", "S1", "U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9",
	"GE", "GX", "GV", "GR", "GO", "GQ", "MO", "MQ", "MR", "MV", "2O", "2Q", "2R", "2V", "2A", "2C", "8K", "8M", "FX", "FW",
	"7A", "7B", "7C", "7D", "7E", "7F", "7G", "7H", "7I", "8A", "8B", "8C", "8D", "8E", "8F", "8G", "8H", "8I",
	"YB", "YC", "YD", "YE", "YF", "YG", "YH", "VK", "VJ", "VL", "VI", "AX",
	0
};

namespace {

const char *morse(char c)
{
	static const char *tab[] = {
		".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--",
		"-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.." };
	static const char *dig[] = { "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
	if (c >= 'A' && c <= 'Z') return tab[c - 'A'];
	if (c >= '0' && c <= '9') return dig[c - '0'];
	if (c == '/') return "-..-.";
	return "";
}

int lev(const std::string &a, const std::string &b)
{
	std::vector<int> d(b.size() + 1);
	for (size_t j = 0; j <= b.size(); j++) d[j] = (int)j;
	for (size_t i = 1; i <= a.size(); i++) {
		int prev = d[0]; d[0] = (int)i;
		for (size_t j = 1; j <= b.size(); j++) {
			int t = d[j];
			d[j] = std::min(std::min(d[j] + 1, d[j-1] + 1), prev + (a[i-1] != b[j-1]));
			prev = t;
		}
	}
	return d[b.size()];
}

double subcost_calc(char a, char b)
{
	if (a == b) return 0;
	int l = lev(morse(a), morse(b));
	if (l == 1) return 0.5;		// one dot/dash different: 5<->H, 6<->B, E<->T, 3<->V ...
	if (l == 2) return 0.8;
	return 1.0;
}

double subcost(char a, char b)
{
	// table of the costs of the 128 x 128 characters (computed once)
	static float tab[128][128];
	static bool ready = false;
	if (!ready) {
		for (int i = 0; i < 128; i++) for (int j = 0; j < 128; j++) tab[i][j] = (float)subcost_calc((char)i, (char)j);
		ready = true;
	}
	if ((unsigned char)a >= 128 || (unsigned char)b >= 128) return a == b ? 0 : 1.0;
	return tab[(unsigned char)a][(unsigned char)b];
}

double indelcost(char c)
{
	// short characters are easily lost / invented by the decoder
	return (c == 'E' || c == 'T' || c == 'I' || c == 'A' || c == 'N') ? 0.5 : 1.0;
}

// one character decoded as two (or two as one): K <-> NT, R <-> AE, ...
bool splits(char x, char a, char b)
{
	return std::string(morse(a)) + morse(b) == morse(x);
}

}	// namespace

double wdist(const std::string &a, const std::string &b)
{
	const size_t n = a.size(), m = b.size();
	std::vector<std::vector<double> > d(n + 1, std::vector<double>(m + 1, 0));
	for (size_t i = 1; i <= n; i++) d[i][0] = d[i-1][0] + indelcost(a[i-1]);
	for (size_t j = 1; j <= m; j++) d[0][j] = d[0][j-1] + indelcost(b[j-1]);
	for (size_t i = 1; i <= n; i++)
		for (size_t j = 1; j <= m; j++) {
			double v = d[i-1][j-1] + subcost(a[i-1], b[j-1]);
			v = std::min(v, d[i-1][j] + indelcost(a[i-1]));
			v = std::min(v, d[i][j-1] + indelcost(b[j-1]));
			if (i >= 2 && splits(b[j-1], a[i-2], a[i-1])) v = std::min(v, d[i-2][j-1] + 0.45);
			if (j >= 2 && splits(a[i-1], b[j-2], b[j-1])) v = std::min(v, d[i-1][j-2] + 0.45);
			d[i][j] = v;
		}
	return d[n][m];
}

static int class_of(const std::string &c);

int prefix_class(const std::string &call)
{
	parts p;
	if (split_call(call, p)) {
		// PREFIX/CALL: both are checked (the prefix before the slash and the call sign itself); the worse class wins
		int cb = class_of(p.base);
		int cp = p.prefix.empty() ? 0 : class_of(p.prefix);
		if (cb == 1 || cp == 1) return 1;
		return (cb == 2 || cp == 2) ? 2 : 0;
	}
	std::string c = call;
	size_t sl = c.find('/');
	if (sl != std::string::npos) {		// not a call sign syntax: the longer part is classified
		std::string a = c.substr(0, sl), b = c.substr(sl + 1);
		c = a.size() >= b.size() ? a : b;
	}
	return class_of(c);
}

static int class_of(const std::string &c)
{
	if (c.empty()) return 0;
	if (c[0] == 'Q') return 1;						// group A
	if (c.size() >= 2 && c[0] >= '0' && c[0] <= '9' && c[1] >= '0' && c[1] <= '9') return 1;	// group A
	size_t lb = 0, lc = 0, ld = 0;
	for (const char *const *p = GROUP_B; *p; p++) { size_t n = strlen(*p); if (c.compare(0, n, *p) == 0) lb = std::max(lb, n); }
	for (const char *const *p = GROUP_C; *p; p++) { size_t n = strlen(*p); if (c.compare(0, n, *p) == 0) lc = std::max(lc, n); }
	for (const char *const *p = GROUP_D; *p; p++) { size_t n = strlen(*p); if (c.compare(0, n, *p) == 0) ld = std::max(ld, n); }
	if (ld && ld >= lb && ld >= lc) return 0;
	if (lc && lc >= lb) return 2;
	if (lb) return 1;
	return 0;
}

bool is_call_rx(const std::string &w)
{
	return is_call(w) && prefix_class(w) != 1;
}

namespace {

struct reading { std::string s; double w; bool clean; bool slot; std::string bs; };	// bs: the same call without the prefix (PREFIX/CALL readings only)

bool is_alnum_str(const std::string &s)
{
	for (size_t i = 0; i < s.size(); i++) if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '/')) return false;
	return !s.empty();
}

bool keyword(const std::string &w)
{
	static const std::set<std::string> k = { "DE", "CQ", "DX", "TEST", "K", "KN", "BK", "SK", "AR", "PSE", "TU", "73", "UR", "RST", "QRZ" };
	return k.count(w) != 0;
}

// repairs of a token that is not a call sign: single typical errors
void repairs(const std::string &t, double w, bool (*plausible)(const std::string &), std::vector<reading> &out)
{
	if (t.size() < 3 || t.size() > 9) return;
	std::set<std::string> seen;
	static const std::string alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	for (size_t i = 0; i < t.size(); i++) {
		for (size_t k = 0; k < alpha.size(); k++) {		// substitution of a similar character
			if (alpha[k] == t[i] || subcost(t[i], alpha[k]) > 0.5) continue;
			std::string c = t; c[i] = alpha[k];
			if (is_call_rx(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w, false });
		}
		if (t[i] == 'E' || t[i] == 'T' || t[i] == 'I') {	// an invented short character
			std::string c = t; c.erase(i, 1);
			if (is_call_rx(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w, false });
		}
	}
	for (size_t i = 0; i <= t.size(); i++)			// a lost short character
		for (size_t k = 0; k < 2; k++) {
			std::string c = t; c.insert(i, 1, k ? 'T' : 'E');
			if (is_call_rx(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w * 0.85, false });
		}
}

void collect(const std::vector<std::string> &w, const std::string &mycall, bool (*plausible)(const std::string &), std::vector<reading> &out)
{
	for (size_t i = 0; i < w.size(); i++) {
		bool slot = i > 0 && (w[i-1] == "DE" || w[i-1] == "CQ" || w[i-1] == "DX" || w[i-1] == "TEST");
		std::string j;
		if (keyword(w[i])) continue;
		for (size_t k = 0; k < 4 && i + k < w.size(); k++) {
			if (keyword(w[i + k]) && k > 0) break;
			j += w[i + k];
			if (j.size() > 14) break;
			if (k == 3 && j.find('/') == std::string::npos) break;		// 4 pieces only for a broken PREFIX / CALL: EA 8 / DL8E
			std::string c = j;
			if (k == 0 && c.size() > 4 && c.compare(0, 2, "CQ") == 0) c = c.substr(2);	// CQIK6NHA
			if (!is_alnum_str(c) || c == mycall || (!mycall.empty() && c.find('/') != std::string::npos && same_station(c, mycall))) continue;	// (also my call with /P)
			double wt = slot ? 2.0 : 1.0;
			if (k > 0) wt *= 0.9;			// words joined from pieces
			if (is_call(c)) {
				int pc = prefix_class(c);
				if (pc == 1) continue;			// a prefix that never appears on the air
				parts pp;
				std::string bs;
				if (split_call(c, pp) && !pp.prefix.empty()) {		// PREFIX/CALL: the prefix has to be known (DXCC) as well
					if (plausible && !plausible(pp.prefix)) continue;
					bs = pp.suffix.empty() ? pp.base : pp.base + "/" + pp.suffix;
				}
				out.push_back({ c, pc == 2 ? wt * 0.5 : wt, true, slot, bs });
			} else if (k <= 1 && (slot || (c.size() >= 4 && c.find_first_of("0123456789") != std::string::npos))) {
				repairs(c, wt * (slot ? 0.45 : 0.3), plausible, out);	// (a repair is weaker evidence than a clean reading)
			}
		}
	}
}

double f(double d)
{
	if (d < 0.01) return 1.0;
	if (d <= 0.55) return 0.6;
	if (d <= 1.05) return 0.35;
	if (d <= 1.55) return 0.15;
	return 0;
}

double support(const std::string &c, const std::vector<reading> &rs, bool (*plausible)(const std::string &))
{
	double s = 0;
	for (size_t i = 0; i < rs.size(); i++) s += rs[i].w * f(wdist(c, rs[i].s));
	// PREFIX/CALL and CALL support each other (half of the weight): "SP/DL8E" says DL8E, "DL8E" does not contradict "SP/DL8E"
	parts pc;
	const bool pre = c.find('/') != std::string::npos && split_call(c, pc) && !pc.prefix.empty();
	const std::string cb = pre ? (pc.suffix.empty() ? pc.base : pc.base + "/" + pc.suffix) : c;
	for (size_t i = 0; i < rs.size(); i++) {
		if (pre && rs[i].s == cb) s += rs[i].w * 0.5;
		else if (!pre && !rs[i].bs.empty() && rs[i].bs == c) s += rs[i].w * 0.5;
	}
	if (plausible && plausible(c)) s += 0.3;
	for (size_t i = 0; i < rs.size(); i++) if (rs[i].clean && rs[i].s == c) { s += 0.6; break; }	// really received, not only repaired
	return s;
}

}	// namespace

static int vlev(const std::string &a, const std::string &b)
{
	std::vector<int> d(b.size() + 1), p;
	for (size_t j = 0; j <= b.size(); j++) d[j] = (int)j;
	for (size_t i = 1; i <= a.size(); i++) {
		p = d; d[0] = (int)i;
		for (size_t j = 1; j <= b.size(); j++)
			d[j] = std::min(std::min(p[j] + 1, d[j - 1] + 1), p[j - 1] + (a[i - 1] != b[j - 1] ? 1 : 0));
	}
	return d[b.size()];
}

std::string vote_call(const std::vector<std::vector<cc> > &toks, bool (*plausible)(const std::string &), int *used)
{
	if (used) *used = 0;
	if (toks.size() < 2) return "";
	std::vector<std::string> str(toks.size());
	std::vector<double> mean(toks.size(), 0.0);
	for (size_t i = 0; i < toks.size(); i++) {
		for (size_t k = 0; k < toks[i].size(); k++) { str[i] += toks[i][k].ch; mean[i] += toks[i][k].conf; }
		if (!toks[i].empty()) mean[i] /= toks[i].size();
	}
	size_t seed = 0;
	for (size_t i = 1; i < toks.size(); i++) if (mean[i] > mean[seed]) seed = i;
	const std::string &a = str[seed];
	const size_t n = a.size();
	std::vector<std::map<char, double> > votes(n);
	int part = 0;
	for (size_t t = 0; t < toks.size(); t++) {
		const std::string &b = str[t];
		if (vlev(a, b) > 2) continue;
		const size_t m = b.size();
		std::vector<std::vector<int> > D(n + 1, std::vector<int>(m + 1, 0));
		for (size_t i = 0; i <= n; i++) D[i][0] = (int)i;
		for (size_t j = 0; j <= m; j++) D[0][j] = (int)j;
		for (size_t i = 1; i <= n; i++)
			for (size_t j = 1; j <= m; j++)
				D[i][j] = std::min(std::min(D[i - 1][j] + 1, D[i][j - 1] + 1), D[i - 1][j - 1] + (a[i - 1] != b[j - 1] ? 1 : 0));
		size_t i = n, j = m;
		std::vector<int> map(n, -1);
		while (i > 0 && j > 0) {
			if (D[i][j] == D[i - 1][j - 1] + (a[i - 1] != b[j - 1] ? 1 : 0)) { map[i - 1] = (int)(j - 1); i--; j--; }
			else if (D[i][j] == D[i - 1][j] + 1) i--;
			else j--;
		}
		for (size_t q = 0; q < n; q++) {
			if (map[q] < 0) continue;
			const cc &c = toks[t][map[q]];
			votes[q][c.ch] += c.conf;
			if (c.a1) votes[q][c.a1] += c.p1;
			if (c.a2) votes[q][c.a2] += c.p2;
		}
		part++;
	}
	if (used) *used = part;
	if (part < 2) return "";
	std::string r;
	for (size_t q = 0; q < n; q++) {
		char bc = a[q]; double bv = -1;
		for (std::map<char, double>::const_iterator it = votes[q].begin(); it != votes[q].end(); ++it)
			if (it->second > bv) { bv = it->second; bc = it->first; }
		r += bc;
	}
	if (plausible && !plausible(r)) return "";
	return r;
}

std::string best_call(const std::vector<std::string> &words, const std::string &mycall, bool (*plausible)(const std::string &), double *sup)
{
	std::vector<reading> rs;
	collect(words, mycall, plausible, rs);
	std::string best; double bs = 0;
	std::set<std::string> done;
	for (size_t i = 0; i < rs.size(); i++) {
		if (!done.insert(rs[i].s).second) continue;
		double s = support(rs[i].s, rs, plausible);
		if (s > bs + 1e-9 || (fabs(s - bs) < 1e-9 && rs[i].s.size() > best.size())) { bs = s; best = rs[i].s; }
	}
	// Is the slash of a PREFIX/CALL reading really there (not a reception error)? Only if the same reading was received at
	// least twice, or once at the place where a call sign is announced (after DE / CQ). Otherwise only the call is used.
	parts p;
	if (!best.empty() && best.find('/') != std::string::npos && split_call(best, p) && !p.prefix.empty()) {
		int cnt = 0; bool slot = false;
		for (size_t i = 0; i < rs.size(); i++) if (rs[i].clean && rs[i].s == best) { cnt++; if (rs[i].slot) slot = true; }
		if (cnt < 2 && !slot) {
			best = p.suffix.empty() ? p.base : p.base + "/" + p.suffix;
			bs = support(best, rs, plausible);
		}
	}
	// A confirmed PREFIX/CALL reading wins over the plain call it contains (SP/DL8E over DL8E) if it has enough evidence of its own.
	if (!best.empty() && best.find('/') == std::string::npos) {
		std::string pick; double pk = 0;
		for (size_t i = 0; i < rs.size(); i++) {
			if (!rs[i].clean || rs[i].bs != best) continue;
			int cnt = 0; bool slot = false; double own = 0.6;
			for (size_t k = 0; k < rs.size(); k++) if (rs[k].clean && rs[k].s == rs[i].s) { cnt++; own += rs[k].w; if (rs[k].slot) slot = true; }
			if ((cnt >= 2 || slot) && own >= 2.2 && own > pk) { pk = own; pick = rs[i].s; }
		}
		if (!pick.empty()) { best = pick; bs = std::max(bs, support(best, rs, plausible)); }
	}
	if (sup) *sup = bs;
	return best;
}

double support_of(const std::vector<std::string> &words, const std::string &call, const std::string &mycall, bool (*plausible)(const std::string &))
{
	std::vector<reading> rs;
	collect(words, mycall, plausible, rs);
	return support(call, rs, plausible);
}

}	// namespace callid
