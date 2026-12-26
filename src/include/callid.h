// Call sign identification from several differently decoded readings of the same call sign
// (typical CW decoding errors are taken into account: E/T lost or added, 5<->H, 6<->B, K<->NT, ...).
#ifndef CALLID_H
#define CALLID_H
#include <string>
#include <vector>

namespace callid {

// Parts of a call sign. Forms: BASE, BASE/SUFFIX (P, M, MM, QRP, 3, ...), PREFIX/BASE and PREFIX/BASE/SUFFIX.
struct parts {
	std::string prefix;	// the whole prefix left of the first slash, e.g. "EA8", "SP", "F7", "VK9X" (empty if there is none)
	std::string core;	// prefix without the digit and the tail: "EA", "SP", "F", "VK"
	std::string digit;	// the digit of the prefix, e.g. "8" (may be empty: "SP")
	std::string tail;	// letter after the digit of the prefix, e.g. "X" in VK9X (may be empty)
	std::string base;	// the call sign itself, e.g. "DL8E"
	std::string suffix;	// text after the last slash of BASE/SUFFIX, e.g. "P"
};
// Splits a plain call sign into prefix characters, the digit and the suffix letters: "DL8E" -> DL, 8, E (false if it is not one).
// (the one routine that separates a prefix from its digit; used for the base call and for the prefix before a slash)
bool split_base(const std::string &s, std::string &pre, std::string &digit, std::string &suf);
// Splits a prefix written before a slash: "EA8" -> EA, 8, ""; "F7" -> F, 7; "SP" -> SP; "VK9X" -> VK, 9, X; "3D2" -> 3D, 2
bool split_prefix(const std::string &s, std::string &core, std::string &digit, std::string &tail);
// Splits a call sign in any of the forms above (syntax only). If 'known' is given the prefix must also be known (e.g. DXCC).
bool split_call(const std::string &w, parts &p, bool (*known)(const std::string &) = 0);
// syntax of a call sign (also with /P etc. or with a prefix: EA8/DL8E)
bool is_call(const std::string &w);
// Prefix rules (RX text only; the Call field is not checked). Class of a call sign:
//   0 = normal, 1 = never on the air (group A + B of the prefix lists in callid.cxx), 2 = allocated but unused (group C, penalty)
int prefix_class(const std::string &call);
// call sign syntax and a prefix that can be heard on the bands (class != 1)
bool is_call_rx(const std::string &w);
// The suffix of a portable / mobile call sign that is trusted at once (one reception is enough): P, M, MM, AM, A, QRP.
bool portable_suffix(const std::string &sfx);
// the call sign itself without a prefix before the first slash and without a suffix after the last one: "EA8/DL8E/P" -> "DL8E"
std::string base_call(const std::string &call);
// the same station: the same base call (SP9ABC and SP9ABC/P, DL8E and EA8/DL8E)
bool same_station(const std::string &a, const std::string &b);
// distance between two strings; substitutions between letters with similar Morse code are cheap
double wdist(const std::string &a, const std::string &b);

// One received character with the decoder's confidence and its two best alternative letters.
struct cc { char ch; float conf; char a1; float p1; char a2; float p2; };
// Several readings of the same call sign (tokens with per-character confidence) are aligned on the most confident
// one and every character position is decided by the summed posterior of the chosen letters AND the alternatives.
// Returns "" unless at least two readings take part. plausible: optional syntax / prefix check of the result.
std::string vote_call(const std::vector<std::vector<cc> > &tokens, bool (*plausible)(const std::string &), int *used = 0);

// words = received words (upper case). plausible: optional check (e.g. the prefix is in the DXCC list), may be 0.
// Returns the most probable call sign (empty if there is no evidence); support = how strong the evidence is
// (1.0 ~ one clean reading, 2.0 ~ the same call sign twice).
std::string best_call(const std::vector<std::string> &words, const std::string &mycall,
		bool (*plausible)(const std::string &), double *support);
// support of one given call sign for the same words
double support_of(const std::vector<std::string> &words, const std::string &call, const std::string &mycall,
		bool (*plausible)(const std::string &));

}
#endif
