// Auto-fill of the logging fields (call, operator name, QTH, outgoing RST) from the received CW text.
// Works with the DeepAI decoder and with the classic CW decoder (text) - the RST needs the DeepAI S/N.
#ifndef AUTOFILL_H
#define AUTOFILL_H

#include <string>

namespace autofill {

// The auto-fill is cleared when the cursor / VFO moves by more than HZ.
const double HZ = 15.0;

// S/N (dB in 500 Hz) -> S units. Returns n = 1..9; for n = 9 'plus' is the "S9 + dB" value (0..60).
// Range: 0..30 dB = S1..S8 (3.75 dB per unit), 30..45 dB = S9 + 0..60 dB.
int s_units(double snr500_db, int &plus);
// "S7", "S9", "S9+20"
std::string s_text(double snr500_db);
// Outgoing report 549..599 for the S/N
std::string rst_for(double snr500_db);

bool enabled();
void enable(bool on);			// checkbox; switching off clears the filled fields (UI thread)
void rx_char(int c);			// every received character (modem thread)
// the same with the DeepAI confidence of the character (posterior of the letter and of its two best alternatives)
void rx_char_conf(int c, float conf, char a1, float p1, char a2, float p2);
void snr_update(double snr500_db);	// about once per second while an S/N value is available
void tick();				// once per second: cursor / VFO monitoring
void qsy_event();			// the QSY button was used: the received station did not change
void history_request();			// double click on the waterfall: decode the audio history at the cursor
bool take_history_request();
void new_station();			// the cursor moved to another station: forget and clear what was filled, re-baseline now
bool qsy_recent();			// the QSY button was used a moment ago
void reset_state();			// new QSO (Clear / Save): forget what was written, keep the fields
// Fields typed (or clicked) by the operator are never overwritten or cleared by the auto-fill (mask: 1 call, 2 name, 4 QTH,
// 8 outgoing RST, 16 locator). Called from the UI thread; the lock is released when the field is emptied, when it goes back
// to what the auto-fill wrote, on Clear / Save and when the cursor / VFO moves to another station.
void user_edit(int mask, bool edited);
bool take_snr_reset();			// true once after a frequency change: the S/N history should be dropped

}

#endif
