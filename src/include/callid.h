// Call sign identification from several differently decoded readings of the same call sign
// (typical CW decoding errors are taken into account: E/T lost or added, 5<->H, 6<->B, K<->NT, ...).
#ifndef CALLID_H
#define CALLID_H
#include <string>
#include <vector>

namespace callid {

// syntax of a call sign (also with /P etc.)
bool is_call(const std::string &w);
// Prefix rules (RX text only; the Call field is not checked). Class of a call sign:
//   0 = normal, 1 = never on the air (group A + B of the prefix lists in callid.cxx), 2 = allocated but unused (group C, penalty)
int prefix_class(const std::string &call);
// call sign syntax and a prefix that can be heard on the bands (class != 1)
bool is_call_rx(const std::string &w);
// distance between two strings; substitutions between letters with similar Morse code are cheap
double wdist(const std::string &a, const std::string &b);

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
