// First names (operators) for the CW text analysis: the spelling correction treats them as known words and the
// auto-fill can pick the operator's name from the received text when no "NAME ..." was sent.
#ifndef NAMES_H
#define NAMES_H
#include <string>
#include <vector>

namespace names {

bool is_name(const std::string &w);
void all(std::vector<std::string> &out);	// every listed name

// The most probable first name of the other station: the name that occurs most often among 'words' (upper case words of the
// received text). Names shorter than 3 letters, ROGER (a CW procedure word), my own name and the words in 'skip' are ignored.
// Returns "" if there is no name or if two names are equally frequent.
std::string guess(const std::vector<std::string> &words, const std::string &my_name, const std::string &skip = "");

}
#endif
