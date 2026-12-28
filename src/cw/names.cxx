#include <config.h>
#include "names.h"
#include "cwdict_ic705.h"
#include <map>
#include <set>

namespace names {

// Names of 3 letters or fewer are left out on purpose (exceptions: JAN, JOE)
// Left out because they are ordinary words/abbreviations in QSOs or fragments of common words: MIKE OSCAR MARK JACK FRANK ANGEL ROMAN NOEL ROGER AUGUST THEO PETR GIAN. (as known words they would block joining neighbouring pieces).
// To correct the list edit only this array (upper case, one word per entry; duplicates do no harm).
static const char *const NAMES[] = {
	"ADAM", "ADRIAN", "ADRIEN", "AHMAD", "AHMED", "ALAN", "ALBERT", "ALEC", "ALEKS", "ALEKSANDER", "ALEKSANDR",
	"ALEKSANDRA", "ALEX", "ALEXANDER", "ALEXANDRA", "ALEXEI", "ALEXEY", "ALFRED", "ALLAN", "ANDERS", "ANDRE", "ANDREA",
	"ANDREAS", "ANDREI", "ANDREJ", "ANDRES", "ANDREW", "ANTON", "ANTONIO", "ARMAND", "ARMIN", "ARNOLD", "ARTHUR",
	"ARTUR", "AUREL", "AXEL", "BART", "BASTIAN", "BENJAMIN", "BERNARD", "BERND", "BERT", "BILL", "BJORN", "BOGDAN",
	"BORIS", "BRIAN", "BRUNO", "CARL", "CARLO", "CARLOS", "CEDRIC", "CHARLES", "CHRISTIAN", "CHRISTOPH", "CHRISTOPHER",
	"CLAUDIO", "CLAUS", "CONRAD", "CONSTANTIN", "CORNEL", "CRISTIAN", "CRISTOBAL", "DANIEL", "DARIO", "DAVID", "DENIS",
	"DENNIS", "DEREK", "DIETER", "DIRK", "DMITRI", "DOMINIC", "DOMINIQUE", "DONALD", "DORON", "DOUGLAS", "EDDIE",
	"EDMUND", "EDUARD", "EDUARDO", "EDWARD", "ELIAS", "ELIOT", "ELVIS", "EMANUEL", "EMIL", "EMILIO", "ERIC", "ERICH",
	"ERIK", "ERNEST", "ERNST", "EUGENE", "EVGENI", "FABIO", "FELIX", "FERENC", "FERNANDO", "FILIP", "FRANCIS",
	"FRANCISCO", "FRANZ", "FRED", "FREDERIC", "FREDERICO", "FREDERIK", "GABOR", "GABRIEL", "GARY", "GASTON", "GEOFF",
	"GEORG", "GEORGE", "GERALD", "GERHARD", "GIORGIO", "GIOVANNI", "GREG", "GREGOR", "GREGORY", "GUGLIELMO", "GUIDO",
	"GUILLAUME", "GUSTAV", "HANS", "HARALD", "HARRY", "HEINZ", "HELMUT", "HENRI", "HENRY", "HERBERT", "HERMANN",
	"HOLGER", "HOWARD", "HUBERT", "HUGO", "IGOR", "ILIA", "ILYA", "IMRE", "IVAN", "IVAR", "JACOB", "JAMES", "JAN",
	"JANOS", "JAROSLAV", "JASPER", "JEAN", "JEFF", "JERZY", "JESUS", "JIMMY", "JOACHIM", "JOAO", "JOE", "JOHAN",
	"JOHANN", "JOHANNES", "JOHN", "JONAS", "JONATHAN", "JOSE", "JOSEF", "JOSEPH", "JOSHUA", "JUAN", "JULIAN", "JULIEN",
	"JURGEN", "JURI", "KARL", "KAROL", "KEVIN", "KLAUS", "KURT", "LARS", "LAURENT", "LEON", "LEONARD", "LORENZO",
	"LOUIS", "LUCA", "LUCAS", "LUDWIG", "LUIS", "LUKAS", "MANFRED", "MARCEL", "MARCO", "MAREK", "MARIAN", "MARIO",
	"MARKO", "MARTIN", "MATEJ", "MATHEW", "MATTHIAS", "MAURICE", "MAXIM", "MAXIME", "MICHAEL", "MICHAL", "MICHEL",
	"MIKAEL", "MIKHAIL", "MILAN", "MOHAMED", "MORITZ", "NIKOLA", "NIKOLAI", "NIKOLAS", "NILS", "NORBERT", "OLAF",
	"OLEG", "OLIVER", "OSKAR", "OTTO", "PABLO", "PAOLO", "PASCAL", "PATRICK", "PAUL", "PAVEL", "PEDRO", "PETER",
	"PETRA", "PHIL", "PHILIP", "PHILIPP", "PIERO", "PIERRE", "PIOTR", "RADEK", "RAIMUND", "RAMON", "REINHARD",
	"RICHARD", "ROBERT", "ROBERTO", "RODNEY", "ROLAND", "RONALD", "RUDOLF", "RUDY", "RUSLAN", "SAMUEL", "SASHA",
	"SCOTT", "SEBASTIAN", "SERGE", "SERGEI", "SERGIO", "SEVERIN", "SHLOMO", "SIMON", "STEFAN", "STEPHAN", "STEPHEN",
	"STEVEN", "SVEN", "SYLVAIN", "TANEL", "THOMAS", "TIMO", "TIMOTHY", "TOMAS", "TOMASZ", "TORSTEN", "ULRICH",
	"VALENTIN", "VALER", "VALERI", "VALERY", "VASILI", "VICTOR", "VIDAR", "VINCENT", "VITALI", "VITALY", "VITTORIO",
	"VLAD", "VLADIMIR", "VLADISLAV", "WALTER", "WAYNE", "WERNER", "WILFRIED", "WILLIAM", "WILLY", "WOLFGANG", "XAVIER",
	"YANN", "YAROSLAV", "YURI", "YURIY", "ZDENEK", "ZOLTAN", "ZORAN",
	0
};

static const std::set<std::string> &name_set()
{
	static std::set<std::string> s;
	if (s.empty()) { for (const char *const *p = NAMES; *p; p++) s.insert(*p); for (const char *const *p = IC_NAMES; *p; p++) s.insert(*p); }
	return s;
}

void all(std::vector<std::string> &out)
{
	for (const char *const *p = NAMES; *p; p++) out.push_back(*p);
	for (const char *const *p = IC_NAMES; *p; p++) out.push_back(*p);
}

bool is_name(const std::string &w) { return name_set().count(w) != 0; }

std::string guess(const std::vector<std::string> &words, const std::string &my_name, const std::string &skip)
{
	std::map<std::string, int> cnt;
	for (size_t i = 0; i < words.size(); i++) {
		const std::string &w = words[i];
		if (w.size() < 3 || w == "ROGER" || w == my_name || w == skip || !is_name(w)) continue;
		cnt[w]++;
	}
	std::string best; int bc = 0; bool tie = false;
	for (std::map<std::string, int>::const_iterator it = cnt.begin(); it != cnt.end(); ++it) {
		if (it->second > bc) { best = it->first; bc = it->second; tie = false; }
		else if (it->second == bc) tie = true;
	}
	return tie ? std::string() : best;
}

}
