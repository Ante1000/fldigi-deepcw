// Auto-fill of the logging fields (call, operator name, QTH, outgoing RST) from the received CW text.
// Works with the DeepAI decoder and with the classic CW decoder (text) - the RST needs the DeepAI S/N.
#ifndef AUTOFILL_H
#define AUTOFILL_H

#include <string>

namespace autofill {

// One variable for both: the tone must lie within +-HZ of the cursor for the auto-fill decoder, and the
// auto-fill is cleared when the cursor / VFO moves by more than HZ.
const double HZ = 15.0;
// Band filter width of the narrow auto-fill decoder: flat over +-HZ, the filter skirts reach beyond.
const double FILTER_BW = 3.0 * HZ;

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
void snr_update(double snr500_db);	// about once per second while an S/N value is available
void tick();				// once per second: cursor / VFO monitoring
void qsy_event();			// the QSY button was used: the received station did not change
void reset_state();			// new QSO (Clear / Save): forget what was written, keep the fields
bool take_snr_reset();			// true once after a frequency change: the S/N history should be dropped

}

#endif
