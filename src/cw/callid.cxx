#include <config.h>
#include "callid.h"
#include <map>
#include <cmath>
#include <regex>
#include <set>
#include <algorithm>
#include <cstring>

namespace callid {

bool is_call(const std::string &w)
{
	static const std::regex re("^([A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9][A-Z]{1,4}(/[A-Z0-9]{1,4})?$");
	return std::regex_match(w, re);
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

double subcost(char a, char b)
{
	if (a == b) return 0;
	int l = lev(morse(a), morse(b));
	if (l == 1) return 0.5;		// one dot/dash different: 5<->H, 6<->B, E<->T, 3<->V ...
	if (l == 2) return 0.8;
	return 1.0;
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

int prefix_class(const std::string &call)
{
	std::string c = call;
	size_t sl = c.find('/');
	if (sl != std::string::npos) {		// PREFIX/CALL or CALL/SUFFIX: the longer part is the base
		std::string a = c.substr(0, sl), b = c.substr(sl + 1);
		c = a.size() >= b.size() ? a : b;
	}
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

struct reading { std::string s; double w; bool clean; };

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
		for (size_t k = 0; k < 3 && i + k < w.size(); k++) {
			if (keyword(w[i + k]) && k > 0) break;
			j += w[i + k];
			if (j.size() > 12) break;
			std::string c = j;
			if (k == 0 && c.size() > 4 && c.compare(0, 2, "CQ") == 0) c = c.substr(2);	// CQIK6NHA
			if (!is_alnum_str(c) || c == mycall) continue;
			double wt = slot ? 2.0 : 1.0;
			if (k > 0) wt *= 0.9;			// words joined from pieces
			if (is_call(c)) {
				int pc = prefix_class(c);
				if (pc == 1) continue;			// a prefix that never appears on the air
				out.push_back({ c, pc == 2 ? wt * 0.5 : wt, true });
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
	if (plausible && plausible(c)) s += 0.3;
	for (size_t i = 0; i < rs.size(); i++) if (rs[i].clean && rs[i].s == c) { s += 0.6; break; }	// really received, not only repaired
	return s;
}

}	// namespace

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
