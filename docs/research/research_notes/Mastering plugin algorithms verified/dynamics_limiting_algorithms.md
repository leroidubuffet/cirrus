# Dynamics, Multiband, Limiting and Dither Algorithms: Verification Notes

Labels used throughout: **(a) vendor-documented**, **(b) academic/standards literature**, **(c) inferred**. Research date: 5 Dec 2026. Items marked "not fetched this session" are cited from bibliographic knowledge and should be spot-checked before publication.

## 1. Compressor architecture (Giannoulis, Massberg & Reiss 2012)

### Takeaway
The citation is correct: Giannoulis, Massberg & Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", JAES vol. 60 no. 6 (2012), pp. 399 to 408, covers peak vs RMS detection and design variants with distortion-based metrics. The finer claims (feed-forward vs feedback, log-domain gain computer, quadratic soft knee, branching vs decoupled smoothing) match the paper's well-known content but were not re-read from the full text this session.

### Cited Findings
- (b) Bibliographic details JAES vol. 60, no. 6, 2012, pp. 399 to 408; authors Giannoulis, Massberg, Reiss. [AES e-library](https://aes2.org/publications/elibrary-page/?id=16354); full text mirror: [Academia.edu](https://www.academia.edu/31481096/Digital_Dynamic_Range_Compressor_Design_A_Tutorial_and_Analysis)
- (b) AES abstract: the tutorial examines several design approaches including RMS and peak detection and their effects on sound, and provides distortion-based metrics for analysing quality. [AES e-library](https://aes2.org/publications/elibrary-page/?id=16354)
- (b) Reiss gave companion AES tutorials (2011, 2012) on building a compressor "from the ground up" with audio examples comparing designs. [AES 132 tutorial](https://aes.org/events/132/tutorials/?ID=3082)
- (b) MathWorks Audio Toolbox "Dynamic Range Control" documentation implements the same structure (gain computer with soft knee, then smoothing of gain) and is a convenient open reference. [MathWorks](https://www.mathworks.com/help/audio/ug/dynamic-range-control.html)

### Inferences
- (c) From prior knowledge of the paper (not re-verified in full text this session): it presents feed-forward vs feedback topologies, a gain computer in the dB domain with a second-order (quadratic) interpolation across the knee width W, and compares smoothing detectors: "branching" (separate attack/release coefficients chosen by whether input rises or falls) vs "decoupled" (a release-only peak detector followed by an attack smoother), plus "smooth" variants of each. It also discusses placing the detector in the linear vs log domain. The claim as stated in the brief is consistent with this.

### Gaps
- The full paper text was not opened this session; the exact equations (e.g. the knee formula with (x_G minus T plus W/2)^2 / (2W)) should be checked against the PDF.

## 2. Analog-style detectors: opto, vari-mu, FET; FabFilter Pro-C 3 styles

### Takeaway
FabFilter's Pro-C 3 online help lists 14 styles in three groups (Modern, Classic, Utility). It explicitly calls Clean "feedforward", Classic "feedback", and Vari-Mu "feedback" with a level-dependent effective ratio driven by "remote cutoff tubes". Op-El is described only as "opto-like tube compression"; FabFilter does not disclose an LDR memory model. There is no FET style named in Pro-C 3's docs.

### Cited Findings
- (a) Modern group: Clean "an allround, low distortion, feedforward, program dependent style"; Versatile; Smooth; Punch ("traditional, analog-like compression behavior"); Upward (upward compression); TTM ("combines upwards and downwards compression on multiple bands... the threshold effectively becomes a target level"; knee controls blending of the two stages). [FabFilter Pro-C 3 help: Style and Character](https://www.fabfilter.com/help/pro-c/using/styleandcharacter)
- (a) Classic group: Op-El "effortless opto-like tube compression, smooth and warm"; Vari-Mu "a classic variable mu topology, offering smooth and colorful feedback compression", detection on the output, the ratio knob drives remote cutoff tubes so "the effective ratio will vary depending on the input level", sweet spot "-12 to +3 dBFS"; Classic "a vintage, feedback, very program dependent style"; Opto "a relatively slow, very soft knee, more linear opto style". [FabFilter help](https://www.fabfilter.com/help/pro-c/using/styleandcharacter)
- (a) Utility group: Vocal (automatic knee and ratio), Mastering ("designed to be as transparent as possible, introducing as little harmonic distortion as possible"), Bus, Pumping. [FabFilter help](https://www.fabfilter.com/help/pro-c/using/styleandcharacter)
- (a) Character modes Off/Tube/Diode/Bright, with Drive, Pre/Post routing (default Post), and Drive reverse-linked to Threshold. [FabFilter help](https://www.fabfilter.com/help/pro-c/using/styleandcharacter)
- Press: Sound On Sound (April 2026) says Op-El mimics a valve optical compressor such as the LA-2A. [Sound On Sound](https://www.soundonsound.com/node/4934860). Tape Op says Op-El is a faster, punchier relative of the older Opto style rather than a replacement. [Tape Op](https://new.tapeop.com/reviews/gear/172/pro-c-3-compressor-plug-in)

### Inferences
- (c) "Vari-mu = ratio rising with level" is supported by FabFilter's wording ("effective ratio will vary depending on the input level"), but FabFilter does not state the direction or curve; the "rising ratio" phrasing is industry lore about remote-cutoff tubes, not a FabFilter statement.
- (c) "Opto = LDR with memory/history-dependent release" is not claimed by FabFilter for either Opto or Op-El. Treat it as general engineering knowledge, not vendor documentation.
- (c) Mix Online's review frames Op-El and Vari-Mu as Classic-group styles, consistent with the help page. [Mix](https://www.mixonline.com/technology/reviews/plug-ins/mix-review-fabfilter-pro-c3-compressor)

### Gaps
- No primary academic source was retrieved this session for LDR (opto) memory effects or FET (1176-style) modelling; these should be sourced separately (e.g. virtual analog literature) if the report needs them.
- FabFilter does not publish detector math for any style.

## 3. Multiband crossovers and Weiss DS5 phase modes

### Takeaway
Weiss DS5 (Softube, 2026) is a 2 to 5 band compressor built on the DS1-MK3 using "phase compensated 24 dB/octave" crossovers with three modes: Dynamic Phase (minimum phase, phase varies with gain, no added latency), Static Phase (constant phase shift regardless of compression, no added latency), Linear Phase (phase shift compensated and replaced by fixed delay, "Weiss EQ1 technology", +372 ms latency). This directly illustrates the band-summing issue: when bands get different gain, a minimum-phase split stops summing to a pure allpass, which is what the Static and Linear modes address.

### Cited Findings
- (a) Crossovers are "phase compensated 24 dB/octave filters"; 2 to 5 bands. [Softube DS5 manual](https://www.softube.com/user-manuals/weiss-ds5-multiband-compressor)
- (a) Dynamic Phase uses a minimum-phase implementation "similar to that of a dynamic equalizer"; its phase changes with gain reduction and makeup gain; no latency. [Softube DS5 manual](https://www.softube.com/user-manuals/weiss-ds5-multiband-compressor)
- (a) Static Phase: phase shift stays constant whether or not the compressors are working; no added latency. [Softube DS5 manual](https://www.softube.com/user-manuals/weiss-ds5-multiband-compressor)
- (a) Linear Phase: phase shift compensated and replaced with a fixed delay using "Weiss EQ1 technology"; adds 372 ms. Base latency (Low Latency or Static/Dynamic without Preview) 4.5 ms at 44.1 kHz, 3.3 ms at 48 kHz, 1.3 ms at 192 kHz. Preview latency is given inconsistently in the same manual (72 ms vs 63 ms). [Softube DS5 manual](https://www.softube.com/user-manuals/weiss-ds5-multiband-compressor)
- (a) Manual recommends Dynamic Phase as the go-to for most mix work and Static/Dynamic for low latency. [Sound On Sound news](https://www.soundonsound.com/news/ds5-multiband-compressor-softube-weiss); [Weiss announcement](https://weiss.ch/?p=8207)
- (a) Per-band release is program dependent: audio is monitored by "peak amplitude and RMS", and comparing the two selects between Release Fast and Release Slow; Average sets the transition; Release Delay; an expert "RMS" time constant for the peak detector in the release circuit. Detector filters can follow the band filters or be free. [Softube DS5 manual](https://www.softube.com/user-manuals/weiss-ds5-multiband-compressor)

### Inferences
- (c) LR4 (two cascaded 2nd-order Butterworth sections) sums low+high to a flat-magnitude allpass with 360 degrees total phase rotation at high frequencies; this is textbook but was not re-sourced this session. "Phase compensated 24 dB/oct" in DS5 is consistent with LR4 plus allpass compensation of the other bands, but Softube does not name Linkwitz-Riley.
- (c) Static Phase most plausibly means each band (or the summed output) is passed through a matched allpass so the summed phase is the same fixed allpass response regardless of band gains; Softube does not give the topology.
- (c) Linear Phase latency of 372 ms (about 16,400 samples at 44.1 kHz) implies long FIR filters, consistent with the general rule that linear-phase FIR crossovers add latency of half the filter length.

### Gaps
- No primary source was retrieved this session for Linkwitz-Riley summing (e.g. Linkwitz 1976 JAES, or Lipshitz & Vanderkooy "A Family of Linear-Phase Crossover Networks" 1986). Add if needed.
- Softube does not disclose Static Phase implementation details.

## 4. Lookahead limiter design

### Takeaway
The described architecture (delay line, per-sample required gain, sliding minimum/peak-hold, finite smoothing so gain is down before the peak, configurable release) is exactly what Geraint Luff's Signalsmith article "Designing a straightforward limiter" (2022) presents. Dario Sanfilippo's IFC-22 paper gives an alternative low-distortion approach with cascaded exponential smoothers. Lemire's streaming max-min algorithm is the standard O(1) amortised implementation of the sliding minimum.

### Cited Findings
- (b) Core idea: compute the maximum gain keeping each sample under the threshold, then smooth that curve so it never exceeds the per-sample maximum; delay the audio by the attack length so gain reduction aligns before each peak. Applying the per-sample gain directly is a hard clipper. [Signalsmith: Designing a straightforward limiter](https://signalsmith-audio.co.uk/writing/2022/limiter/)
- (b) Moving minimum (inverted peak-hold) guarantees the next N outputs are at or below each input; followed by a finite weighted moving average no longer than the hold ("if the moving-average is finite, the output will be strictly below the input"); recommends cascaded box filters (BoxStackFilter). [Signalsmith](https://signalsmith-audio.co.uk/writing/2022/limiter/)
- (b) Example parameters: attack 5 ms (= hold + smoothing = latency), extra hold 15 ms, release 40 ms; release placed before smoothing. Release options: exponential, constant-rate, constant-time, and cascades of these. Mentions inter-sample peaks needing upsampling, adaptive release and multiband as extensions. [Signalsmith](https://signalsmith-audio.co.uk/writing/2022/limiter/)
- (b) Cites Dario Sanfilippo, "Envelope Following Via Cascaded Exponential Smoothers for Low-Distortion Peak Limiting and Maximisation", Proc. International Faust Conference (IFC-22), as a trade of latency for distortion. [Signalsmith](https://signalsmith-audio.co.uk/writing/2022/limiter/); Sanfilippo's code: [LimiterClass on GitHub](https://github.com/dariosanfilippo/LimiterClass)
- Open-source implementations: magnetophon's LazyLimiter (Faust) [GitHub](https://github.com/magnetophon/LazyLimiter); sf-limiter (Python) states its design follows the Signalsmith article (moving minimum, exponential release, cascaded box smoothing) [PyPI](https://pypi.org/project/sf-limiter/).
- (b) UA (2004) notes that with look-ahead peak limiting an FIR level-tracking filter is needed if the detector is to reach signal level by the end of the look-ahead period. [UA Webzine](https://www.uaudio.com/webzine/2004/september/text/content2.html)

### Inferences
- (c) Lemire, "Streaming Maximum-Minimum Filter Using No More than Three Comparisons per Element", Nordic Journal of Computing 13(4), 2006 (arXiv cs/0610046) is the standard monotonic-deque algorithm; not fetched this session.
- (c) Zölzer (ed.), DAFX (2nd ed. 2011), Ch. 4 "Nonlinear processing" covers limiter/compressor block diagrams with lookahead; not fetched this session.

### Gaps
- x42-limiter (dpl.lv2) and LSP Limiter sources were not inspected this session; their specific envelope designs are unverified.
- Airwindows limiters were not inspected.

## 5. Multi-stage limiting and Newfangled Elevate

### Takeaway
Elevate's 26-band auditory-model filterbank is confirmed by reviews and distributor copy; Newfangled/Eventide describe it as a multiband limiter with "human-ear EQ". The filter details (Mel/critical-band spacing, overlapping triangular filters) come from reviews, not from a vendor page retrieved this session. The adaptive algorithms are proprietary.

### Cited Findings
- (a, via distributor) Marketing: "a unique multiband limiter, human-ear EQ, and audio maximizer". [Sweetwater](https://www.sweetwater.com/store/detail/ElevateBun--eventide-elevate-bundle-by-newfangled-audio-plug-in)
- Reviews: adaptive limiter analyses 26 frequency bands and alters gain, speed and transients per band in real time [Plugin Boutique](https://www.pluginboutique.com/product/2-Effects/50-Mastering-/4553-Elevate-Mastering-Bundle?a_aid=dtmprice); sub-modules are Filter Bank, Limiter/EQ, Transient, Clipper [Sound On Sound](https://www.soundonsound.com/reviews/newfangled-audio-elevate?amp); triangular filter frequencies can be detached from the default Mel scale as in EQuivocate [Tape Op](https://tapeop.com/reviews/gear/133/elevate-mastering-plug-in-bundle).
- Reviews: Adaptive Speed sets attack, release and lookahead per band; Adaptive Gain lets bands differ by up to 12 dB; Adaptive Gain/Speed/Transient and Clipper Shape can be bypassed. [Mix Online](https://www.mixonline.com/recording/review-newfangled-audio-elevate-mastering-limiter); [DJ Booth](https://djbooth.net/pro-audio/2018-09-10-newfangled-elevate-mastering-limiter-review/)
- Mix Online notes no per-band thresholds. [Mix Online](https://www.mixonline.com/recording/review-newfangled-audio-elevate-mastering-limiter)
- iZotope's own docs describe Ozone's Maximizer as limiter-plus-optional-stages (Transient Emphasis before limiting; see section 7). [iZotope Ozone 9 Maximizer help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/maximizer/index.html)

### Inferences
- (c) Elevate itself is a multi-stage chain (transient shaping, 26-band limiter, then clipper), which supports the general "multi-stage limiting" claim; the order is from the SOS module list, not a vendor block diagram.

### Gaps
- The Elevate User Guide PDF (Full Compass) returned HTTP 403; Newfangled's own wording on "critical bands"/Mel spacing, lookahead and true-peak handling is unverified. [Full Compass PDF](https://www.fullcompass.com/common/files/32095-EventideElevateUserGuide.pdf)

## 6. True peak: ITU-R BS.1770-5, codecs, Apple afclip

### Takeaway
Verified from the BS.1770-5 PDF (2023): Annex 2 presumes 48 kHz, uses 4x oversampling to 192 kHz with an example "order 48, 4-phase, FIR interpolating" filter, optional 12.04 dB pre-attenuation for integer arithmetic, absolute value, and dB TP output. The Recommendation itself quantifies residual under-read (up to 0.688 dB at 4x for fnorm 0.5). Apple's Digital Masters guide confirms afclip detects both on-sample and inter-sample clipping and warns that files without PCM overs can clip after AAC encoding.

### Cited Findings
- (b) Rec. ITU-R BS.1770-5 (revision history 2006, 2007, 2011, 2012, 2015, 2023). [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf)
- (b) Annex 2: "The discussion that follows presumes a 48 kHz sample rate." Steps: attenuate 12.04 dB (2-bit shift; "not necessary if the calculations are performed in floating point"), 4x oversample 48 to 192 kHz, filter, absolute value, compensate 12.04 dB, convert to dB TP. "Higher sampling rates and over-sampling ratios are preferred"; for 96 kHz input 2x is sufficient. Example coefficients are "for the order 48, 4-phase, FIR interpolating" filter ("one set of filter coefficients... that would satisfy the requirements", i.e. an example, not mandatory). [ITU-R BS.1770-5](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf)
- (b) Informative attachment (contributed by AES SC-02-01): worst-case under-read = 20 log(cos(pi fnorm / n)); at 4x: 0.554 dB (fnorm 0.45), 0.688 dB (fnorm 0.5); at 8x: 0.136 / 0.169 dB. Peak-sample meters can under-read by 3 dB for a tone at fs/4. [ITU-R BS.1770-5](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf)
- (a) Apple Digital Masters guide: afclip "can be used to check any audio file for clipping. This is especially important for checking an encoded file... levels that don't show overs on PCM can still cause clipping when encoded." By default afclip "does inter-sample clip detection" and reports inter-sample and on-sample clip totals; outputs a stereo file with a right channel marking clipped samples. AURoundTripAAC compares 256 kbps AAC to source in real time with clip and peak detection. Apple recommends "at least 1 dB of headroom". Apple's pipeline creates a 32-bit float intermediate (CAF) after SRC before AAC encoding, "eliminating the need for adding dither". [Apple Digital Masters PDF](https://apple.com/itunes/docs/apple-digital-masters.pdf)
- Third-party: iZotope says the usual recommendation of at most -1 dBTP is "not always sufficient to prevent clipping" after lossy encoding; RX 7.01+ "Prevent clipping" option for codec previews. [iZotope Learn](https://www.izotope.com/en/learn/avoid-artifacts-with-clip-free-compression-in-rx-7)

### Inferences
- (b/c) The BS.1770 oversampling meter still under-reads by up to about 0.55 to 0.69 dB at 4x, so a limiter ceiling at "0 dBTP" per BS.1770 is not a mathematical guarantee even before encoding; and lossy codecs (AAC, Vorbis, MP3) alter waveforms, so no PCM-domain true-peak ceiling guarantees post-decode peaks. Apple and iZotope both state the encoding risk; no source retrieved quantified Vorbis specifically.
- (c) Note: Apple says the oversampling at DACs is "four times", matching the BS.1770 4x convention.

### Gaps
- No source this session quantified typical peak overshoot for AAC vs Vorbis vs Opus at given bitrates.
- Apple does not specify afclip's inter-sample detection oversampling factor.

## 7. iZotope IRC history (IRC I to IV, LL, IRC 5 in Ozone 12)

### Takeaway
Ozone 9 help documents IRC LL, I, II, III (Clipping/Crisp/Balanced/Pumping) and IV (Classic/Modern/Transient), with IRC IV described as limiting the frequency bands that contribute most to peaks, while the Maximizer overall "is not a multiband effect". iZotope's own Ozone 12 interview with Alexey Lukin says IRC 5 is Ozone's first truly multiband limiter and that IRC 4 used a "spectral shaper". The official Ozone 12 Maximizer help page was not located.

### Cited Findings
- (a) IRC LL: IRC I loudness maximisation "with lower latency", lowest CPU. IRC I: reacts quickly to transients (less pumping), slower on steady bass (less distortion). IRC II: like IRC I but "optimized to preserve transients even more". IRC III: "most aggressive limiting by using an advanced psychoacoustic model", high CPU and latency; styles Clipping, Crisp, Balanced, Pumping (Pumping = legacy Ozone 5.01 behaviour, release unconstrained). [Ozone 9 Maximizer help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/maximizer/index.html)
- (a) IRC IV: "As the signal goes farther over the threshold, the IRC IV algorithm limits frequency bands" that contribute most to peaks; spectrum unaltered when no limiting needed; styles Classic, Modern, Transient. Doc also states "The Maximizer applies to the entire bandwidth of the mix; it is not a multiband effect." True Peak mode accounts for inter-sample peaks that can exceed sample peaks by more than 3 dB. Character control sets attack/release from Fast (0) to Slow (10). [Ozone 9 Maximizer help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/maximizer/index.html)
- (a) Ozone 8 help reportedly says IRC IV uses "dozens of psychoacoustically spaced bands" (seen in search snippet, not fetched). [Ozone 8 Maximizer help](https://s3.amazonaws.com/izotopedownloads/docs/ozone8/maximizer/index.html)
- (a) iZotope blog (Lukin): IRC 5 is "the first multiband limiter algorithm in Ozone"; prior IRCs were single-band; IRC 4 "used a spectral shaper"; IRC 5 had serious CPU and latency demands. [iZotope blog: Inside Ozone 12](https://shopify.izotope.com/community/blog/inside-ozone-12) (page was down when fetched; content from search snippets only)
- Press: MusicTech describes IRC 5 as a four-band multiband limiter [MusicTech](https://musictech.com/reviews/plug-ins-effects/izotope-ozone-12-review/); Sound On Sound (Dec 2025) cautions IRC 5 is not always best [Sound On Sound](https://www.soundonsound.com/reviews/izotope-ozone-12-advanced?amp).

### Inferences
- (c) The two iZotope descriptions of IRC IV are reconcilable: a frequency-dependent spectral shaper with many analysis bands driving a single broadband limiter, versus IRC 5 with independent band limiters. The "four bands" for IRC 5 is a press claim only.

### Gaps
- Official Ozone 12 help for IRC 5 (band count, crossovers, latency) not found; iZotope blog page was in maintenance when fetched.
- No iZotope patent for IRC was searched.

## 8. Dither and noise shaping; POW-r and MBIT+

### Takeaway
TPDF dither and error-feedback noise shaping weighted toward hearing thresholds are standard academic results (Lipshitz, Vanderkooy, Wannamaker; not re-fetched this session). POW-r is a 1997 to 1999 consortium algorithm (Lake/Dolby, Weiss, Millennia, Z-Systems) with three modes; Avid docs describe Type 1 as low-order and Type 3 as high-order psychoacoustic shaping; Wikipedia gives 9th order for POW-r 3. No patent numbers were found for POW-r or MBIT+. MBIT+ is iZotope's proprietary algorithm with no public math.

### Cited Findings
- (a) Avid: POW-r Type 1 "psychoacoustically optimized low order noise shaping curve"; Type 3 "psychoacoustically optimized high order noise shaping curve". [Avid Pro Tools POW-r help](https://apps.avid.com/proToolsFirstHelp/version12.0/enu/Pro%20Tools%20First%20Help/digirack-POWrDither.47.4.html)
- Wikipedia: POW-R = Psychoacoustically Optimized Wordlength Reduction; consortium of Lake Technology (Dolby), Weiss Engineering, Millennia Media, Z-Systems; developed 1997 to 1998, products 1999; original based on narrow-band Nyquist dither; variants for simple, limited-range and wide-range programme; POW-R3 uses a 9th-order filter; optimised for apparent dynamic range at normal listening levels rather than absolute threshold. No patents cited. [Wikipedia: POW-R](https://en.wikipedia.org/wiki/POW-R)
- (a) Apogee states UV22 "does not constitute a new flavor of dither noise". [Apogee KB](https://knowledge.apogeedigital.com/dither-and-uv22-what-does-dither-do-why-do-digital-systems-need-it)
- MBIT+ is described only in secondary sources as psychoacoustically optimised noise placement. [MusicProductionWiki](https://musicproductionwiki.com/bible/dithering) (secondary; its POW-r type descriptions conflict with Avid's)
- (a) Apple's AAC pipeline (32-bit float intermediate) eliminates the need to add dither for AAC delivery. [Apple Digital Masters PDF](https://apple.com/itunes/docs/apple-digital-masters.pdf)

### Inferences
- (b, not fetched this session) Core references: Lipshitz, Wannamaker & Vanderkooy, "Quantization and Dither: A Theoretical Survey", JAES 40(5), 1992 (TPDF of 2 LSB peak-to-peak makes the first and second error moments signal-independent); Lipshitz, Vanderkooy & Wannamaker, "Minimally Audible Noise Shaping", JAES 39(11), 1991 (error-feedback filters weighted to a threshold-of-hearing curve); Wannamaker, "Psychoacoustically Optimal Noise Shaping", JAES 40(7/8), 1992. Confirm citations before publication.

### Gaps
- No patents for POW-r or MBIT+ were found in this session's searches; an explicit USPTO/Google Patents search was not performed.
- iZotope's own MBIT+ documentation was not retrieved.

## Summary of claim verdicts
- Giannoulis et al. 2012 as reference architecture: **verified (citation)**, details from prior knowledge.
- Pro-C 3 styles: **verified (a)**; Vari-Mu feedback with level-dependent ratio confirmed; Op-El documented only as opto-like tube; no FET style and no LDR memory claim from FabFilter.
- LR4 flat sum: **not re-sourced** (textbook). Weiss DS5 modes: **verified (a)** and correctly mapped to minimum/static/linear phase.
- Lookahead limiter recipe: **verified (b)** via Signalsmith and Sanfilippo; Lemire and Zölzer cited from knowledge.
- Elevate 26 bands: **verified via reviews**; vendor manual inaccessible.
- BS.1770 4x at 48 kHz with 48th-order 4-phase FIR: **verified (b)**; under-read table adds precision. AAC encoding risk: **verified (a) Apple**; afclip detects inter-sample clips by default.
- IRC history: **verified (a) for I to IV and LL**; IRC 5 multiband confirmed by iZotope interview; band count unofficial.
- POW-r: **partially verified**; no patents found; MBIT+ undisclosed.
