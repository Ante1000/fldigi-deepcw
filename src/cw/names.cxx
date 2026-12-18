#include <config.h>
#include "names.h"
#include <map>
#include <set>

namespace names {

// To correct the list edit only this array (upper case, one word per entry; duplicates do no harm).
static const char *const NAMES[] = {
	"ADAM", "ADRIAN", "ADRIEN", "AHMAD", "AHMED", "ALAN", "ALBERT", "ALEC", "ALEKS", "ALEKSANDER", "ALEKSANDR",
	"ALEKSANDRA", "ALEX", "ALEXANDER", "ALEXANDRA", "ALEXEI", "ALEXEY", "ALF", "ALFRED", "ALI", "ALLAN", "ANDERS",
	"ANDRE", "ANDREA", "ANDREAS", "ANDREI", "ANDREJ", "ANDRES", "ANDREW", "ANGEL", "ANTON", "ANTONIO", "ARMAND",
	"ARMIN", "ARNOLD", "ART", "ARTHUR", "ARTUR", "AUGUST", "AUREL", "AXEL", "BART", "BASTIAN", "BEN", "BENJAMIN",
	"BERNARD", "BERND", "BERT", "BJORN", "BOGDAN", "BORIS", "BRIAN", "BRUNO", "CARL", "CARLO", "CARLOS", "CEDRIC",
	"CHARLES", "CHRISTIAN", "CHRISTOPH", "CHRISTOPHER", "CLAUDIO", "CLAUS", "CONRAD", "CONSTANTIN", "CORNEL",
	"CRISTIAN", "CRISTOBAL", "DAN", "DANIEL", "DARIO", "DAVID", "DENIS", "DENNIS", "DEREK", "DIETER", "DIRK", "DMITRI",
	"DOMINIC", "DOMINIQUE", "DONALD", "DORON", "DOUGLAS", "ED", "EDDIE", "EDMUND", "EDUARD", "EDUARDO", "EDWARD",
	"ELIAS", "ELIOT", "ELVIS", "EMANUEL", "EMIL", "EMILIO", "ERIC", "ERICH", "ERIK", "ERNEST", "ERNST", "EUGENE",
	"EVGENI", "FABIO", "FELIX", "FERENC", "FERNANDO", "FILIP", "FRANCIS", "FRANCISCO", "FRANK", "FRANZ", "FRED",
	"FREDERIC", "FREDERICO", "FREDERIK", "GABOR", "GABRIEL", "GARY", "GASTON", "GEOFF", "GEORG", "GEORGE", "GERALD",
	"GERHARD", "GIAN", "GIORGIO", "GIOVANNI", "GREG", "GREGOR", "GREGORY", "GUGLIELMO", "GUIDO", "GUILLAUME", "GUSTAV",
	"HANS", "HARALD", "HARRY", "HEINZ", "HELMUT", "HENRI", "HENRY", "HERBERT", "HERMANN", "HOLGER", "HOWARD", "HUBERT",
	"HUGO", "IAN", "IGOR", "ILIA", "ILYA", "IMRE", "IVAN", "IVAR", "JACK", "JACOB", "JAMES", "JAN", "JANOS", "JAROSLAV",
	"JASPER", "JEAN", "JEFF", "JERZY", "JESUS", "JIM", "JIMMY", "JOACHIM", "JOAO", "JOE", "JOHAN", "JOHANN", "JOHANNES",
	"JOHN", "JON", "JONAS", "JONATHAN", "JOSE", "JOSEF", "JOSEPH", "JOSHUA", "JUAN", "JULIAN", "JULIEN", "JURGEN",
	"JURI", "KARL", "KAROL", "KEN", "KEVIN", "KLAUS", "KURT", "LARS", "LAURENT", "LEO", "LEON", "LEONARD", "LORENZO",
	"LOUIS", "LUCA", "LUCAS", "LUDWIG", "LUIS", "LUKAS", "MANFRED", "MARCEL", "MARCO", "MAREK", "MARIAN", "MARIO",
	"MARK", "MARKO", "MARTIN", "MATEJ", "MATHEW", "MATTHIAS", "MAURICE", "MAX", "MAXIM", "MAXIME", "MICHAEL", "MICHAL",
	"MICHEL", "MIKAEL", "MIKE", "MIKHAIL", "MILAN", "MOHAMED", "MORITZ", "NIKOLA", "NIKOLAI", "NIKOLAS", "NILS", "NOEL",
	"NORBERT", "OLAF", "OLEG", "OLIVER", "OSCAR", "OSKAR", "OTTO", "PABLO", "PAOLO", "PASCAL", "PAT", "PATRICK", "PAUL",
	"PAVEL", "PEDRO", "PETER", "PETR", "PETRA", "PHIL", "PHILIP", "PHILIPP", "PIERO", "PIERRE", "PIOTR", "RADEK",
	"RAIMUND", "RAJ", "RAMON", "RAY", "REINHARD", "RICHARD", "ROB", "ROBERT", "ROBERTO", "ROD", "RODNEY", "ROGER",
	"ROLAND", "ROMAN", "RON", "RONALD", "RUDOLF", "RUDY", "RUSLAN", "SAM", "SAMUEL", "SASHA", "SCOTT", "SEBASTIAN",
	"SERGE", "SERGEI", "SERGIO", "SEVERIN", "SHLOMO", "SIMON", "STEFAN", "STEPHAN", "STEPHEN", "STEVEN", "SVEN",
	"SYLVAIN", "TAD", "TANEL", "TED", "THEO", "THOMAS", "TIM", "TIMO", "TIMOTHY", "TOM", "TOMAS", "TOMASZ", "TOR",
	"TORSTEN", "ULF", "ULRICH", "UWE", "VALENTIN", "VALER", "VALERI", "VALERY", "VASILI", "VICTOR", "VIDAR", "VINCENT",
	"VITALI", "VITALY", "VITTORIO", "VLAD", "VLADIMIR", "VLADISLAV", "WALTER", "WAYNE", "WERNER", "WILFRIED", "WILLIAM",
	"WILLY", "WOLFGANG", "XAVIER", "YANN", "YAROSLAV", "YURI", "YURIY", "ZDENEK", "ZOLTAN", "ZORAN",
	0
};

static const std::set<std::string> &name_set()
{
	static std::set<std::string> s;
	if (s.empty()) for (const char *const *p = NAMES; *p; p++) s.insert(*p);
	return s;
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
