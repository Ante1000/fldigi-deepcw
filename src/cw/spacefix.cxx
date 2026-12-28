// AI spacing correction, see spacefix.h
#include <config.h>
#include "spacefix.h"
#include "callid.h"
#include "names.h"
#include "spacefix_en.h"
#include "cwdict_ic705.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cstring>

// tunables of the word splitter / joiner (fixed values in the program; SF_EXPERIMENT builds read them from the environment for tests)
#ifdef SF_EXPERIMENT
#include <cstdlib>
static int ds_cfg(const char *n, int d) { const char *v = getenv(n); return v ? atoi(v) : d; }
#define DS_MINPART ds_cfg("DS_MINPART", 3)
#define DS_MAXPARTS ds_cfg("DS_MAXPARTS", 2)
#define DS_MINLEN ds_cfg("DS_MINLEN", 7)
#define DS_STOP ds_cfg("DS_STOP", 1)
#define DS_NAMES ds_cfg("DS_NAMES", 1)
#define DS_ON ds_cfg("DS_ON", 1)
#define WJ_ON ds_cfg("WJ_ON", 1)
#define DS_SHORT ds_cfg("DS_SHORT", 4)
#define DS_TWO ds_cfg("DS_TWO", 1)
#define DS_FUNC ds_cfg("DS_FUNC", 0)
#else
// Splitting a glued unknown word into dictionary words (DS_ON) is built but switched off: on 22 000 common English words that are
// not in the dictionary it splits 0.9% of them (UP DATED, OUT COME, BE LOVED ...), and it repairs only a few percent more glued
// word boundaries than the abbreviation rules do. Joining fragments of one word (WJ_ON: ANTEN NA, WORK ED) is on: it repairs about
// two thirds of the words split inside and added no wrong change on the test texts.
#define DS_MINPART 3
#define DS_MAXPARTS 2
#define DS_MINLEN 7
#define DS_STOP 1
#define DS_NAMES 1
#define DS_ON 0
#define WJ_ON 1
#define DS_SHORT 4
#define DS_TWO 1
#define DS_FUNC 1
#endif

