// AI spacing correction for the DeepCW text: joins words that were wrongly split and splits words that were
// glued together (e.g. "CQRFES11DE" -> "CQ RFES11 DE"), but only when the result consists of known items
// (call signs, reports, CW abbreviations). Everything else is left untouched.
#ifndef SPACEFIX_H
#define SPACEFIX_H
#include <string>
#include <vector>

namespace spacefix {

void enable(bool on);
bool enabled();
// feed the text received from the decoder (may be empty); returns the text that should be displayed now.
// While enabled the last words are held back (up to ~2 s) so that fragments can still be joined.
std::string process(const std::string &in);
void reset();
// corrects the tail of the text already shown (all of it at once, with 3-word joins and an optional confirmed call sign)
std::string retro(const std::string &in, const std::string &call);
std::string flush();	// releases the words that are held back

// pure functions, used by the tests
std::string fix_text(const std::string &in);	// corrects a whole text at once (no holding back)
bool is_callsign(const std::string &s);
// Careful spelling correction of one word (plain words of 4+ letters that are not known). Only typical CW errors (lost/added E T I A N,
// dot<->dash confusions, K<->NT, swapped letters, one lost/doubled letter in long words) and only one clear candidate. Candidates:
// jargon that is not ordinary English (maker names, CUAGN, CONDX ...) anywhere, and topic words only right after their topic
// word (WX ... SUNNY, RIG ... YAESU, ANT ... DIPOLE) given in 'before' (the last words before w). Returns w if there is no safe correction.
std::string typo_fix(const std::string &w, const std::vector<std::string> &before);
std::string typo_fix(const std::string &w);

}
#endif
