# Fldigi + DeepCW (AI CW decoder)

This is a fork of **Fldigi 4.2.13**, the popular open-source software modem for amateur radio, with an additional neural-network CW decoder called **DeepAI**. It is based on the MIT-licensed [DeepCW](https://github.com/e04/deepcw-engine) model by e04 and runs through ONNX Runtime, loaded at run time.

Unlike the classic decoder, DeepAI does not depend on signal level, squelch or a speed setting, and it copes much better with weak signals, noise and fading. A band filter around the cursor separates neighbouring stations. Hamlib CAT control is included. A Windows x64 installer is in the [`dist`](dist) folder; technical details are in [DEEPCW.md](DEEPCW.md).

## Using DeepAI

- **Switch decoder:** click the mode box (CW) to toggle DeepAI / classic decoder. In DeepAI mode the classic-only controls (AFC, SQL, SOM, WPM tracking ...) are greyed out.
- **Bottom bar:** band filter width BW (25-1000 Hz, optimal 150-200 Hz); transmit WPM (`TX: 25 WPM`); signal bar with `S5 / 8dB` = S report (from the S/N in 500 Hz) / S/N of the dots and dashes against the gaps; check boxes **Auto-fill**, **AI text corr.**, **Lexicon** and TX level attenuator.
- **Noise level multiplier** is chosen automatically from BW (k = 1.0 at 150 Hz, 3 at 500 Hz, 4 at 700 Hz, 5 at 1000 Hz). The decode delay is fixed at 1 s.
- **Cursor frame** on the waterfall shows the DeepAI band (red side marks, green centre line).
- **History decoding:** the last 10-180 s of audio (Configure, default 40 s) are kept; double-click a signal on the waterfall to decode its recent past (Alt + double-click inserts a QSY note instead).
- **Channels viewer:** several signals are decoded at once; its **Auto** squelch only adds a slow correction to the manual setting (raised by channels that decode clear nonsense, lowered when tones are present but nothing is decoded; spill-over of a strong neighbour is only muted).
- **Lexicon** (experimental, off by default): the decoder's search prefers readings that spell words of the word list (abbreviations, ham words, names, places); call signs and reports are not penalised. On the test recordings it did not improve the result.
- **Ctrl+Q** switches a test display: row `A:` the raw decoder text, row `B:` the same text with the AI text correction.
- Text of the RX window is started on a new line when the cursor / VFO is moved (more than 15 Hz), after a sign-off (SK, 73, TU, 88, BEST, CUAGN, TNX ...) followed by a pause of 4 s, or by `EE` / `E E`. Call signs are shown in blue bold.

## Auto-fill (check box in the bottom bar)

Fills the log fields from the received text. Everything is cleared (Op = `OM`) when the cursor / VFO moves more than 15 Hz (the QSY button does not count) or the check box is switched off. Fields you edit yourself are never overwritten.

- **Out:** RST report from the S/N (549-599).
- **Call:** the correspondent's call sign, not your own (also not with /P, /M ...). The best-supported reading wins over the first one: several differently decoded copies are aligned and every character is decided by the decoder's confidence and its alternatives, taking typical CW errors into account (E/T lost or added, 5/H, 6/B, K/NT ...). Prefixes must exist (cty.dat) and must not be groups that never appear on the air.
- **PREFIX/CALL** (`EA8/DL8E`, `SP/DL8E`, `F7/DL8E`): the call and the country of the prefix are taken when the slash is confirmed (twice, or after DE / CQ).
- **Portable / mobile suffix** (`/P`, `/M`, `/MM`, `/AM`, `/A`, `/QRP`): trusted at once, one reception is enough. The same station with and without the suffix (`SP9ABC`, `SP9ABC/P`) is one station: name and QTH stay, the fuller call is kept.
- **In:** the received report: `599`, `5NN`, `57N`, `5 N N`, `5NN5NN`, `599/599`, `5NN TU` after `RST`, `UR`, `RPRT` (`E` counts as 5 and `A` as 1 there); without such a word only `5x9`, and a report that is sent twice. Not after `NR`, `PWR`, `RIG`, `WX`, `TEMP`, `AGE`, `ANT`.
- **Op (name):** after `NAME`, `OP`, `OPERATOR`; a word of the QSO language (`OP AT WORK`) only when it is sent twice; a name in pieces is joined (`PET ER`), a word sent twice without a gap is halved (`SANOKSANOK`). Also a listed name (4+ letters, not your own) after `TNX`, `DR`, `GE`, `GM`... If there is none and the call was received twice, the most frequent first name of the text is taken (unique maximum only).
- **QTH:** after `QTH`: a place of the list, a name in pieces (`WARSZA WA`), two-word names (`ST MALO`, `LA ROCHELLE`); a locator after it is taken too. **Locator:** after `LOC`, `QRA`, `GRID`, `LOCATOR`, `GL`, or when the same locator is sent twice; the azimuth (Az) is calculated from it, otherwise from the country.
- Mouse clicks in the RX text: 1st click Call, 2nd Op, 3rd QTH (an `OM` Op counts as empty); the locator is never taken by a click; State / Province and County are active only for USA / Canada and USA / UK.

## AI text corr. (check box in the bottom bar)

The decoded text is shown at once and corrected afterwards: the text since the cursor / VFO was last moved (max. 600 characters) is re-corrected every 6 words, 2 s after the text stops, when a call sign is confirmed and when the check box is switched on. Text that has been read is not read again: only the last words (at least 3 words and 9 letters) stay open; after a pause everything is final. If more than 40 % of the words would change, the text is left alone (it is not text the corrector understands). The check box also switches on the advanced call identification of Auto-fill.

**Spaces and glued words**
- Space after `?`, after reports (`599`, `5NN` ...), `73`, `88`, `TU`, `SK`, `BK`, `AR`, `KN` and the other procedural words of the abbreviation list: `FBTU` -> `FB TU`, `599TU73SK` -> `599 TU 73 SK`. Normal CW gluing stays (`VY73`, `RST599`, `UR599`).
- `CQ` ... `DE` glued around unknown text (`CQRFES11DE`), a leading `CQ` or `DE` + call cut off a garbled word.
- Report / `UR` / `RST` + report glued to words: `579OPISRAM` -> `579 OP IS RAM`, `UR5NNBK` -> `UR5NN BK`, `TUUX2HB5NN` -> `TU UX2HB 5NN`.
- A keyword at one end of a garbled word: `EEVVEFOR` -> `EEVVE FOR`, `HPYNEW` -> `HPY NEW`, `TUEE` -> `TU EE`; endings `AGN`, `TNX`, `TKS`, `CUL`, `PLS`; Q-code in a word (`SHORTQSO`) or in long garbage (`XMAS`); `AHERE` -> `A HERE`; two ham words (`DELTALOOP`). Real words (`HUSBAND`, `STRAND`, `TUNE`) are left alone.
- Repeated call signs or keywords: `CQCQCQCQC`, `R9DT` three times in one token, `CQDXCQDX`.
- Too many spaces: adjacent unknown fragments that together make known words are joined (`Q RZDX` -> `QRZ DX`, `Y EARBT` -> `YEAR BT`, `CUA GN` -> `CUAGN`), pieces of one word are rejoined (`ANTEN NA`), `7 3` -> `73`. Inflected forms are never cut (`ANTENNAS`, `WORKED`, `SENDING`, `WEAKER`).

**Call signs**
- A call sign broken into pieces is joined when there is evidence: it is built the same way twice, stands after `CQ` / `DE` / `QRZ` / `TEST`, or before `K` / `KN` / `AR` / `BK` / `PSE` (`O E 3 W MA` -> `OE3WMA`). Words, units and reports are never part of it.
- `PREFIX/CALL` pieces are joined (`EA 8 / DL8E` -> `EA8/DL8E`, `EA/ F6ABC`).
- **Portable / mobile suffix** (`/P`, `/M`, `/MM`, `/AM`, `/A`, `/QRP`): the suffix is searched first, the call is put together backwards from the pieces before it (`SP9 ABC / P` -> `SP9ABC/P`) and trusted at once. A `K` / `KN` stuck to the suffix is cut off (`/PK` -> `/P K`, `/QRPK` -> `/QRP K`).
- A confirmed call sign (received twice) glued to garbage is cut out, and a damaged copy of it (one character wrong, 3+ good copies) is repaired. A token is never cut into two different call signs unless one of them is confirmed; two reports or keywords win over a call-like piece.
- Calls are shown in blue bold.

**Noise and damaged copies**
- Runs of `E`, `T`, `I`, `A`, `N`, `M`, `S` that the decoder makes of noise are removed (`PSE KEEE` -> `PSE K`, `K E E T T A` -> `K`); real words made of these letters (`IT IS AT MA`) stay. The strictness follows the share of such junk in the last 20 s (automatic).
- A damaged copy of a confirmed call (`OE6W` for `OE6JTD`: most of the call, one wrong character at most) is replaced by the call.

**Spelling**
- Only careful typo correction of ham jargon (equipment makers, abbreviations). Ordinary English words are not changed without context.

Vocabulary: CW abbreviations, Q-codes, reports, ham words by topic, an English word list, first names and places (`src/cw/spacefix.cxx`, `src/cw/names.cxx`, `src/include/spacefix_en.h`, `src/include/cwdict_ic705.h`); the lists of the IC-705 CW decoder project are kept in [`data/cwdict-ic705`](data/cwdict-ic705).

## Original Fldigi README

```text
Fldigi is a software modem for Amateur Radio use. It is a sound card based
program that is used for both transmitting and receiving data in any of the
following modes:

BPSK and QPSK        31, 63, 125, 250 (both), and 63F and 500 (BPSK only)
PSKR                 125, 250, and 500
CW                   speeds from 5 to 200 wpm
DominoEX             4, 5, 8, 11, 16 and 22; also with FEC
FSQ
Hellschreiber        Feld Hell, Slow Hell, Hell x5/x9, FSKHell(-105) and Hell 80
IFKP
MFSK                 4, 8, 11, 16, 22, 31, 32 and 64; most with image support
MT63                 500, 1000 and 2000
OLIVIA               various tones and bandwidths
RTTY                 various baud rates, shifts, nbr. of data bits, etc.
THOR                 4, 5, 8, 11, 16 and 22
Throb and ThrobX     1, 2, and 4
WWV                  receive only - calibrate your sound card to WWV
Frequency Analysis   receive only - measure the frequency of a carrier

Fldigi can also control a transceiver using Hamlib or RigCAT I/O, perform online
or cdrom QRZ queries, log QSOs with the built-in logbook or Xlog, and send
reception reports to the PSK Automatic Propagation Reporter.

If the Portaudio library is available then fldigi can process audio for
  . alert outputs for various event announcements
  . monitor and bandpass filter received audio

The latest version can always be found at:

  https://www.w1hkj.org/

Visit this page for extensive documentation and an archive of XML files for
transceivers supported by RigCAT.

The wiki page contains FAQs and HOWTOs, as well as links to all Fldigi
resources:

  https://fedorahosted.org/fldigi/

The GIT repository can be found at:

  https://sourceforge.net/p/fldigi/fldigi/ci/master/tree/

For support, news and updates, join one or more of the following mailing lists
and Yahoo groups.  Stable releases are announced to all lists and groups; test
(alpha) releases are announced to fldigi-alpha and fldigi-announce.

  * linuxham group
    General discussion on fldigi, related software and other ham radio topics
    https://groups.io/g/linuxham

  * win-fldigi group
    For Windows users of fldigi
    https://groups.io/g/winfldigi

  * NBEMSham group
    Special focus on NBEMS operation
    https://groups.io/g/nbems

  * fldigi-alpha list
    Discussion of fldigi testing and related subjects
    https://sourceforge.net/p/fldigi/mailman/fldigi-alpha/

  * fldigi-devel list
    Fldigi development topics
    https://sourceforge.net/p/fldigi/mailman/fldigi-devel/
```