namespace spacefix {

namespace {

// ---- vocabulary ----------------------------------------------------------------------------------------------
// CW abbreviations and procedural words (2+ characters). The first group is "strong": it may be split off a glued word.
const char *const STRONG[] = {
	"CQ", "DE", "TEST", "TU", "PSE", "PLS", "TNX", "TKS", "QSL", "QTH", "QRZ", "QRM", "QRN", "QRP", "QSB", "QSO", "QSY",
	"RST", "UR", "OP", "NAME", "AGN", "HW", "HPE", "CUAGN", "CUL", "GL", "GM", "GA", "GE", "GN", "KN", "BK", "SK", "ES",
	"FB", "VY", "73", "88", "CPY", "HR", "RIG", "ANT", "PWR", "WX", "TEMP", "5NN", "OM", "YL", "XYL", "DX", "QRL", "QRS",
	"QRQ", "QRT", "QRX", "QRV", "QRU", "QSX", "QSO", "RPT", "FM", "FER", "WID", "WKD", "WKG", "SRI", "HI", "HVY",
	"DSW", "599", "589", "579", "569", "BT",
	"QRG", "QRK", "QRO", "QSA", "QSK", "QSP", "QST", "QTC", "QTR", 0
};
// other abbreviations from the CW list: known words, but not split off other words
const char *const WORDS[] = {
	"ABT", "ADR", "ANR", "ARND", "BCI", "BCNU", "BN", "BTR", "BTU", "BUG", "BURO", "B4", "CBA", "CFM", "CK", "CL", "CLG",
	"CONDX", "COS", "CS", "CTL", "CUD", "CUZ", "CW", "CX", "DN", "DR", "ENUF", "FREQ", "FWD", "GG", "GND", "GUD", "GX",
	"HEE", "HV", "II", "IMP", "LID", "MH", "MILS", "MNI", "MSG", "NIL", "NR", "NW", "NX", "OB", "OC", "OK", "OT", "OTC",
	"PX", "RCVR", "RFI", "RPRT", "RTTY", "RX", "SAE", "SASE", "SED", "SEZ", "SFR", "SIG", "SIGS", "SKED", "SN", "SNR",
	"SSB", "STN", "TFC", "TMW", "TRE", "TVI", "TX", "TXRX", "TXT", "UFB", "URS", "VX", "WA", "WB", "WDS", "WL", "WUD",
	"XCVR", "XMTR", "YR", "ZX", "33", "44", "55", "72", "77", "99", "AR", "AS", "SIGN",
	// -- more abbreviations
	"BCL", "CS", "CLG", "SVC", "SINE", "GD", "CU",
	"MTR", "MTRS", "FT", "DB", "KHZ", "MHZ", "KW", "WATTS", "VOLTS", "AMPS", "DEG",
	"SER", "EXCH", "ZN", "ZONE", "WPM", "HIHI", "XMAS", "HERE",
	// -- transceivers and makers (multi-word names are listed word by word: HY GAIN, FORCE 12, OM POWER, RM ITALY, HI MOUND)
	"YAESU", "ICOM", "KENWOOD", "ELECRAFT", "FLEX", "HERMES", "ANAN", "FLEXRADIO", "APACHE", "XIEGU", "BITX", "USDX", "QCX", "QMX",
	"M0NKA", "ELAD", "TENTEC",
	"DIAMOND", "COMET", "HUSTLER", "HY", "GAIN", "CUSHCRAFT", "MOSLEY", "STEPPIR", "OPTIBEAM", "ULTRABEAM", "FORCE", "BUTTERNUT",
	"BUDDIPOLE", "CHAMELEON", "SOTABEAM", "WIMO", "SIRIO", "PROXEL", "INNOANTENNA", "SPIDERBEAM", "ACOM", "AMERITRON", "SPE",
	"POWER", "ALPHA", "RM", "ITALY", "HLA", "HEATHKIT", "JUMBO", "MERCURY", "MFJ", "LDG", "PALSTAR", "PALOMAR", "SGC", "DAIWA",
	"NISSEI", "BIRD", "ALINCO", "BENCHER", "BEGALI", "VIBROPLEX", "KENT", "SCHURR", "N3ZN", "PALM", "GHD", "MOUND", "PUTIKEEG",
	"HEIL", "INRAD", "MICROHAM", "TIGERTRONICS", "DIGIRIG", "TIMEWAVE", "AOR", "BELDEN", "ANDREW", "POLYPHASER",
	// -- weather (C and F alone are not listed: a known single letter would stop "C Q" from being joined)
	"WX", "TEMP", "TEMPERATURE", "DEGS", "CEL", "FAHR", "WARM", "HOT", "COLD", "COOL", "CHILLY", "FREEZING", "FRZ",
	"SUN", "SUNNY", "CLR", "CLEAR", "CLDY", "CLOUDY", "PTLY", "OVERCAST", "OVC", "FINE", "FAIR", "NICE", "MILD",
	"RAIN", "RN", "RAINING", "SHWRS", "SHOWERS", "DRIZZLE", "SNOW", "SNW", "SNOWING", "SLEET", "HAIL", "FOG", "FOGGY",
	"MIST", "HAZE", "HAZY", "HUMID", "DRY", "WET", "WIND", "WND", "WINDY", "BREEZE", "BREEZY", "CALM", "GUSTY", "GALE",
	"STORM", "THUNDER", "LIGHTNING",
	// -- more words by topic (single letters like C and R are not listed: a known single letter would stop joins such as "C Q")
	// -- operator data, antennas
	"AGE", "OPERATOR", "HANDLE", "LICENSE", "LICENCE", "CLASS", "MEMBER", "CLUB", "ASSOCIATION", "FAMILY", "SON",
	"DAUGHTER", "WIFE", "JOB", "WORK", "PROFESSION", "RETIRED", "STUDENT", "FIRST", "SECOND", "THIRD", "ANTENNA", "YAGI",
	"BEAM", "ELEMENT", "VERTICAL", "ENDFED", "DIPOLE", "SLOPER", "SLOPED", "TRAP", "INVERTED", "LOOP", "DELTA",
	"MAGNETIC", "MAGLOOP", "HELICAL", "SHORTEN", "SHORTENED", "MULTIBAND", "FAN", "LADDER", "TWINWIRE", "TWINLEAD",
	"TWIN", "CABLE", "FEED", "FEEDER", "COAX", "MONOBANDER", "QUAD",
	// -- propagation and radio conditions
	"PROPAGATION", "PROP", "OPEN", "OPENING", "CLOSED", "BAND", "BANDS", "SKIP", "SKIPZONE", "FADING", "NOISE", "STATIC",
	"INTERFERENCE", "SIGNAL", "STRENGTH", "MULTIPATH", "EME", "IONOSPHERE", "MUF", "LUF", "DAY", "NIGHT", "SUNRISE",
	"SUNSET", "SOLAR", "SUNSPOT", "FLARE", "AURORA", "TEP",
	// -- emission types and operating technique
	"AM", "FT8", "FT4", "PSK", "DIGITAL", "ANALOG", "BREAK", "FULL", "SEMI", "SPLIT", "SIMPLEX", "DUPLEX", "BEACON",
	"CONTEST", "PILEUP", "DXCC", "SCHEDULE", "LOTW", "EQSL",
	// -- correspondence
	"THANKS", "PLEASE", "AGAIN", "REPEAT", "CONFIRM", "CORRECT", "ROGER", "UNDERSTAND", "MESSAGE", "INFO", "REQUEST",
	"REQ", "QUESTION", "ANSWER", "COPY", "READ", "SORRY", "WAIT", "READY", "GO", "AHEAD",
	// -- activity
	"DXING", "DXER", "CONTESTING", "CONTESTER", "AWARD", "DIPLOMA", "ACTIVATOR", "ACTIVATION", "HUNTING", "HUNTER",
	"POTA", "SOTA", "IOTA", "WWFF", "FIELD", "EXPEDITION", "DXPEDITION", "ROVER", "PORTABLE", "MOBILE", "MARITIME",
	"QRPP", "LOG", "LOGBOOK", "CHECKLOG", "MULTIPLIER", "POINTS", "RANKING", "SCORE",
	// -- geography
	"COUNTRY", "STATE", "REGION", "CITY", "TOWN", "VILLAGE", "ISLAND", "MOUNTAIN", "EUROPE", "ASIA", "AFRICA", "NORTH",
	"SOUTH", "EAST", "WEST", "GRID", "LOCATOR", "SQUARE", "CONTINENT", "BORDER", "COAST", "LATITUDE", "LONGITUDE", "WAZ",
	"ITU",
	// -- time and dates
	"TODAY", "TOMORROW", "YESTERDAY", "MORNING", "AFTERNOON", "EVENING", "MIDNIGHT", "UTC", "GMT", "LOCAL", "DATE",
	"TIME", "HOUR", "MINUTE", "WEEK", "MONTH", "YEAR", "WEEKEND", "NOW", "LATER", "EARLY", "LATE",
	// -- greetings
	"HELLO", "GREETINGS", "BEST", "REGARDS", "FRIEND", "FRIENDSHIP", "PLEASURE", "HAPPY", "GLAD", "HEALTH", "HEALTHY",
	"SUCCESS", "GOOD", "LUCK", "MERRY", "CHRISTMAS", "NEW", "CONGRATULATIONS", "CONGRATS",
	// -- languages
	"ENGLISH", "FRENCH", "GERMAN", "POLISH", "ITALIAN", "LANGUAGE", "SLOW", "FAST", "DIFFICULT", "EASY", "SPELL",
	"SPELLING", "PHONETIC", "ALPHABET", "LETTER", "WORD", "PREFIX", "SUFFIX",
	// -- daily life and interests
	"RADIO", "HAM", "ELECTRONICS", "ELECTRONIC", "COMPUTER", "COMPUTING", "SOFTWARE", "HARDWARE", "INTERNET", "WEB",
	"SCIENCE", "TECHNOLOGY", "MUSIC", "SPORT", "TRAVEL", "HOLIDAY", "PHOTOGRAPHY", "HISTORY", "POLITICS", "WEATHER",
	"NATURE", "FISHING", "SAILING",
	// -- power and station infrastructure
	"SUPPLY", "VOLTAGE", "CURRENT", "BATTERY", "ACCUMULATOR", "PANEL", "GENERATOR", "MAINS", "AC", "DC", "GROUND",
	"EARTH", "CONNECTOR", "PLUG", "TOWER", "MAST", "ROTATOR",
	// -- faults and problems
	"PROBLEM", "TROUBLE", "FAULT", "FAILURE", "BROKEN", "DAMAGE", "REPAIR", "FIX", "CHECK", "WEAK", "STRONG",
	"DISTORTION", "INTERMITTENT", "WORKING",
	0
};

std::set<std::string> &strong_set() { static std::set<std::string> s; if (s.empty()) for (const char *const *p = STRONG; *p; p++) s.insert(*p); return s; }
std::set<std::string> &word_set()   { static std::set<std::string> s; if (s.empty()) { for (const char *const *p = WORDS; *p; p++) s.insert(*p); for (const char *const *p = EN_WORDS; *p; p++) s.insert(*p);
		for (const char *const *p = IC_RIG; *p; p++) s.insert(*p); for (const char *const *p = IC_PLACES; *p; p++) s.insert(*p); for (const char *const *p = IC_EN; *p; p++) s.insert(*p); } return s; }
std::set<std::string> &place_set() { static std::set<std::string> s; if (s.empty()) for (const char *const *p = IC_PLACES; *p; p++) s.insert(*p); return s; }

bool is_alpha(char c) { return c >= 'A' && c <= 'Z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alnum(char c) { return is_alpha(c) || is_digit(c); }

}	// namespace

// BASE, BASE/SUFFIX and PREFIX/BASE (SP/DL8E, F7/DL8E, EA8/DL8E ...): syntax from callid::split_call
bool is_callsign(const std::string &s)
{
	if (callid::prefix_class(s) == 1) return false;	// RX text only
	callid::parts p;
	return callid::split_call(s, p);
}

namespace {

bool is_report(const std::string &s)
{
	if (s.size() != 3) return false;
	return s[0] >= '1' && s[0] <= '5' && ((s[1] >= '1' && s[1] <= '9') || s[1] == 'N') && ((s[2] >= '1' && s[2] <= '9') || s[2] == 'N');
}
bool is_strong(const std::string &s) { return strong_set().count(s) != 0; }
// regular inflection of a dictionary word (the dictionaries list base forms only): plural / 3rd person -S, -ES, -IES; -ED / -D / -IED;
// -ING; -ER / -ERS (comparatives, agent nouns). Spelling changes handled: lost E (USING, CLOSED), doubled consonant (RUNNING), Y -> I (TRIED).
// The base form must be a dictionary word or an abbreviation of the lists of this file (4+ letters before -S/-ES).
bool in_base(const std::string &b) { return word_set().count(b) != 0 || strong_set().count(b) != 0; }
bool is_inflected(const std::string &w)
{
	const size_t n = w.size();
	if (n < 5 || n > 14) return false;
	for (size_t i = 0; i < n; i++) if (!is_alpha(w[i])) return false;
	if (w[n-1] == 'S' && w[n-2] != 'S') {
		if (n >= 7 && w.compare(n - 3, 3, "IES") == 0 && w.size() - 3 + 1 >= 4 && in_base(w.substr(0, n - 3) + "Y")) return true;
		if (w.compare(n - 2, 2, "ES") == 0 && n - 2 >= 4 && in_base(w.substr(0, n - 2))) return true;
		if (n - 1 >= 4 && in_base(w.substr(0, n - 1))) return true;
	}
	static const char *const suf[] = { "ING", "ERS", "ED", "ER", 0 };
	for (const char *const *q = suf; *q; q++) {
		const size_t l = strlen(*q);
		if (n < l + 2 || w.compare(n - l, l, *q) != 0) continue;		// 2-letter base: GOING; 3-letter by lost E: USING
		const std::string b = w.substr(0, n - l);
		if ((b.size() >= 3 || b == "GO") && in_base(b)) return true;
		if (b.size() >= 2 && in_base(b + "E")) return true;
		if (b[b.size()-1] == b[b.size()-2] && in_base(b.substr(0, b.size() - 1))) return true;			// RUNNING
		if (b[b.size()-1] == 'I' && in_base(b.substr(0, b.size() - 1) + "Y")) return true;			// TRIED
	}
	return false;
}
// the ending of an inflected form: never split off ("ANTENNA S", "WORK ED", "SEND ING", "WEAK ER")
bool is_suffix_part(const std::string &s)
{
	return s == "S" || s == "ES" || s == "D" || s == "ED" || s == "R" || s == "ER" || s == "ERS" || s == "ING" || s == "INGS" || s == "LY";
}
bool is_dictword(const std::string &s) { return is_strong(s) || word_set().count(s) != 0 || s == "K" || s == "R" || s == "N" || names::is_name(s) || is_inflected(s); }
// token that needs no correction
bool is_known(const std::string &s) { return is_dictword(s) || is_report(s) || is_callsign(s); }
// token accepted as a part of a split
bool is_part(const std::string &s) { return s.size() >= 2 && (is_strong(s) || is_report(s) || is_callsign(s)); }

// ---- rules ---------------------------------------------------------------------------------------------------
const size_t MAXLEN = 16;

// Call signs that occur at least twice as whole words in the text being corrected (set by retro()): a glued token is never cut into
// two different call signs unless one of them is such a confirmed call sign (evidence), see try_split().
std::set<std::string> g_conf;

// ---- noise: runs of E T I A N M S that are not text ------------------------------------------------------------
// A weak or empty channel is read as E T I ... : such a run is not text and is hidden by the correction ("PSE KEEE" -> "PSE K").
// How hard noise is rejected follows by itself (NOISE REJECT "Auto" of the IC-705 decoder): the share of junk words among the received
// letters is measured over ~20 s; every 5 s the level moves one step: up above 18 % junk, down below 10 % (or when little arrives).
// Level 1: runs of E T I; 2: also short pieces of E T I A N M S; 3: also any run of 3+ letters of these that is not a word of the lists.
bool is_stop(const std::string &s);
int g_noise_up = 0;				// 0: level 2 (normal), 1..2: level 3 (high)
unsigned g_junk = 0, g_all = 0;
long long g_noise_checked = 0;
std::string g_heard_w;
bool junk_word(const std::string &w)
{
	if (w.empty()) return false;
	for (size_t i = 0; i < w.size(); i++) if (!strchr("ETIANMS", w[i])) return false;
	return w.size() < 2 || !(is_dictword(w) || is_report(w));
}
int noise_lvl() { return g_noise_up ? 3 : 2; }
// marks of a letter: the noise pieces are made of short letters
unsigned marks_of(char c)
{
	static const char m[] = "24431434243422344331343444";
	return is_alpha(c) ? (unsigned)(m[c - 'A'] - '0') : 5;
}
bool noise_piece(const std::string &s, int more)
{
	unsigned sum = 0; bool only = true;
	for (size_t i = 0; i < s.size(); i++) {
		unsigned m = marks_of(s[i]); sum += m;
		if (m > 1 && s[i] != 'I' && !(more && (m == 2 || s[i] == 'S'))) only = false;
	}
	const size_t n = s.size();
	if (more < 2 && n >= 2 && (is_dictword(s) || is_stop(s))) return false;		// IT IS AT MA is text
	if (more > 1) return only && 2 * sum <= 3 * n && (n < 2 || !(is_dictword(s) || is_report(s)));
	return only || (more == 1 && n >= 8 && 20 * sum <= 33 * n);
}
// removes the noise runs from v[from..]; returns how many words were removed
size_t hide_noise(std::vector<std::string> &v, size_t from)
{
	size_t removed = 0;
	for (int more = 0; more < noise_lvl(); more++) {
		size_t i = from;
		while (i < v.size()) {
			size_t j = i, count = 0, words = 0;
			while (j < v.size() && noise_piece(v[j], more) && !is_strong(v[j])) { count += v[j].size(); words++; j++; }
			bool hide = more > 1 ? count >= 3
			          : more ? (words >= 3 && 2 * count <= 3 * words) || (words >= 4 && count <= 2 * words)
			          : count >= 3 && (words >= 2 || count > 4);
			if (hide && words) { v.erase(v.begin() + i, v.begin() + j); removed += words; }
			else i = j > i ? j : i + 1;
		}
	}
	// the noise behind the K of an over (PSE KEEE, SP9ABC KTE) or behind TU stays out of the text
	for (size_t i = from; i < v.size(); i++) {
		const std::string &t = v[i];
		if (t.size() >= 4 && t[0] == 'K') {
			bool all = true;
			for (size_t q = 1; q < t.size(); q++) if (!strchr("ETI", t[q])) all = false;
			if (all && !is_dictword(t)) { v[i] = "K"; removed++; }
		}
	}
	return removed;
}
// a damaged copy of a call sign that was received several times (OE6W for OE6JTD): at most one wrong character and the rest only lost
bool damaged_copy(const std::string &w, const std::string &c)
{
	const size_t k = w.size(), len = c.size();
	if (k < 4 || k > len + 1) return false;
	size_t a = 0, b = 0;
	while (a < k && a < len && w[a] == c[a]) a++;
	while (b < k - a && b < len - a && w[k - 1 - b] == c[len - 1 - b]) b++;
	if (a + b < 3 || (a + b == len && w[k - 1] != 'K') || 2 * (a + b) < len) return false;
	return k - a - b <= 1 && len - a - b <= 3;
}
std::set<std::string> g_seen;	// the whole words of the text being corrected (a piece that occurs as a word elsewhere in the text is accepted: RAM)
bool plain_call(const std::string &p) { return p.size() >= 4 && is_callsign(p) && !is_strong(p) && !is_report(p); }

// Plain English function words and units. A call sign is never built from them: "A 20M", "IN 2 HRS", "TO 2 HRS", "OR 2 SO", "W4 ON",
// "S7 DUE" and "SP9 AREA" are text, not call signs (found by testing the correction on a plain English QSO text).
bool is_stop(const std::string &s)
{
	static const char *const w[] = {
		"A", "I", "AN", "AS", "AT", "BE", "BY", "DO", "HE", "IF", "IN", "IS", "IT", "ME", "MY", "NO", "OF", "ON", "OR", "SO", "TO",
		"UP", "US", "WE", "ALL", "AND", "ANY", "ARE", "BUT", "CAN", "DAY", "DID", "DUE", "FOR", "GET", "HAD", "HAS", "HER", "HIM",
		"HIS", "HOW", "HRS", "ITS", "LET", "MAY", "NEW", "NOT", "NOW", "OLD", "ONE", "OUR", "OUT", "OWN", "SAY", "SEE", "SHE",
		"THE", "TOO", "TWO", "USE", "WAS", "WAY", "WHO", "WHY", "YES", "YET", "YOU", "AREA", "FROM", "HAVE", "THAT", "THIS",
		"WITH", "WILL", "YOUR", "WHEN", "WHAT", 0 };
	for (const char *const *p = w; *p; p++) if (s == *p) return true;
	return false;
}
// a number with a unit: 20M, 100W, 14C, 15M, 700M, 3KHZ ...
bool is_unit(const std::string &s)
{
	size_t i = 0;
	while (i < s.size() && is_digit(s[i])) i++;
	if (i == 0 || i == s.size()) return false;
	const std::string u = s.substr(i);
	return u == "M" || u == "W" || u == "C" || u == "K" || u == "KHZ" || u == "MHZ" || u == "FT" || u == "HRS" || u == "PCT" ||
	       u == "MPH" || u == "DEG" || u == "DB" || u == "KW" || u == "WATTS" || u == "MI";
}
// a call sign has 1 to 3 letters after the last digit (the base call; a suffix after a slash is ignored)
bool call_suffix_ok(const std::string &j)
{
	std::string b = j.substr(0, j.find('/'));
	size_t k = b.find_last_of("0123456789");
	return k != std::string::npos && b.size() - k - 1 <= 3;
}
// may these pieces be joined into a call sign? (never English words or units)
bool call_join_ok(const std::string &j, const std::string &a, const std::string &b, const std::string &c = std::string())
{
	if (is_stop(a) || is_stop(b) || is_unit(a) || is_unit(b)) return false;
	if (!c.empty() && (is_stop(c) || is_unit(c))) return false;
	return call_suffix_ok(j);
}

// returns true if p0/p1 were joined into p0
bool try_join(std::string &p0, const std::string &p1)
{
	if (p0.empty() || p1.empty() || p0.size() + p1.size() > MAXLEN) return false;
	// the slash always glues (not to a report or a lone number: "599 / P", "1 / P")
	if ((p0[p0.size()-1] == '/' && is_alnum(p1[0])) || (p1[0] == '/' && is_alnum(p0[p0.size()-1]))) {
		std::string other = p0[p0.size()-1] == '/' ? p0.substr(0, p0.size() - 1) : p0;
		bool num = !other.empty();
		for (size_t q = 0; q < other.size(); q++) if (!is_digit(other[q])) num = false;
		if (num) return false;
		p0 += p1;
		return true;
	}
	std::string j = p0 + p1;
	if (is_report(j) && p0.size() == 1 && is_digit(p0[0])) { p0 = j; return true; }
	// fragments of an ordinary word: ANTEN + NA, WORK + ED, SEND + ING (at least one piece is no word, the whole is a dictionary word
	// or an inflected form; two real words are never joined)
	if (WJ_ON && j.size() >= 5 && p0.size() >= 2 && p1.size() >= 2) {
		bool alpha = true;
		for (size_t i = 0; i < j.size(); i++) if (!is_alpha(j[i])) alpha = false;
		if (alpha && !((is_known(p0) || is_stop(p0)) && (is_known(p1) || is_stop(p1))) && !is_suffix_part(p0) && is_dictword(j) && !names::is_name(j)) { p0 = j; return true; }
	}
	if (p0.size() > 4 || p1.size() > 5) return false;
	if (is_known(p0)) return false;
	if (is_known(p1)) {
		// e.g. "CUA" + "GN": only a longer CW abbreviation may swallow a short known tail (a call sign may not: "DL8 K" is a call sign + K)
		if (p1.size() >= 2 && p1.size() <= 3 && j.size() >= 4 && is_strong(j) && p0.size() >= 2) { p0 = j; return true; }
		return false;
	}
	if (is_strong(j) || (is_callsign(j) && call_join_ok(j, p0, p1))) { p0 = j; return true; }
	return false;
}

// a part of a glued token: CW abbreviation, report, 73 / 88 or a call sign (never an ordinary English word, never a name)
bool is_item(const std::string &s)
{
	if (s.size() < 2) return false;
	if (is_strong(s) || is_report(s)) return true;
	static std::set<std::string> ab;
	if (ab.empty()) for (const char *const *q = WORDS; *q; q++) ab.insert(*q);
	if (ab.count(s)) return true;
	return s.size() >= 4 && is_callsign(s);
}
// a delimiter: after it a space is certain (TU, 73, 88, reports and the other procedural abbreviations of the strong list)
bool is_delim(const std::string &s) { return is_strong(s) || is_report(s); }

// splits a glued token; returns the parts (empty if nothing to do)
std::vector<std::string> try_split(const std::string &t0)
{
	std::vector<std::string> out;
	// a question mark ends a word: QTH?FB -> QTH? FB, DL8E?73 -> DL8E? 73
	{
		size_t q = t0.find('?');
		if (q != std::string::npos && q + 1 < t0.size() && t0.find_first_not_of('?') != std::string::npos) {
			size_t b = 0;
			for (size_t i = 0; i < t0.size(); i++)
				if (t0[i] == '?' && i + 1 < t0.size() && t0[i + 1] != '?') { out.push_back(t0.substr(b, i + 1 - b)); b = i + 1; }
			if (out.size() >= 1 && b < t0.size()) {
				out.push_back(t0.substr(b));
				std::vector<std::string> fin;
				for (size_t i = 0; i < out.size(); i++) {
					std::vector<std::string> sub = try_split(out[i]);
					if (sub.empty()) fin.push_back(out[i]); else fin.insert(fin.end(), sub.begin(), sub.end());
				}
				return fin;
			}
			out.clear();
		}
	}
	std::string t = t0, tail;
	while (!t.empty() && t[t.size() - 1] == '?') { tail += '?'; t.erase(t.size() - 1); }	// FBTU? -> FB TU?
	size_t n = t.size();
	if (n < 4 || n > MAXLEN || is_known(t)) return out;
	for (size_t i = 0; i < n; i++) if (!is_alnum(t[i]) && t[i] != '/') return out;
	// CQ ... DE glued around something unknown: CQRFES11DE -> CQ RFES11 DE
	if (n >= 7 && t.compare(0, 2, "CQ") == 0 && t.compare(n - 2, 2, "DE") == 0) {
		std::string mid = t.substr(2, n - 4);
		if (mid.size() >= 2) { out.push_back("CQ"); out.push_back(mid); out.push_back("DE"); return out; }
	}
	// the whole token made of known parts (fewest parts): TU73SK -> TU 73 SK, 599TU -> 599 TU, FBTU -> FB TU
	// fewest parts; between equal splits the one with keywords / reports is preferred to one with a loose call sign
	// (TU + UX2HB + 5NN, not TU + UX2H + B5NN): a call sign piece costs a little more
	std::vector<int> cnt(n + 1, 100000), prev(n + 1, -1);
	cnt[0] = 0;
	for (size_t e = 2; e <= n; e++)
		for (size_t b = 0; b + 2 <= e; b++) {
			if (cnt[b] >= 100000) continue;
			const std::string pc = t.substr(b, e - b);
			if (b > 0 && is_suffix_part(pc)) continue;	// TUES is not TU + ES, WORKED is not WORK + ED
			if (!is_item(pc)) continue;
			const int w = (is_strong(pc) || is_report(pc)) ? 100 : 101;
			if (cnt[b] + w < cnt[e]) { cnt[e] = cnt[b] + w; prev[e] = (int)b; }
		}
	if (cnt[n] >= 200 && cnt[n] < 100000) {
		std::vector<std::string> parts;
		for (size_t e = n; e > 0; e = (size_t)prev[e]) parts.insert(parts.begin(), t.substr(prev[e], e - prev[e]));
		bool delim = false;
		// split when every part is a CW abbreviation / report / call sign (as before), or when one part is TU, 73, 88, a report
		// or a call sign: GEAR and DROP are words (GE + AR, DR + OP), TU73SK is not
		bool allp = true;
		for (size_t i = 0; i < parts.size(); i++) {
			if (!is_part(parts[i])) allp = false;
			if (parts[i] == "TU" || parts[i] == "73" || parts[i] == "88" || is_report(parts[i]) || (parts[i].size() >= 4 && is_callsign(parts[i]))) delim = true;
		}
		if (allp) delim = true;
		// normal CW gluing stays: VY73, TNX73, FB73 (the first part is not TU), RST599, UR599
		if (parts.size() == 2 && (parts[1] == "73" || parts[1] == "88") && parts[0] != "TU") delim = false;
		if (parts.size() == 2 && (parts[0] == "RST" || parts[0] == "UR") && is_report(parts[1])) delim = false;
		// two different plain call signs side by side (SZ8H + Z8EYP) are most likely one garbled word, not two stations: cut only when
		// the two are identical (DL8EDL8E) or one of them is a confirmed call sign
		for (size_t i = 0; i + 1 < parts.size(); i++)
			if (plain_call(parts[i]) && plain_call(parts[i + 1]) && parts[i] != parts[i + 1] && !g_conf.count(parts[i]) && !g_conf.count(parts[i + 1])) delim = false;
		if (delim) {
			for (size_t i = 0; i + 1 < parts.size(); i++)	// RST599 / UR599 stay glued
				if ((parts[i] == "RST" || parts[i] == "UR") && is_report(parts[i + 1])) { parts[i] += parts[i + 1]; parts.erase(parts.begin() + i + 1); }
			if (!tail.empty()) parts.back() += tail;
			return parts;
		}
	}
	return out;
}

// ---- glued ordinary words: "WORKEDFB" is handled above, "SUNNYAND" -> "SUNNY AND" here -------------------------------------------
// An unknown plain word is split when it is built from known words in exactly one way. Every part is a dictionary word (an
// abbreviation, a word of the English list, a name, an inflected form, an English function word); the ending of an inflected form
// is never split off (ANTENNA S, WORK ED, SEND ING, WEAK ER).

bool ds_part_ok(const std::string &p, bool first)
{
	if (is_suffix_part(p)) return false;
	// a short part (up to 3 letters) must be an English function word: abbreviations like ANT, ITS or DE would cut real words
	// (ASSIST ANT, DE SERVES)
	if (p.size() <= 3) return p.size() >= 2 && (p.size() >= 3 || (DS_TWO && first)) && DS_STOP && is_stop(p);
	if (!DS_NAMES && names::is_name(p)) return false;
	return is_dictword(p);
}
void ds_enum(const std::string &t, size_t from, std::vector<std::string> &cur, std::vector<std::vector<std::string> > &res, int maxparts)
{
	if (res.size() > 1) return;
	if (from == t.size()) { if (cur.size() >= 2) res.push_back(cur); return; }
	if ((int)cur.size() >= maxparts) return;
	for (size_t e = from + 2; e <= t.size(); e++) {
		std::string p = t.substr(from, e - from);
		if (!ds_part_ok(p, cur.empty())) continue;
		cur.push_back(p);
		ds_enum(t, e, cur, res, maxparts);
		cur.pop_back();
	}
}
std::vector<std::string> dict_split(const std::string &t)
{
	std::vector<std::string> out;
	if (!DS_ON || t.size() < (size_t)DS_MINLEN || t.size() > MAXLEN) return out;
	for (size_t i = 0; i < t.size(); i++) if (!is_alpha(t[i])) return out;
	if (is_known(t) || is_stop(t)) return out;
	std::vector<std::vector<std::string> > res;
	std::vector<std::string> cur;
	ds_enum(t, 0, cur, res, DS_MAXPARTS);
	if (res.size() != 1) return out;
	// two long words are most likely a real compound (MICROCONTROLLERS, SUNSHINE): one part must be short (a function word, an abbreviation)
	size_t mn = 99;
	for (size_t i = 0; i < res[0].size(); i++) mn = std::min(mn, res[0][i].size());
	if (DS_SHORT > 0 && mn > (size_t)DS_SHORT) return out;
	if (DS_FUNC) {
		bool fn = false;
		for (size_t i = 0; i < res[0].size(); i++) if (is_stop(res[0][i]) || is_strong(res[0][i])) fn = true;
		if (!fn) return out;
	}
	out = res[0];
	return out;
}

// ---- state ---------------------------------------------------------------------------------------------------
bool g_on = false;
std::string g_cur;				// word being received
std::deque<std::string> g_pend;		// completed words that may still be corrected
std::deque<char> g_recent;			// history of "was changed" for the last tokens (control condition)
int g_suspend = 0;				// tokens left without corrections
std::chrono::steady_clock::time_point g_last;
bool g_have_last = false;

long long now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void note(bool changed)
{
	g_recent.push_back(changed ? 1 : 0);
	if (g_recent.size() > 20) g_recent.pop_front();
	int c = 0;
	for (size_t i = 0; i < g_recent.size(); i++) c += g_recent[i];
	// control condition: if the corrector changes many tokens in a row the text is probably not CW text we understand
	if (g_recent.size() >= 12 && c >= 8) { g_suspend = 12; g_recent.clear(); }
}

// emits the first pending word (after corrections) into out
void emit_front(std::string &out)
{
	std::string w = g_pend.front();
	g_pend.pop_front();
	out += w;
	out += ' ';
}

// applies the rules to the front of the queue; emits words that are final
void run_rules(std::string &out, bool flush)
{
	while (!g_pend.empty()) {
		if (g_suspend > 0) { g_suspend--; emit_front(out); continue; }
		if (g_pend.size() >= 2) {
			std::string j = g_pend[0];
			if (try_join(j, g_pend[1])) {
				g_pend.pop_front();
				g_pend[0] = j;
				note(true);
				continue;		// the joined word may join again / may be split
			}
		}
		std::vector<std::string> parts = try_split(g_pend[0]);
		if (!parts.empty()) {
			g_pend.pop_front();
			// the parts are final (they are emitted without further joining)
			for (size_t i = 0; i < parts.size(); i++) { out += parts[i]; out += ' '; }
			note(true);
			continue;
		}
		if (g_pend.size() >= 2 || flush) { note(false); emit_front(out); continue; }
		break;
	}
}

void complete_word()
{
	if (!g_cur.empty()) { g_pend.push_back(g_cur); g_cur.clear(); }
}

}	// namespace

void enable(bool on) { g_on = on; if (!on) reset(); }
bool enabled() { return g_on; }
void reset() { g_cur.clear(); g_pend.clear(); g_recent.clear(); g_suspend = 0; g_have_last = false; }

std::string process(const std::string &in)
{
	if (!g_on) {
		if (g_cur.empty() && g_pend.empty()) return in;
		// switched off while words were held back: release them first
		std::string out;
		complete_word();
		run_rules(out, true);
		reset();
		return out + in;
	}
	std::string out;
	for (size_t i = 0; i < in.size(); i++) {
		char c = in[i];
		if (c == ' ' || c == '\t') { complete_word(); }
		else if (c == '\n' || c == '\r') {
			complete_word();
			run_rules(out, true);
			out += c;
		} else
			g_cur += c;
	}
	if (!in.empty()) { g_last = std::chrono::steady_clock::now(); g_have_last = true; }
	run_rules(out, false);
	// idle: show the words that are held back
	if (in.empty() && g_have_last && (!g_cur.empty() || !g_pend.empty()) &&
	    std::chrono::steady_clock::now() - g_last > std::chrono::milliseconds(2000)) {
		complete_word();
		run_rules(out, true);
		g_have_last = false;
	}
	return out;
}

namespace {
// A PREFIX/CALL broken up by spaces: "EA 8 / DL8E", "SP /DL8E", "F7/ DL8E" (2..4 tokens with exactly one slash whose
// concatenation is a valid PREFIX/CALL; the prefix is separated from its digit by callid::split_call). Returns the
// number of tokens used (0 = nothing to join).
size_t join_prefix_call(const std::vector<std::string> &tok, size_t i, std::string &out)
{
	std::string j;
	for (size_t len = 1; len <= 4 && i + len <= tok.size(); len++) {
		const std::string &t = tok[i + len - 1];
		if (t.size() > 8) return 0;
		j += t;
		if (j.size() > 14) return 0;
		if (len < 2 || std::count(j.begin(), j.end(), '/') != 1) continue;
		callid::parts p;
		if (!callid::split_call(j, p) || p.prefix.empty() || callid::prefix_class(j) == 1) continue;
		bool ok = true;
		for (size_t k = 0; k + 1 < len; k++) if (is_known(tok[i + k])) ok = false;	// only the pieces of one call sign
		if (!ok) continue;
		out = j;
		return len;
	}
	return 0;
}


// A call sign with a portable / mobile suffix (/P, /M, /MM, /AM, /A, /QRP) broken up by the decoder: the suffix is found first, then the
// call sign is looked for backwards and put together from the pieces in front of it: "SP9 ABC / P" -> SP9ABC/P, "EA 8 / DL8E / P",
// "SP9ABC/ P", "SP9ABC /P". A call sign built this way is trusted at once (no DE, no repetition needed). A lone K stuck to the suffix is
// cut off (the usual keying error "SP9ABC/PK" -> SP9ABC/P K, "/QRPK" -> /QRP K). Returns the number of tokens used (0 = nothing to do).
// 'out' receives the call sign (and the K / KN that was stuck to it).
bool split_sfx_end(const std::string &sx, std::string &sfx, std::string &tail)
{
	tail.clear();
	if (callid::portable_suffix(sx)) { sfx = sx; return true; }
	if (sx.size() >= 2 && sx[sx.size() - 1] == 'K' && callid::portable_suffix(sx.substr(0, sx.size() - 1))) { sfx = sx.substr(0, sx.size() - 1); tail = "K"; return true; }
	if (sx.size() >= 3 && sx.compare(sx.size() - 2, 2, "KN") == 0 && callid::portable_suffix(sx.substr(0, sx.size() - 2))) { sfx = sx.substr(0, sx.size() - 2); tail = "KN"; return true; }
	return false;
}
bool portable_piece_ok(const std::string &f, bool only)
{
	if (f.empty() || f.size() > 8) return false;
	for (size_t i = 0; i < f.size(); i++) if (!is_alnum(f[i]) && f[i] != '/') return false;
	if (only) return true;
	return !(is_stop(f) || is_unit(f) || is_strong(f) || is_report(f) || f == "K" || f == "R" || f == "N" || (f.size() >= 2 && is_dictword(f)));
}
size_t portable_join(const std::vector<std::string> &tok, size_t i, std::vector<std::string> &out)
{
	const size_t n = tok.size();
	std::string J;
	for (size_t k = 1; k <= 4 && i + k <= n; k++) {
		const std::string &last = tok[i + k - 1];
		if (!portable_piece_ok(last, k == 1)) return 0;
		J += last;
		if (J.size() > 14) return 0;
		std::string base, sx;
		size_t used = 0;
		if (J[J.size() - 1] == '/' && i + k < n) { base = J.substr(0, J.size() - 1); sx = tok[i + k]; used = k + 1; }		// SP9ABC/ P
		else if (i + k + 1 < n && tok[i + k] == "/") { base = J; sx = tok[i + k + 1]; used = k + 2; }			// SP9ABC / P
		else if (i + k < n && tok[i + k].size() > 1 && tok[i + k][0] == '/') { base = J; sx = tok[i + k].substr(1); used = k + 1; }	// SP9ABC /P
		else continue;
		std::string sfx, tail;
		if (base.empty() || !split_sfx_end(sx, sfx, tail)) continue;
		if (base[base.size() - 1] == '/' || base.find("//") != std::string::npos) continue;
		const std::string call = base + "/" + sfx;
		if (!callid::is_call_rx(call) || !call_suffix_ok(base)) continue;
		if (k >= 2 && is_known(J) && !callid::is_call_rx(J)) continue;
		out.clear();
		out.push_back(call);
		if (!tail.empty()) out.push_back(tail);
		return used;
	}
	return 0;
}
// one token "SP9ABC/PK" (suffix + stuck K): SP9ABC/P K
bool portable_glued(const std::string &t, std::vector<std::string> &out)
{
	size_t sl = t.rfind('/');
	if (sl == std::string::npos || sl == 0 || sl + 2 > t.size()) return false;
	std::string sfx, tail;
	if (!split_sfx_end(t.substr(sl + 1), sfx, tail) || tail.empty()) return false;
	const std::string call = t.substr(0, sl) + "/" + sfx;
	if (!callid::is_call_rx(call)) return false;
	out.clear(); out.push_back(call); out.push_back(tail);
	return true;
}

void apply_call(std::vector<std::string> &t, const std::string &call, size_t &changed, size_t from = 0)
{
	// a confirmed call sign that is split over 2..4 words: "DL 8 E" -> "DL8E", "EA8 DL8E" -> "EA8/DL8E" (a missing slash too)
	std::string flat = call;
	flat.erase(std::remove(flat.begin(), flat.end(), '/'), flat.end());
	for (size_t i = from; i < t.size(); i++) {
		if (t[i] == call) continue;
		for (size_t len = 2; len <= 4 && i + len <= t.size(); len++) {
			std::string j;
			for (size_t k = 0; k < len; k++) j += t[i + k];
			std::string jf = j;
			jf.erase(std::remove(jf.begin(), jf.end(), '/'), jf.end());
			if (jf.size() > flat.size()) break;
			if (jf == flat) { t[i] = call; t.erase(t.begin() + i + 1, t.begin() + i + len); changed++; break; }
		}
	}
	// ... or glued to a keyword: "DEDL8E" -> "DE DL8E", "DL8EK" stays (it is a call sign itself)
	for (size_t i = from; i < t.size(); i++) {
		size_t k = t[i].find(call);
		if (k == std::string::npos || t[i] == call) continue;
		std::string before = t[i].substr(0, k), after = t[i].substr(k + call.size());
		if (!(before.empty() || is_strong(before))) continue;
		if (!(after.empty() || is_strong(after))) continue;
		std::vector<std::string> p;
		if (!before.empty()) p.push_back(before);
		p.push_back(call);
		if (!after.empty()) p.push_back(after);
		t.erase(t.begin() + i);
		t.insert(t.begin() + i, p.begin(), p.end());
		i += p.size() - 1;
		changed++;
	}
}
}	// namespace

// ---- careful spelling correction ----------------------------------------------------------------------------
// Words that are NOT ordinary English (jargon, maker names): a near miss of such a word is a typo, not another word.
// (Tested with the 1464-word English list as candidates: 8 of 27 typos in a realistic text were fixed, but 6% of other common words
// were changed too (CAPTAIN->CERTAIN, COURT->COUNT); with cost <= 0.55 and 7+ letters 3 fixes against 0.9% changed words. Not worth it.
// Ordinary English words are not corrected without context: tested on 3000 common words, a free correction against the whole
// vocabulary changed 2% of them - RIGHT->NIGHT, FUNNY->SUNNY, TRAIN->RAIN ...)
namespace {

const char *const JARGON[] = {
	"CUAGN", "CONDX", "ALINCO", "AMERITRON", "BEGALI", "BUDDIPOLE", "CHECKLOG", "CONTESTER", "CUSHCRAFT", "DIGIRIG",
	"ELECRAFT", "ENDFED", "FLEXRADIO", "HEATHKIT", "INNOANTENNA", "INRAD", "MAGLOOP", "MICROHAM", "MONOBANDER",
	"MULTIBAND", "NISSEI", "OPTIBEAM", "PALSTAR", "POLYPHASER", "PROXEL", "PUTIKEEG", "SCHURR", "SHWRS", "SIRIO", "SKIPZONE",
	"SLOPER", "SOTABEAM", "SPIDERBEAM", "STEPPIR", "TENTEC", "TIGERTRONICS", "TIMEWAVE", "TWINLEAD", "TWINWIRE", "ULTRABEAM",
	"VIBROPLEX", "XIEGU", "YAESU", "BCNU", "XCVR", "XMTR", "RPRT", "SASE", "TNX", "TKS", 0
};
// Words of a topic: they are accepted as corrections only right after the topic word (WX ... / RIG ... / ANT ...), where the
// slot has only a few possible fillers.
const char *const WX_WORDS[] = {
	"WARM", "HOT", "COLD", "COOL", "CHILLY", "FREEZING", "SUNNY", "CLEAR", "CLOUDY", "CLDY", "OVERCAST", "FINE", "FAIR",
	"MILD", "RAIN", "RAINING", "SHOWERS", "DRIZZLE", "SNOW", "SNOWING", "SLEET", "HAIL", "FOG", "FOGGY", "MIST", "HAZE", "HAZY",
	"HUMID", "DRY", "WET", "WIND", "WINDY", "BREEZY", "CALM", "GUSTY", "GALE", "STORM", "THUNDER", "LIGHTNING", "PARTLY", 0
};
const char *const RIG_WORDS[] = {
	"YAESU", "ICOM", "KENWOOD", "ELECRAFT", "FLEX", "HERMES", "ANAN", "FLEXRADIO", "APACHE", "XIEGU", "TENTEC", "ELAD", "HEATHKIT",
	"HOMEBREW", "HOME", "MADE", "KNWD", 0
};
const char *const ANT_WORDS[] = {
	"DIPOLE", "YAGI", "BEAM", "VERTICAL", "ENDFED", "SLOPER", "INVERTED", "LOOP", "QUAD", "DELTA", "TRAP", "HELICAL",
	"WINDOM", "VERT", "HORIZ", "WIRE", 0
};

// distance with the typical CW receive errors (callid::wdist: E/T/I/A/N lost or added = 0.5, one dot/dash different = 0.5,
// K <-> NT = 0.45 ...) plus the typical sending error: two neighbouring letters swapped (0.6).
double tdist(const std::string &a, const std::string &b)
{
	double d = callid::wdist(a, b);
	if (d <= 0.6) return d;		// a swap costs at least 0.6
	for (size_t i = 0; i + 1 < a.size(); i++) {
		if (a[i] == a[i+1]) continue;
		std::string s = a; std::swap(s[i], s[i+1]);
		d = std::min(d, 0.6 + callid::wdist(s, b));
	}
	return d;
}

bool plain_word(const std::string &w)
{
	for (size_t i = 0; i < w.size(); i++) if (!is_alpha(w[i])) return false;
	return true;
}

// the one clear candidate for w in the list (0 = none)
const char *pick(const std::string &w, const char *const *list)
{
	const double limit = w.size() <= 6 ? 0.55 : (w.size() <= 8 ? 1.05 : 1.1);
	double best = 1e9, second = 1e9; const char *bw = 0;
	for (const char *const *p = list; *p; p++) {
		const std::string x = *p;
		if (x.size() < 4 || x.size() + 2 < w.size() || w.size() + 2 < x.size()) continue;
		double d = tdist(w, x);
		if (d < best) { second = best; best = d; bw = *p; }
		else if (d < second) second = d;
	}
	if (!bw || best > limit) return 0;
	if (second - best < 0.4) return 0;		// two similar candidates: not clear
	const std::string x = bw;
	if (x[0] != w[0] && best > 0.5) return 0;	// the first letter stays (unless one cheap dot/dash confusion)
	// an inflected form of the candidate (ELEMENTS, SNOWY ...) is correct English, not a typo
	static const char *const suf[] = { "S", "ES", "D", "ED", "ER", "ERS", "ING", "LY", "Y", "AL", 0 };
	for (const char *const *q = suf; *q; q++) {
		const std::string t = *q;
		if (w.size() == x.size() + t.size() && w.compare(0, x.size(), x) == 0 && w.compare(x.size(), t.size(), t) == 0) return 0;
		if (x.size() == w.size() + t.size() && x.compare(0, w.size(), w) == 0 && x.compare(w.size(), t.size(), t) == 0) return 0;
	}
	return bw;
}

bool in_list(const std::string &w, const char *const *list)
{
	for (const char *const *p = list; *p; p++) if (w == *p) return true;
	return false;
}

// did one of the last 6 words (up to the end of the sentence) equal one of 'keys'?
bool topic_before(const std::vector<std::string> &before, const char *k1, const char *k2 = 0)
{
	size_t n = before.size();
	for (size_t i = 0; i < 6 && i < n; i++) {
		const std::string &t = before[n - 1 - i];
		if (t == "K" || t == "KN" || t == "BK" || t == "SK" || t == "AR" || t == "DE" || t == "?" ) return false;
		if (t == k1 || (k2 && t == k2)) return true;
	}
	return false;
}

}	// namespace

std::string typo_fix(const std::string &w, const std::vector<std::string> &before)
{
	// only plain words of 5 or more letters that we do not know (calls, reports, names, numbers are left alone)
	if (w.size() < 4 || w.size() > 14 || !plain_word(w)) return w;
	if (is_known(w) || in_list(w, WX_WORDS) || in_list(w, RIG_WORDS) || in_list(w, ANT_WORDS)) return w;
	const char *r = 0;
	if (w.size() >= 5) r = pick(w, JARGON);
	if (!r) {
		if (topic_before(before, "WX")) r = pick(w, WX_WORDS);
		else if (topic_before(before, "RIG", "TRX")) r = pick(w, RIG_WORDS);
		else if (topic_before(before, "ANT", "ANTENNA")) r = pick(w, ANT_WORDS);
	}
	return r ? std::string(r) : w;
}

std::string typo_fix(const std::string &w)
{
	return typo_fix(w, std::vector<std::string>());
}

// ---- call sign broken into many short pieces: "O E 3 W MA" -> "OE3WMA" -----------------------------------------
// A run of 2..7 short fragments (no English word, unit or CW abbreviation among them) whose concatenation is a call sign that can
// be heard on the bands is joined if there is evidence: the same call sign is built from the pieces at least twice in the text, or the
// run stands where a call sign is announced (after CQ / DE / QRZ / TEST) or ends a transmission part (before K / KN / AR / BK / PSE).
bool run_fragment_ok(const std::string &f)
{
	if (f.empty() || f.size() > 3) return false;
	for (size_t i = 0; i < f.size(); i++) if (!is_alnum(f[i])) return false;
	if (is_stop(f) || is_unit(f) || is_strong(f) || is_report(f)) return false;
	if (f == "K" || f == "R" || f == "N") return false;	// the end of a call, roger, ...
	if (f.size() >= 2 && (is_dictword(f) || names::is_name(f))) return false;
	return true;
}
// all valid runs starting at i: (number of pieces, joined call)
void run_all(const std::vector<std::string> &tok, size_t i, std::vector<std::pair<size_t, std::string> > &res)
{
	std::string j;
	for (size_t k = 0; k < 7 && i + k < tok.size(); k++) {
		if (!run_fragment_ok(tok[i + k])) break;
		j += tok[i + k];
		if (k >= 1 && j.size() >= 4 && j.size() <= 10 && callid::is_call_rx(j) && call_suffix_ok(j) && !is_dictword(j))
			res.push_back(std::make_pair(k + 1, j));
	}
}
// the candidate seen most often in the whole text (a repeated call sign), then the longest
size_t run_pick(const std::vector<std::string> &tok, size_t i, const std::map<std::string, int> &cnt, std::string &call)
{
	std::vector<std::pair<size_t, std::string> > r;
	run_all(tok, i, r);
	size_t best = 0; int bc = -1;
	for (size_t q = 0; q < r.size(); q++) {
		std::map<std::string, int>::const_iterator it = cnt.find(r[q].second);
		int c = it == cnt.end() ? 0 : it->second;
		if (c > bc || (c == bc && r[q].first > best)) { bc = c; best = r[q].first; call = r[q].second; }
	}
	return best;
}
bool call_slot_before(const std::vector<std::string> &tok, size_t i)
{
	if (i == 0) return false;
	const std::string &p = tok[i - 1];
	return p == "CQ" || p == "DE" || p == "QRZ" || p == "TEST" || p == "DX" || p == "QRZ?";
}
bool call_end_after(const std::vector<std::string> &tok, size_t e)
{
	if (e >= tok.size()) return false;
	const std::string &p = tok[e];
	return p == "K" || p == "KN" || p == "AR" || p == "BK" || p == "PSE" || p == "CQ" || p == "DE";
}


namespace {
// ---- re-segmentation of garbled / glued text ------------------------------------------------------------------
// Pieces for the segmentation: CW abbreviations, reports, ham words and ordinary words (no call signs, no names)
std::set<std::string> &ham_set() { static std::set<std::string> h; if (h.empty()) for (const char *const *p = WORDS; *p; p++) h.insert(*p); return h; }
bool all_alpha(const std::string &t) { for (size_t i = 0; i < t.size(); i++) if (!is_alpha(t[i])) return false; return !t.empty(); }
bool seg_item(const std::string &p, bool first)
{
	if (p.size() < 2 || p.size() > 12) return false;
	if (!first && is_suffix_part(p)) return false;
	if (is_strong(p) || is_report(p) || ham_set().count(p)) return true;
	if (p.size() >= 3 && all_alpha(p) && (word_set().count(p) || is_inflected(p))) return true;
	return false;
}
// the whole text as the fewest known pieces (a lone A or I is allowed at either end); false if impossible
bool full_seg(const std::string &t, std::vector<std::string> &out, bool ext = false)
{
	const size_t n = t.size();
	if (n < 3 || n > 16) return false;
	const int INF = 1000;
	std::vector<int> c(n + 1, INF), pv(n + 1, -1);
	c[0] = 0;
	for (size_t e = 1; e <= n; e++)
		for (size_t b = 0; b < e; b++) {
			if (c[b] >= INF) continue;
			const std::string q = t.substr(b, e - b);
			int w = INF;
			if (q.size() == 1) { if ((q == "A" || q == "I") && (b == 0 || e == n)) w = 3; }
			else if (seg_item(q, b == 0) || (ext && ((q.size() >= 2 && is_stop(q)) || (q.size() >= 3 && (names::is_name(q) || (q.size() < n && g_seen.count(q))))))) w = 2;
			if (w < INF && c[b] + w < c[e]) { c[e] = c[b] + w; pv[e] = (int)b; }
		}
	if (c[n] >= INF) return false;
	out.clear();
	for (size_t e = n; e > 0; e = (size_t)pv[e]) out.insert(out.begin(), t.substr(pv[e], e - pv[e]));
	return true;
}
bool strong_seg(const std::string &t, std::vector<std::string> &out)
{
	if (!full_seg(t, out)) return false;
	for (size_t i = 0; i < out.size(); i++) if (!is_strong(out[i])) return false;
	return true;
}
// a piece of text (a few leftover characters): known pieces, or up to 2 junk characters kept as they are
bool edge_pieces(const std::string &t, std::vector<std::string> &out)
{
	if (t.empty()) return true;
	std::vector<std::string> sg;
	if (t.size() >= 2 && full_seg(t, sg)) { out.insert(out.end(), sg.begin(), sg.end()); return true; }
	if (t.size() <= 2) { out.push_back(t); return true; }
	// 1-2 junk characters at one end: CQCQD -> CQ CQ D
	for (size_t j = 1; j <= 2 && t.size() > j + 2; j++) {
		if (full_seg(t.substr(j), sg)) { out.push_back(t.substr(0, j)); out.insert(out.end(), sg.begin(), sg.end()); return true; }
		if (full_seg(t.substr(0, t.size() - j), sg)) { out.insert(out.end(), sg.begin(), sg.end()); out.push_back(t.substr(t.size() - j)); return true; }
	}
	return false;
}
// "579OPISRAM" -> 579 OP IS RAM: a report or a CW keyword at the start, then only known words (also short function words and names)
std::vector<std::string> chain_split(const std::string &t)
{
	std::vector<std::string> out, sg;
	const size_t n = t.size();
	if (n < 6 || n > 16) return out;
	bool anchor = false;
	if (is_report(t.substr(0, 3))) anchor = true;	// only a report: DEFAULT, GENOME ... start with keywords too
	if (!anchor || !full_seg(t, sg, true) || sg.size() < 2 || sg.size() > 5) return out;
	bool kw = false;
	for (size_t i = 0; i < sg.size(); i++) if (is_report(sg[i]) || (is_strong(sg[i]) && sg[i].size() >= 2)) kw = true;
	if (!kw) return out;
	// the first piece must be the keyword itself
	if (!(is_report(sg[0]) || is_strong(sg[0]))) return out;
	return sg;
}
// UR5NNBK -> UR5NN BK, RST599TU -> RST599 TU: "UR" / "RST" + report glued to the next keyword (the report itself stays glued to UR / RST)
std::vector<std::string> report_split(const std::string &t)
{
	std::vector<std::string> out;
	size_t pl = t.compare(0, 2, "UR") == 0 ? 2 : (t.compare(0, 3, "RST") == 0 ? 3 : 0);
	if (!pl || t.size() < pl + 5) return out;
	if (!is_report(t.substr(pl, 3))) return out;
	const std::string rest = t.substr(pl + 3);
	if (rest.size() >= 2 && (is_strong(rest) || ham_set().count(rest))) { out.push_back(t.substr(0, pl + 3)); out.push_back(rest); }
	return out;
}
// "CQCQCQCQC" -> CQ CQ CQ CQ C, "DER9DTR9DTR9DTPSE" -> DE R9DT R9DT R9DT PSE, "CQCQDRX6DKRX6DK" -> CQ CQ D RX6DK RX6DK:
// a call sign or a CW keyword repeated 2 or more times in a glued token
std::vector<std::string> repeat_split(const std::string &t)
{
	std::vector<std::string> out;
	const size_t n = t.size();
	if (n < 6 || n > 24) return out;
	size_t bestcov = 0, bb = 0, bl = 0, bk = 0;
	std::vector<std::string> bu;
	for (size_t ul = 2; ul <= 8; ul++)
		for (size_t b = 0; b <= 5 && b + 2 * ul <= n; b++) {
			const std::string u = t.substr(b, ul);
			size_t k = 1;
			while (b + (k + 1) * ul <= n && t.compare(b + k * ul, ul, u) == 0) k++;
			if (k < 2 || k * ul <= bestcov) continue;
			std::vector<std::string> us;
			if (ul >= 4 && callid::is_call_rx(u) && call_suffix_ok(u)) us.push_back(u);
			else if (!strong_seg(u, us)) continue;
			if (n - b - k * ul > 5) continue;
			bestcov = k * ul; bb = b; bl = ul; bk = k; bu = us;
		}
	if (!bestcov) return out;
	std::vector<std::string> pre, post;
	if (!edge_pieces(t.substr(0, bb), pre) || !edge_pieces(t.substr(bb + bk * bl), post)) return out;
	out = pre;
	for (size_t i = 0; i < bk; i++) out.insert(out.end(), bu.begin(), bu.end());
	out.insert(out.end(), post.begin(), post.end());
	return out;
}
// keywords that do not occur inside ordinary English words (Q-codes, TNX, XMAS ...): safe to cut out of a garbled word
bool safe_kw(const std::string &p)
{
	static const char *const SAFE[] = { "XMAS", "CUAGN", "QSO", "QRZ", "QTH", "QSL", "QRM", "QRN", "QRP", "QSB", "QSY", "TNX", "TKS", "HPE", 0 };
	for (const char *const *q = SAFE; *q; q++) if (p == *q) return true;
	return false;
}
// an English word onset made of consonants only (THR, STR, SCH, SHR, SPR, ST, TH ...): the front part of a real word, not garbage
bool onset_like(const std::string &r)
{
	static const char *const ON[] = { "THR", "STR", "SCH", "SHR", "SPR", "SPL", "SCR", "SQU", "TH", "SH", "CH", "WH", "PH", "TR", "PR", "BR", "CR", "DR", "FR", "GR", "FL", "BL", "CL", "GL", "PL", "SL", "SP", "ST", "SK", "SM", "SN", "SW", "TW", "SC", "KN", "WR", 0 };
	for (const char *const *q = ON; *q; q++) if (r == *q) return true;
	return false;
}
bool garbage_like(const std::string &r)
{
	if (r.empty()) return false;
	bool vowel = false, odd = false;
	int pairs = 0;
	for (size_t i = 0; i < r.size(); i++) {
		if (strchr("AEIOU", r[i]) || (r[i] == 'Y' && r.size() >= 4)) vowel = true;
		if (i && r[i] == r[i - 1]) {
			pairs++;
			if (!strchr("LSTFMNPRDBCGEOZ", r[i])) odd = true;	// VV, KK, HH ...: not an English double letter
		}
	}
	if (r.size() >= 3) return !vowel || odd || pairs >= 2;
	return !vowel || (pairs && r.size() == 2);	// 1-2 letters: no vowel (TS, HP, T), or EE / VV
}
// keyword pieces that may be cut off the end of a garbled word
bool edge_kw(const std::string &p)
{
	if (p.size() >= 3) return is_strong(p) || ham_set().count(p) || is_stop(p);
	return p == "SK" || p == "TU" || p == "BK" || p == "AR" || p == "KN" || p == "GA" || p == "GE" || p == "GM" || p == "GN" || p == "FB" || p == "OM" || p == "HW" || p == "ES" || p == "UR" || p == "GL";
}
std::vector<std::string> edge_split(const std::string &t)
{
	std::vector<std::string> out;
	const size_t n = t.size();
	if (n < 4 || n > 14) return out;
	// the longest keyword at the start or the end
	for (size_t l = std::min<size_t>(5, n - 1); l >= 2; l--) {
		const std::string head = t.substr(0, l), tail = t.substr(n - l);
		const size_t rl = n - l;
		if (l == 2 && n > 5) break;
		const std::string rt = t.substr(0, rl), rh = t.substr(l);
		if (edge_kw(tail) && garbage_like(rt) && !onset_like(rt) && !is_dictword(rt) && (l >= 3 ? rl >= 3 : rl <= 2)) { out.push_back(rt); out.push_back(tail); return out; }
		// after a keyword at the start a short consonant cluster is a normal word ending (TRE+NCH, SHE+LLY, INFO+RMS)
		if (edge_kw(head) && garbage_like(rh) && !is_dictword(rh) && (l >= 3 ? rl >= 3 : rl <= 2) && (rh.size() <= 2 || strpbrk(rh.c_str(), "AEIOU"))) { out.push_back(head); out.push_back(rh); return out; }
	}
	// two known words with a CW keyword among them: SHORTQSO -> SHORT QSO
	std::vector<std::string> sg;
	if (n >= 6 && full_seg(t, sg) && sg.size() == 2) {
		bool kw = false, shortp = false;
		for (size_t i = 0; i < 2; i++) { if (safe_kw(sg[i])) kw = true; if (sg[i].size() < 3) shortp = true; }
		if (kw && !shortp) return sg;
	}
	return out;
}
// one unknown glued token cut at a known word: BYTOGEXAGN -> BYTOGEX AGN, CQCZCQ8LN -> CQ CZCQ8LN, NXMASEHAPWJPEW -> N XMAS EHAPWJPEW,
// AHERE -> A HERE, DELTALOOP -> DELTA LOOP
std::vector<std::string> word_split(const std::string &t)
{
	std::vector<std::string> out;
	const size_t n = t.size();
	if (n < 5 || n > 24) return out;
	// CQ glued to something unknown
	if (n >= 6 && t.compare(0, 2, "CQ") == 0 && !is_known(t.substr(2))) { out.push_back("CQ"); out.push_back(t.substr(2)); return out; }
	// DE glued to a call sign
	if (n >= 6 && t.compare(0, 2, "DE") == 0 && callid::is_call_rx(t.substr(2)) && call_suffix_ok(t.substr(2))) { out.push_back("DE"); out.push_back(t.substr(2)); return out; }
	if (!all_alpha(t)) return out;
	// the ending of a procedural phrase glued to unknown text (not PSE: COLLAPSE, ECLIPSE)
	static const char *const SUF[] = { "CUAGN", "AGN", "TNX", "TKS", "CUL", "HPE", "PLS", 0 };
	for (const char *const *q = SUF; *q; q++) {
		const size_t l = strlen(*q);
		if (n >= l + 3 && t.compare(n - l, l, *q) == 0 && !is_dictword(t.substr(0, n - l))) { out.push_back(t.substr(0, n - l)); out.push_back(*q); return out; }
	}
	// a known keyword at one end, garbage at the other: EEVVEFOR -> EEVVE FOR, HPYNEW -> HPY NEW, TUEE -> TU EE, SKTS -> SK TS.
	// The rest must look like garbage (no vowel, or a doubled letter, or 2 letters without a vowel): HUSBAND, STRAND, TUNE, SKIP stay.
	{
		std::vector<std::string> ep = edge_split(t);
		if (!ep.empty()) return ep;
	}
	// two ham words glued together: DELTALOOP
	{
		for (size_t c = 4; c + 4 <= n; c++) {
			const std::string a = t.substr(0, c), b = t.substr(c);
			if (ham_set().count(a) && ham_set().count(b) && !is_suffix_part(b)) { out.push_back(a); out.push_back(b); return out; }
		}
	}
	// a lone A / I in front of a word: AHERE -> A HERE
	if ((t[0] == 'A' || t[0] == 'I') && n >= 5 && n <= 9) {
		const std::string r = t.substr(1);
		if (r == "HERE" || r == "HAPPY" || r == "YEAR") { out.push_back(t.substr(0, 1)); out.push_back(r); return out; }
	}
	// a keyword that does not occur inside ordinary English words (Q-codes, TNX, AGN, XMAS ...) in a long garbled token (10+ letters):
	// NXMASEHAPWJPEW -> N XMAS EHAPWJPEW. (Words like SIGN, TEST, CARE inside SIGNIFICANT, PROTESTERS, HEALTHCARE are not cut.)
	if (n >= 10) {
		for (size_t l = 5; l >= 3; l--)
			for (size_t b = 0; b + l <= n; b++) {
				const std::string p = t.substr(b, l);
				if (!safe_kw(p)) continue;
				if (b) out.push_back(t.substr(0, b));
				out.push_back(p);
				if (b + l < n) out.push_back(t.substr(b + l));
				return out;
			}
	}
	return out;
}
// the call signs confirmed by the text itself (>= 2 whole words): used to repair a damaged copy of the same call
bool edit1(const std::string &a, const std::string &b)
{
	if (a == b) return false;
	size_t la = a.size(), lb = b.size();
	if (la + 1 < lb || lb + 1 < la) return false;
	size_t i = 0;
	while (i < la && i < lb && a[i] == b[i]) i++;
	if (la == lb) return a.compare(i + 1, std::string::npos, b, i + 1, std::string::npos) == 0;
	if (la + 1 == lb) return a.compare(i, std::string::npos, b, i + 1, std::string::npos) == 0;
	return b.compare(i, std::string::npos, a, i + 1, std::string::npos) == 0;
}
}	// namespace

std::string retro(const std::string &in, const std::string &call, size_t frozen)
{
	std::vector<std::string> tok;
	{
		std::string w;
		for (size_t i = 0; i <= in.size(); i++) {
			if (i == in.size() || in[i] == ' ') { if (!w.empty()) { tok.push_back(w); w.clear(); } }
			else w += in[i];
		}
	}
	size_t n = tok.size(), changed = 0;
	if (n == 0) return in;
	if (frozen > n) frozen = n;
	// how often the same call sign can be built from short pieces (evidence for the join)
	std::map<std::string, int> runcnt;
	for (size_t i = 0; i < n; i++) {
		std::vector<std::pair<size_t, std::string> > r;
		run_all(tok, i, r);
		for (size_t q = 0; q < r.size(); q++) runcnt[r[q].second]++;
	}
	// call signs confirmed by the text itself (>= 2 whole words) and the call sign of the caller
	std::map<std::string, int> wc;
	for (size_t i = 0; i < n; i++) if (tok[i].size() >= 4 && callid::is_call_rx(tok[i]) && call_suffix_ok(tok[i]) && !is_dictword(tok[i])) wc[tok[i]]++;
	g_conf.clear();
	g_seen.clear();
	for (size_t i = 0; i < n; i++) if (tok[i].size() >= 3) g_seen.insert(tok[i]);
	for (std::map<std::string, int>::const_iterator it = wc.begin(); it != wc.end(); ++it) if (it->second >= 2) g_conf.insert(it->first);
	if (call.size() >= 4) g_conf.insert(call);
	std::vector<std::string> out;
	for (size_t i = 0; i < frozen; i++) out.push_back(tok[i]);	// final text: it is not read again
	for (size_t i = frozen; i < n; i++) {
		std::string a = tok[i];
		{	// portable / mobile call sign (/P /M /MM /AM /A /QRP): the suffix is searched first, the call sign is put together backwards
			std::vector<std::string> pj;
			size_t used = portable_join(tok, i, pj);
			if (!used && portable_glued(a, pj)) used = 1;
			if (used) { out.insert(out.end(), pj.begin(), pj.end()); i += used - 1; changed++; continue; }
		}
		// a damaged copy of a confirmed call sign (one character wrong, missing or added; the call is there 3+ times, the copy once)
		if (a.size() >= 4 && !g_conf.count(a) && wc[a] <= 1 && callid::is_call_rx(a)) {
			std::string fix;
			for (std::set<std::string>::const_iterator it = g_conf.begin(); it != g_conf.end(); ++it)
				if ((a.size() >= 5 && wc[*it] >= 3 && edit1(a, *it)) || (wc[*it] >= 2 && damaged_copy(a, *it))) { fix = *it; break; }
			if (!fix.empty()) { out.push_back(fix); changed++; continue; }
		}
		// a confirmed call sign with its first character lost, glued to garbage: SZ8HZ8EYP (IZ8EYP) -> SZ8H IZ8EYP
		if (!is_known(a) && a.size() >= 7 && !g_conf.count(a)) {
			std::string hit;
			for (std::set<std::string>::const_iterator it = g_conf.begin(); it != g_conf.end(); ++it) {
				const std::string &c = *it;
				if (c.size() >= 5 && a.size() > c.size() && a.compare(a.size() - c.size(), c.size(), c) == 0) { hit = c; break; }
				if (c.size() >= 6 && a.size() >= c.size() + 2 && a.compare(a.size() - c.size() + 1, c.size() - 1, c, 1, std::string::npos) == 0) { hit = c; break; }
			}
			if (!hit.empty()) {
				size_t keep = a.size() - (a.compare(a.size() - hit.size(), hit.size(), hit) == 0 ? hit.size() : hit.size() - 1);
				if (keep >= 2) { out.push_back(a.substr(0, keep)); out.push_back(hit); changed++; continue; }
			}
		}
		{
			std::string rc;
			size_t k = run_pick(tok, i, runcnt, rc);
			if (k >= 2 && (runcnt[rc] >= 2 || call_slot_before(tok, i) || call_end_after(tok, i + k))) {
				out.push_back(rc); i += k - 1; changed++; continue;
			}
		}
		{
			std::string pj;
			size_t used = join_prefix_call(tok, i, pj);
			if (used) { out.push_back(pj); i += used - 1; changed++; continue; }
		}
		if (i + 2 < n && a.size() <= 3 && tok[i+1].size() <= 3 && tok[i+2].size() <= 3 &&
		    !is_known(a) && !is_known(tok[i+1]) && !is_known(tok[i+2])) {
			std::string j = a + tok[i+1] + tok[i+2];
			if (j.size() >= 4 && (is_strong(j) || (is_callsign(j) && call_join_ok(j, a, tok[i+1], tok[i+2])))) { out.push_back(j); i += 2; changed++; continue; }
		}
		if (i + 1 < n) {
			std::string j = a;
			size_t used = 0;
			while (used < 3 && i + used + 1 < n && try_join(j, tok[i + used + 1])) used++;	// ("OK1DF" "/" "DL8E" joins twice)
			if (used) { out.push_back(j); i += used; changed++; continue; }
		}
		// fragments of garbled words that together make known words: "Q RZDX" -> QRZ DX, "Y EARBT" -> YEAR BT
		if (i + 1 < n && !is_known(a) && a.size() <= 6) {
			bool done = false;
			for (size_t len = 2; len <= 3 && !done && i + len <= n; len++) {
				std::string j;
				bool ok = true;
				for (size_t k = 0; k < len; k++) {
					const std::string &q = tok[i + k];
					if (is_known(q) || q.size() > 6 || !all_alpha(q)) { ok = false; break; }
					j += q;
				}
				std::vector<std::string> sg;
				if (!ok || j.size() < 4 || j.size() > 13 || !full_seg(j, sg) || sg.size() > 3) continue;
				bool big = false;
				for (size_t k = 0; k < sg.size(); k++) if (sg[k].size() >= 3) big = true;
				if (!big) continue;
				out.insert(out.end(), sg.begin(), sg.end());
				i += len - 1; changed++; done = true;
			}
			if (done) continue;
		}
		std::vector<std::string> parts = report_split(a);
		if (parts.empty()) parts = try_split(a);
		if (parts.empty() && !is_known(a)) parts = chain_split(a);
		if (parts.empty()) parts = dict_split(a);
		if (parts.empty() && !is_known(a)) parts = repeat_split(a);
		if (parts.empty() && !is_known(a)) parts = word_split(a);
		if (parts.empty() && !is_known(a) && all_alpha(a)) parts = edge_split(a);
		if (!parts.empty()) { out.insert(out.end(), parts.begin(), parts.end()); changed++; continue; }
		out.push_back(a);
	}
	if (call.size() >= 4) apply_call(out, call, changed, frozen);
	size_t hidden = hide_noise(out, frozen);
	for (size_t i = frozen; i < out.size(); i++) {
		std::vector<std::string> before(out.begin() + (i > 6 ? i - 6 : 0), out.begin() + i);
		std::string f = typo_fix(out[i], before);
		if (f != out[i]) { out[i] = f; changed++; }
	}
	// control condition: when most of the text would change, it is not text we understand
	if (n - frozen >= 6 && changed * 5 > (n - frozen) * 2) return in;
	(void)hidden;
	std::string r;
	for (size_t i = 0; i < out.size(); i++) { if (i) r += ' '; r += out[i]; }
	return r;
}

std::vector<std::string> lexicon()
{
	std::set<std::string> s;
	for (std::set<std::string>::const_iterator it = word_set().begin(); it != word_set().end(); ++it) s.insert(*it);
	for (std::set<std::string>::const_iterator it = strong_set().begin(); it != strong_set().end(); ++it) s.insert(*it);
	std::vector<std::string> nm; names::all(nm);
	for (size_t i = 0; i < nm.size(); i++) s.insert(nm[i]);
	s.insert("K"); s.insert("R");
	std::vector<std::string> v;
	for (std::set<std::string>::const_iterator it = s.begin(); it != s.end(); ++it) {
		bool ok = !it->empty();
		for (size_t i = 0; i < it->size(); i++) if (!is_alnum((*it)[i])) ok = false;
		if (ok && it->size() <= 18) v.push_back(*it);
	}
	return v;
}
bool is_place(const std::string &w) { return place_set().count(w) != 0; }
bool is_known_word(const std::string &w) { return is_dictword(w); }

int noise_level() { return noise_lvl(); }
// the share of junk words among the received letters (E T I A N M S ... that are not words of the lists) over ~20 s decides
void heard(const std::string &text, long long now_ms)
{
	for (size_t i = 0; i <= text.size(); i++) {
		char c = i < text.size() ? text[i] : ' ';
		if (c != ' ' && c != '\n') { if (g_heard_w.size() < 24) g_heard_w += c; continue; }
		if (g_heard_w.empty()) continue;
		g_all += (unsigned)g_heard_w.size() * 16;
		if (junk_word(g_heard_w)) g_junk += (unsigned)g_heard_w.size() * 16;
		g_heard_w.clear();
	}
	if (!g_noise_checked) g_noise_checked = now_ms;
	if (now_ms - g_noise_checked < 5000) return;
	g_noise_checked = now_ms;
	const bool busy = g_all >= 6 * 16;
	if (busy && 100 * g_junk > 18 * g_all) { if (g_noise_up < 2) g_noise_up++; }
	else if (!busy || 100 * g_junk < 10 * g_all) { if (g_noise_up) g_noise_up--; }
	g_junk -= g_junk / 4;
	g_all -= g_all / 4;
}

std::string flush()
{
	std::string out;
	complete_word();
	run_rules(out, true);
	return out;
}

std::string fix_text(const std::string &in)
{
	bool was = g_on;
	std::string saved_cur = g_cur; std::deque<std::string> saved_pend = g_pend;
	g_on = true; reset();
	std::string out = process(in);
	complete_word();
	run_rules(out, true);
	g_cur = saved_cur; g_pend = saved_pend; g_on = was;
	while (!out.empty() && out[out.size()-1] == ' ') out.erase(out.size()-1);
	return out;
}

}	// namespace spacefix

#ifdef SPACEFIX_DEBUG
namespace spacefix { std::vector<std::string> debug_chain(const std::string &t) { g_seen.insert("RAM"); return chain_split(t); }
std::vector<std::string> debug_split(const std::string &t) { return try_split(t); }
bool debug_item(const std::string &t) { return is_item(t); }
int debug_known(const std::string &t) { return (is_known(t) ? 1 : 0) | (is_strong(t) ? 2 : 0) | (is_dictword(t) ? 4 : 0) | (is_stop(t) ? 8 : 0); } }
#endif
