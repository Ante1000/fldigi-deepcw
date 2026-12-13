#include <config.h>
#include "callid.h"
#include <map>
#include <cmath>
#include <regex>
#include <set>
#include <algorithm>

namespace callid {

bool is_call(const std::string &w)
{
	static const std::regex re("^([A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9][A-Z]{1,4}(/[A-Z0-9]{1,4})?$");
	return std::regex_match(w, re);
}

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
			if (is_call(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w, false });
		}
		if (t[i] == 'E' || t[i] == 'T' || t[i] == 'I') {	// an invented short character
			std::string c = t; c.erase(i, 1);
			if (is_call(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w, false });
		}
	}
	for (size_t i = 0; i <= t.size(); i++)			// a lost short character
		for (size_t k = 0; k < 2; k++) {
			std::string c = t; c.insert(i, 1, k ? 'T' : 'E');
			if (is_call(c) && (!plausible || plausible(c)) && seen.insert(c).second) out.push_back({ c, w * 0.85, false });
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
				out.push_back({ c, wt, true });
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
