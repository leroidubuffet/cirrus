# DSP algorithms behind mastering EQs and spectral dynamics / resonance suppression plugins (verified, Dec 2026)

Labels used throughout: **(a)** documented by the vendor, **(b)** established in academic or technical literature, **(c)** inferred or speculative.

## Q1. Minimum-phase EQ: RBJ biquads, bilinear-transform cramping, and the fixes (oversampling, Orfanidis 1997, Vicanek 2016)

### Takeaway
The claim is substantially correct. The RBJ Cookbook gives BLT-based biquads with prewarping. Cramping near Nyquist is a documented BLT artifact. Oversampling, Orfanidis's prescribed-Nyquist-gain design (JAES vol. 45 no. 6, 1997) and Vicanek's "Matched Second Order Digital Filters" (14 Feb 2016) are all documented remedies (b). That any particular commercial EQ uses cascaded RBJ biquads is (c) unless the vendor says so; no vendor examined here states it.

### Cited Findings
- (b) The RBJ "Audio EQ Cookbook" is now a W3C Working Group Note (08 June 2021). It digitizes analog prototypes with the bilinear transform and states that "BLT frequency warping has been taken into account" for frequency relocation and bandwidth. Its filter types are LPF, HPF, two BPF variants, notch, APF, peaking EQ, low shelf and high shelf. The note does not use the word "cramping" or discuss the Nyquist mismatch. [W3C Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/)
- (b) Vicanek (2016) on the BLT: "One problem with the BLT is frequency warping towards the Nyquist frequency." For a resonant lowpass at high cutoff it causes "a steeper than nominal (12 dB/octave) falloff" and "a narrowing of the resonant peak". He adds that "Oversampling provides remedy but at a high CPU cost." [Vicanek, Matched Second Order Digital Filters, PDF](https://www.vicanek.de/articles/BiquadFits.pdf)
- (b) Vicanek's method takes the poles from impulse invariance (z = e^{s}), then solves the zeros in closed form so the digital magnitude matches the analog prototype. He constrains the result to be minimum phase (b0 > |b2|, b0 + b2 > |b1|). It covers lowpass, highpass, bandpass and peaking EQ. Conclusion: "The result is a uniform filter response without the notorious cramping near the Nyquist frequency as is typical of bilinear transformation designs. The matched coefficients are given in closed form... suitable for modulation where fast coefficients updating is needed." It matches magnitude only, not phase. The paper also reviews the Orfanidis and Massberg methods. [Vicanek 2016](https://www.vicanek.de/articles/BiquadFits.pdf)
- (b) A later Vicanek note, "Matched Two-Pole Digital Shelving Filters" (March 2024), extends the approach to shelves and cites the 2016 paper. [Vicanek shelving PDF](https://www.vicanek.de/articles/2poleShelvingFits.pdf)
- (b) Orfanidis, "Digital Parametric Equalizer Design with Prescribed Nyquist-Frequency Gain", J. Audio Eng. Soc. vol. 45 no. 6, pp. 444 to 455, June 1997. It was first presented at the 101st AES Convention in November 1996. The design changes the analog prototype so that its gain at s = infinity is not unity. The digital filter's Nyquist gain then equals the analog filter's gain at fs/2, and the result "does not suffer from the prewarping effect of the bilinear transformation near the Nyquist frequency" (Vicanek's summary). [AES e-library 7418](https://aes.org/publications/elibrary-page/?id=7418); [Vicanek 2016 §3.3](https://www.vicanek.de/articles/BiquadFits.pdf)
- (b) Välimäki & Reiss (2016) review: "In a typical parametric equalizer all sections but the low and high shelving filters are comprised of second order peaking or notch filters". Orfanidis's filters set the Nyquist gain "not unity but the same as that of a corresponding analog equalizing filter" and are "less asymmetric ... when the center frequency is high". The review also notes that oversampling to reduce warping "may introduce latency and requires additional anti-aliasing filters". [Välimäki & Reiss, All About Audio Equalization, Appl. Sci. 6(5):129, 2016](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (b) The same review on why minimum-phase IIR filters dominate: FIR filters "typically exhibit higher latency for the same performance", and "Another motivation to use minimum phase equalizers is that they emulate more closely the behavior of analog filters." [Välimäki & Reiss 2016](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (a) FabFilter states that Pro-Q's Zero Latency mode "matches the magnitude response of analog EQing as closely as possible". It concedes a small magnitude deviation above 18 kHz and a "non-ideal phase response". The manual does not say whether this is achieved with BLT biquads, matched designs or oversampling. [FabFilter Pro-Q 4 manual, Processing mode](https://www.fabfilter.com/help/pro-q/using/processingmode)

### Inferences
- (c) The description "Minimum-phase EQs are typically cascaded biquads" holds for textbook and open-source designs. The Välimäki & Reiss description of typical parametric EQs supports it. Commercial mastering EQs rarely disclose their structure, so it should not be stated as fact for any named product.
- (c) FabFilter's claim that Zero Latency matches the analog magnitude with only a small deviation above 18 kHz implies some decramping (matched or Orfanidis-style design, or oversampling) rather than plain RBJ BLT. The method is undisclosed.
- Small correction: Orfanidis's paper is formally the 1997 JAES article, preceded by a 1996 AES convention presentation. "Decramped" is community shorthand, not Orfanidis's term. His term is "prescribed Nyquist-frequency gain".

### Gaps
- I did not open Orfanidis's full 1997 paper. The design equations are cited here only through Vicanek's summary.
- Massberg's method (AES 2011, "Digital Low-Pass Filter Design with Analog-Matched Magnitude Response") is mentioned by Vicanek but was not verified directly.

## Q2. Linear-phase EQ: FIR design, FFT convolution, latency, pre-ringing

### Takeaway
Mostly correct, with nuances. Linear-phase EQs are FIR filters run with FFT (fast) convolution. Partitioned or segmented convolution is a documented way to cut latency (b). Pre-ringing is documented by FabFilter (a) and the literature (b). "Latency equals half the filter length" is the theoretical group delay of a symmetric FIR (b). Total plugin latency also includes block or partition delay, and vendors do not publish filter lengths, so "latency = N/2" for a given product is (c). That pre-ringing is "worst on LF boosts" is a well-founded inference, not a vendor statement.

### Cited Findings
- (b) FIR graphic EQs give linear phase, "causing no phase distortion", but "many audio engineers doubt whether linear phase filters are a good choice ... as they may lead to pre-echos or ringing of transients". The FIR order "must be large, at least several thousand, to approximate well the desired magnitude response at the lowest band". [Välimäki & Reiss 2016 §4.4](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (b) Fast convolution (Stockham) multiplies the DFTs of signal and filter. "A disadvantage of this method is the processing latency, which is generally twice the impulse response length." Kulp proposed splitting the impulse response into segments, which "reduces the latency considerably". Processing the first segment with direct convolution can "avoid the delay completely". [Välimäki & Reiss 2016 §4.4.1](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (b) The target response is usually interpolated on a log frequency grid before FIR design ("it will be necessary to use interpolation to obtain a smooth target response"). This is consistent with frequency-sampling design, but the review does not name windowing specifically. [Välimäki & Reiss 2016](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (a) FabFilter Pro-Q 4: linear-phase filters "only change the magnitude of the audio, while leaving the phase untouched". They "introduce latency", and higher resolutions can "introduce 'pre-ring' that can make transients (e.g. a kick drum) lose their edge". Latency at 44.1 kHz by resolution: Low 3072 samples (~70 ms), Medium 5120 (~116 ms), High 9216 (~209 ms), Very High 17408 (~395 ms), Maximum 66560 (~1509 ms). FabFilter also states that linear phase "is not better or more transparent than normal processing, it is different!" [FabFilter Pro-Q 4 manual, Processing mode](https://www.fabfilter.com/help/pro-q/using/processingmode)

### Inferences
- (c) FabFilter's resolution steps suggest a symmetric FIR with group delay N/2 plus block overhead. Their exact filter lengths and partitioning are not published.
- (c, theory-backed) LF and narrow-Q filters need long impulse responses: frequency resolution scales roughly with 1/length, and the review requires "several thousand" taps for the lowest band. In a linear-phase design half of that ringing comes before the transient, which is why LF and high-Q boosts pre-ring most audibly. This is standard reasoning, not a quoted vendor claim.

### Gaps
- No vendor examined (FabFilter, oeksound) states its FIR design method (frequency sampling plus window, least squares, Parks-McClellan) or partition scheme.

## Q3. FabFilter Pro-Q 4: Natural Phase, Spectral Dynamics, Character modes (what is actually documented)

### Takeaway
FabFilter documents what these features do but not how. Natural Phase is described as matching both analog magnitude and analog phase without noticeable pre-ring or long latency; the mechanism is undisclosed. Spectral Dynamics forces the affected band into linear-phase processing and has Density, Tilt and Processing Resolution controls; FFT is never mentioned. The Character modes are described only as subtle (Subtle) or tube-like (Warm) saturation that is program- and frequency-dependent.

### Cited Findings
- (a) Natural Phase: "It not only perfectly matches magnitude response of analog EQing, but also closely matches the analog phase response." "Apart from a very small, inaudible deviation above 20 kHz, it perfectly matches the theoretical analog phase response." It does this "without introducing noticable pre-ring or long latency". The manual does not describe the internal method. [Pro-Q 4 manual, Processing mode](https://www.fabfilter.com/help/pro-q/using/processingmode)
- (a) Spectral Dynamics: "In Spectral mode, Pro-Q 4 doesn't change the gain of the whole band" but "triggers on specific frequencies within that band when it exceeds the threshold". In Auto mode, threshold, attack and release "are set automatically, depending on the incoming audio".
  - Spectral Density "sets how selective the spectral processing is": wide triggered ranges at low values, "very narrow and specific" at high values.
  - Spectral Tilt applies "a tilt of 3 dB/oct ... to the input spectrum before it is used to trigger" the processing. It is on by default.
  - "Spectral EQing requires linear phase processing." A spectral band uses linear phase while other bands keep the global mode. A Processing Resolution control appears, and its latency depends on the setting. Very High and Maximum are not available for spectral or dynamic EQ.
  - [Pro-Q 4 manual, Spectral dynamics](https://www.fabfilter.com/help/pro-q/using/spectral-dynamics)
- (a) Character modes: Clean is "the original, transparent sound". Subtle introduces "a subtle, vintage type of saturation". Warm gives "a slightly more apparent, tube-like form of saturation and colored sound". "The amount of coloring is highly program dependent and is different per frequency and affected by EQ bands as well." The page says nothing about oversampling, latency or whether the effect is per band. [Pro-Q 4 manual, Character mode](https://www.fabfilter.com/help/pro-q/using/character-mode)
- Third-party characterisation: Sound On Sound calls Subtle "transformer-style" and Warm "valve-style". [Sound On Sound review](https://www.soundonsound.com/reviews/fabfilter-pro-q-4?amp)

### Inferences
- (c) Requiring linear phase for spectral bands plus a "resolution" setting strongly suggests an STFT or FFT-domain gain applied per bin or region within the band. FabFilter does not say this.
- (c) "Different per frequency and affected by EQ bands" suggests the saturation interacts with the filter network (possibly nonlinear elements inside or around the filters) rather than being a single static waveshaper after the EQ. This is not documented.
- (c) Natural Phase could plausibly be built from a frequency-domain or mixed-phase FIR approximation of the analog phase response, given FabFilter's "without long latency" wording. This is speculation; there is no source.

### Gaps
- No FabFilter patent, paper or developer post describing Natural Phase was found in this session.

## Q4. Dynamic EQ: envelope-modulated filters and Zavalishin's TPT SVF

### Takeaway
Dynamic EQ as "EQ with compressor ballistics modulating a filter" is documented (b). Zavalishin's TPT (zero-delay feedback) method is a widely used and well-motivated choice for modulated filters. Calling it "the standard" is an overstatement (c). Vicanek's matched biquads are explicitly designed for fast coefficient updates, and many products do not disclose their filter structure. I could not retrieve the book's own section on time-varying behaviour.

### Cited Findings
- (b) "The dynamic equalizer [4] provides the ballistic control of a dynamic range compressor like threshold, attack and release, to the conventional equalizer allowing time-varying adjustment of equalization curve." Some designs "employ automatic gain adjustment of a fixed FIR or IIR filter". [Välimäki & Reiss 2016 §5.4](https://acris.aalto.fi/ws/portalfiles/portal/9936551/applsci_06_00129.pdf)
- (b) Zavalishin, *The Art of VA Filter Design* (rev. 2.1.0 Oct 2018, 2.1.2 later). The author says: "It is based around the TPT (a.k.a. zero-delay feedback) filter design method." The table of contents includes a section titled "Time-varying case". [KVR thread by the author (Z1202 / Vadim)](https://www.kvraudio.com/forum/viewtopic.php?p=4930548); [NI-hosted PDF 2.1.0](https://www.native-instruments.com/fileadmin/ni_media/downloads/pdf/VAFilterDesign_2.1.0.pdf). The NI link returned 404 when fetched in Dec 2026; the author's thread lists a mirror at discodsp.net.
- (b, informal) KVR discussion paraphrasing the book: direct form 2 places a multiplication after the integrator, which causes artifacts under modulation, while TPT preserves the topology by design. Another participant notes that formal results on time-varying stability have little coverage. [KVR thread](https://www.kvraudio.com/forum/viewtopic.php?p=5202595)
- (b) Vicanek's matched biquads give closed-form coefficients "so the filter characteristic may be modulated with near sample rate updating". [Vicanek 2016](https://www.vicanek.de/articles/BiquadFits.pdf)
- (a) Pro-Q 4 dynamic EQ: "the gain of an EQ band depends on the level of the input signal". [Pro-Q 4 manual, Spectral dynamics](https://www.fabfilter.com/help/pro-q/using/spectral-dynamics)

### Inferences
- (c) A TPT/SVF (Zavalishin, or the Cytomic/Simper trapezoidal SVF) is a common and sensible choice for audio-rate modulation. "Standard" should be softened to "widely used". No vendor in scope confirms its dynamic-band filter topology.

### Gaps
- Could not read the book's time-varying section (7.12) directly, because the PDF link 404'd. Its exact claims are unverified.
- Andrew Simper's (Cytomic) SVF technical papers were not fetched in this session.

## Q5. Analog EQ emulation methods: WDF, nodal DK / state-space, Newton-Raphson

### Takeaway
Correct as a description of the academic toolbox (b): wave digital filters, the (nodal) DK or K-method state-space approach, and Newton-Raphson iteration for implicit nonlinear equations. None of the vendors in scope disclose which, if any, they use. FabFilter's Character modes are described only as saturation.

### Cited Findings
- (b) Yeh, Abel & Smith (IEEE TASLP vol. 18 no. 3, March 2010) introduced the "Nodal K-method", which applies the K-method from musical acoustics to nonlinear circuits. [Yeh et al. 2010](https://ccrma.stanford.edu/~dtyeh/papers/yeh10_taslp.pdf)
- (b) Holters & Zölzer (DAFx 2011) applied the nodal DK method to a wah pedal and extended it to circuits with variable parts, which need coefficient recomputation. Their EUSIPCO 2015 paper proposes a more flexible alternative. [Holters & Zölzer 2011](https://www.hsu-hh.de/ant/wp-content/uploads/sites/699/2017/10/Holters-Zölzer-2011-Physical-Modelling-of-a-Wah-wah-Effect-Pedal-as-a-Case-Study-for-Application-of-the-Nodal-DK-Method-to-Circuit.pdf); [EUSIPCO 2015](https://new.eurasip.org/Proceedings/Eusipco/Eusipco2015/papers/1570103545.pdf)
- (b) Newton-Raphson adaptations evaluated within the nodal DK method. [QUB paper, "Improving the robustness"](https://pureadmin.qub.ac.uk/ws/files/17395135/improving_the_robustness.pdf)
- (b) WDFs with multiple nonlinearities: Olsen, Werner & Smith (DAFx 2016) use iterative zero-finding. Bernardini et al. (TASLP 2021) develop a wave-digital Newton-Raphson method. [DAFx 2016](https://www.dafx.de/paper-archive/2016/dafxpapers/39-DAFx-16_paper_14-PN.pdf); [Bernardini et al. 2021](https://re.public.polimi.it/bitstream/11311/1203185/1/WD_NR_TASLP_Bernardini_etal_2021_RG.pdf)

### Inferences
- (c) For passive or op-amp EQ networks (Pultec-style LCR, console EQs), WDF and DK/state-space are both viable. Which a given commercial emulation uses is not public for any product examined.

### Gaps
- Fettweis's original WDF paper (Proc. IEEE 1986) and Werner's 2016 Stanford thesis were not fetched.

## Q6. Spectral dynamics / resonance suppression (soothe3, Gullfoss, smart:EQ, Pro-Q 4 spectral): what is disclosed, and are there patents?

### Takeaway
- The generic description (STFT or filterbank analysis, per-bin gain against a smoothed spectral envelope, time and frequency smoothing to avoid musical noise) is a plausible reconstruction. It is NOT confirmed by any of these vendors (c).
- oeksound discloses behaviour, not method. Its filters are minimum phase by default, with optional linear phase. It publishes exact latencies (2304 samples at 44.1/48 kHz in regular mode, 0 in low-latency mode, 3456 in linear phase). Soft mode uses an adaptive threshold.
- Soundtheory (Gullfoss) is the only one with a located patent: WO2019119028A1 / US11158341B2 / EP3704690B1, "Frequency response method and apparatus". It covers fitting a constrained minimum-phase response, built from basis functions in the log-magnitude domain, to a target that can be driven by an auditory perception model. Its manual gives update rates and latency.
- sonible discloses only "AI-powered" profile-based balancing, with learning and cross-channel unmasking.
- No oeksound or sonible patent was found.

### Cited Findings
**oeksound soothe3**
- (a) Product page: soothe3 "identifies problematic resonances on the fly and applies matching reduction automatically". The reduction "only kicks in when and where needed, without affecting nearby frequency areas". Soft mode handles most problems transparently; Hard mode "is more reactive to dynamics". Low latency mode is aimed at tracking, and linear phase is optional. [oeksound soothe3](https://oeksound.com/plugins/soothe3/)
- (a) Manual:
  - "Soft mode uses an adaptive threshold, so it behaves the same regardless of input level." Hard mode "reacts to the absolute levels of harmonics". Each mode "employs a distinct algorithm", which is not described.
  - "The dynamic filter curves that Soothe applies are minimum phase by default, regardless of quality setting." The quality mode "mainly affects the time resolution of the processing".
  - Attack and release are displayed as constants but "the actual response times are frequency-dependent". The numeric depth "does not represent the absolute dB reduction". In soft mode, high Detail "use[s] slightly slower time constants for resonance detection".
  - [oeksound soothe3 manual](https://oeksound.com/manuals/soothe3)
- (a) soothe3 latency in samples:

  | Mode | 44.1/48 kHz | 88.2/96 kHz | 176.4/192 kHz |
  |---|---|---|---|
  | Regular | 2304 | 4704 | 9408 |
  | Low latency | 0 | 96 | 192 |
  | Linear phase | 3456 | 7008 | 14016 |

  Low latency mode forces normal quality and minimum phase. [oeksound soothe3 manual](https://oeksound.com/manuals/soothe3)
- (a, reported) In soothe3 the soothe2 Sharpness and Selectivity controls were merged into a single "Detail" control. [KVR soothe3 thread](https://www.kvraudio.com/forum/viewtopic.php?p=9244645); [Sound On Sound soothe3 review](https://www.soundonsound.com/reviews/oeksound-soothe-3?amp)
- Patents: a Google Patents search found no patent assigned to oeksound. Treat this as absence of evidence, not proof. [Google Patents search](https://patents.google.com/?assignee=oeksound)

**Soundtheory Gullfoss**
- (a) Operation manual:
  - "Approximately 20ms of processing latency for Gullfoss and Gullfoss Master and 2ms for Gullfoss Live."
  - "Approximately 1000 auditory perception model updates per second." "Approximately 300 equalizer updates per second."
  - "Artifact-free processing enabled by perception-aware equalization." "Preservation of perceived loudness and dynamics."
  - "Gullfoss requires knowledge of a 20 milliseconds time-frame to make an EQ decision and therefore introduces a latency of around 21 milliseconds." Gullfoss Live "has to try to predict the future", which "mostly affects quick changes in the signal".
  - The adjustment is based on "a highly advanced model of human auditory perception". Gullfoss Master changed "the auditory perception model to be more precise".
  - Libraries credited: Eigen (linear algebra), KFR (DSP framework), Skia.
  - [Gullfoss Operation Manual PDF](https://www.soundtheory.com/static/Gullfoss%20Operation%20Manual.pdf)
- (a) Controls, per the manual:
  - Bias decides "how to split the range of audible frequencies into sections that need to be recovered and sections that need to be tamed".
  - Recover and Tame set how much each range is affected. "This combination of cutting and boosting preserves the original dynamics and perceived loudness."
  - Brighten "tells the unmasking mechanism ... to prefer lower or higher frequencies". The manual's example is two pure tones, one masking the other.
  - Boost "simulates the change of the frequency balance as perceived by human listeners when the sound volume is changed", which is an equal-loudness-style control.
  - [Gullfoss manual](https://www.soundtheory.com/static/Gullfoss%20Operation%20Manual.pdf)
- (a) Andreas Tell (founder) in MIX, 21 Mar 2018: the approach is to "alter the perceived sound in the auditory model and then work backwards from there". The model is built on "first principles with very few free parameters". "The amount of information reaching the brain, as modeled by our perception algorithm, could be maximized by dynamically equalizing the signal depending on its content." [MIX interview](https://www.mixonline.com/blog/gullfoss-inventor-andreas-tell-tells-all)
- (a, patent) **WO2019119028A1 "Frequency response method and apparatus"**
  - Applicant: Soundtheory Ltd. Inventor: Andreas Oliver Tell. Priority: AU2017905153, 22 Dec 2017.
  - Abstract: the target magnitude response is a weighted sum of basis functions in the log domain. A constrained response is computed from a second set of basis functions "whose exponentials are minimum phase", with coefficients chosen to match the target. The signal is then filtered with that response.
  - Claim 12 covers dynamically altering the target "according to user preferences or operation of a computational auditory perception model". The description cites MP3 inter-band masking models, loudness models and ML as examples.
  - The auditory model is therefore an optional driver in the claims. The patented core is the fast, constrained minimum-phase EQ realisation.
  - Family listed by Google Patents as granted: US11158341B2 (26 Oct 2021), EP3704690B1 (19 Jul 2023), AU2018387454B2 (2022), CN111512366B (2024). The WO entry itself shows "ceased", which is normal for a PCT publication once national phases are entered.
  - [Google Patents WO2019119028A1](https://patents.google.com/patent/WO2019119028A1/en)
- Note: Soundtheory's product page and 2018 launch coverage call the EQ "patent-pending". Launch coverage says the response changes ">100 times per second", whereas the current manual says ~300 EQ updates per second. [audioXpress launch news](https://audioxpress.com/news/soundtheory-unveils-gullfoss-intelligent-automatic-equalizer)
- Gap: Recover and Tame as separate products. The task mentions "Recover/Tame". In the sources found, these are Gullfoss's two primary parameters, not separate products. No separate Soundtheory products by those names were found.

**sonible smart:EQ**
- (a) smart:EQ 4 product page: "AI-powered equalization for instant spectral balance". The smart:filter balances toward a chosen Profile after a learning period of at least "6 seconds (of active audio)".
  - Features: a Smoothing parameter "for gentler filtering", an Adaptive option to "smooth out highly dynamic signals", dynamic standard bands with compressor-style controls, Group mode that "reduces masking between it and other group members" (up to 10 instances), and a "Minimal latency mode".
  - There is no mention of neural networks, spectral resolution, filter phase or latency figures.
  - [sonible smart:EQ 4](https://www.sonible.com/smarteq4/)
- (a) Older sonible material: profiles "prime the learning process of the smart:filter". Learning stops when "a certain spectral balance has been reached". A weighting curve scales the filter's influence. [sonible smart:EQ 2 manual](https://www.sonible.com/wp-content/uploads/2020/03/manual-smartEQ-2_download.pdf)
- No sonible patent or technical white paper was found in searches. [search summary: Production Expert](https://www.production-expert.com/production-expert-1/sonibles-smarteq-4-updated-with-ai-driven-spectral-mixing)

**Academic background for "musical noise"**
- (b) Musical noise is a known artifact of per-bin STFT gain rules (spectral subtraction). Cappé (IEEE TSAP vol. 2 no. 2, pp. 345 to 349, April 1994) explains why the Ephraim–Malah suppression rule, with its decision-directed, temporally smoothed a-priori SNR, avoids it. Full elimination trades off against spectral distortion. [Cappé 1994 PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/ephma94.pdf); [CORE copy](https://core.ac.uk/download/357381831.pdf)

### Inferences
- (c) soothe's latency (2304 samples regular, 3456 linear phase) and its "quality mode affects time resolution" wording are consistent with a block or STFT-style analysis feeding a time-varying minimum-phase filter. Its 0-sample low-latency mode implies the gain is applied through a causal filter rather than by windowed overlap-add resynthesis. It also implies that analysis lookahead is what normal mode's latency buys. This is unconfirmed.
- (c) Gullfoss's patent describes realising a target magnitude curve as a minimum-phase filter from log-domain basis functions. This means Gullfoss is most likely a time-varying minimum-phase EQ driven by a perceptual model, not per-bin STFT gain resynthesis. That contradicts lumping it with "per-bin gain" methods. The 20 ms analysis window explains the 21 ms latency.
- (c) Pro-Q 4 spectral is the closest of the four to the generic "per-bin gain in a linear-phase FFT framework" description, given that it requires linear phase and has a resolution control.
- (c) "Per-bin gain vs a smoothed spectral envelope" is a reasonable model of resonance suppression in general (soothe's "adaptive threshold" in soft mode fits a relative-to-envelope comparison). No vendor states it.

### Gaps
- oeksound: no published algorithm, paper or patent found. The analysis transform (STFT vs filterbank), smoothing method and filter synthesis are unknown.
- sonible: no technical disclosure of model type, training data, spectral resolution or filter phase was found. Its "AI" claim cannot be characterised further.
- FabFilter: no disclosure of the transform size per Processing Resolution, or of the spectral gain smoothing.
- The US11158341B2 claims were not read separately from the WO publication. The granted claims may be narrower.
- The Välimäki & Reiss MDPI landing page returned 403. The Aalto repository PDF was used instead and is the same paper.
