# Fldigi + DeepCW (AI CW decoder)

This is a fork of **Fldigi 4.2.13**, the popular open-source software modem for amateur radio, with an additional neural-network CW decoder called **DeepAI**. It is based on the MIT-licensed [DeepCW](https://github.com/e04/deepcw-engine) model by e04 and runs through ONNX Runtime, loaded at run time.

Unlike the classic decoder, DeepAI does not depend on signal level, squelch or a speed setting, and it copes much better with weak signals, noise and fading. A band filter around the cursor lets you separate neighbouring stations.

- A click on the mode box switches between DeepAI and the classic decoder.
- Bottom bar: filter bandwidth (25-700 Hz) and decode delay.
- Hamlib CAT control is included.
- A Windows x64 installer is in the `dist` folder.
- Added an audio history buffer for the DeepCW decoder: the last 10–180 s of received audio can be decoded backwards. Double-click a signal on the waterfall to decode its recent past.
- Automatic correction of spacing in the received text.
- The Channels viewer has now an adaptive auto-squelch.
  
Details: [DEEPCW.md](DEEPCW.md).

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
