# Stereo imaging / M/S tools and loudness / analysis metering: verified algorithms

Evidence labels used below: (a) standard or vendor-documented, (b) academic literature, (c) inferred. Research date: 2026-12-05. Primary standards text (ITU-R BS.1770-5, EBU Tech 3341 and 3342 in their 2023 editions) was downloaded and read directly; values below are quoted from those PDFs.

## 1. M/S encoding, per-band width and mono bass

### Takeaway
M/S is a fixed 2x2 sum/difference matrix; the scaling (1/2, 1/sqrt(2) or 1) is a convention, not a standard, and only affects level bookkeeping. iZotope documents per-band width as gain applied to the side signal per crossover band, with -100 giving an effectively mono band, which is the documented basis of "mono bass" in Ozone Imager.

### Cited Findings
- (a) Ozone Imager "Width" is documented as "the amount of gain applied to side channel content"; positive values increase and negative values decrease perceived width per band, and "a setting of -100 will make the output of the associated band effectively mono." (Source: [iZotope Ozone 9 Imager help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/imager/index.html))
- (a) Ozone multiband modules support up to four bands with user-set crossover points in the Crossover Spectrum view; "Link Bands" moves all width controls by the same amount. (Source: [iZotope Ozone 9 Imager help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/imager/index.html))
- (a) If the input is mono or dual mono, width controls have no effect unless Stereoize is enabled (because S = 0, so scaling S does nothing). (Source: [iZotope Ozone 9 Imager help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/imager/index.html))
- (a, open-source code) An open-source metering crate defines M = (L+R)/sqrt(2), S = (L-R)/sqrt(2), the power-preserving (orthonormal) convention. (Source: [oximedia-metering correlation.rs](https://docs.rs/crate/oximedia-metering/latest/source/src/correlation.rs))

### Inferences
- (c) The two common conventions: M=(L+R)/2, S=(L-R)/2 with decode L=M+S, R=M-S (unity decode, M equals L for a centred mono source); and M=(L+R)/sqrt(2), S=(L-R)/sqrt(2) with decode L=(M+S)/sqrt(2), R=(M-S)/sqrt(2) (orthonormal, preserves total power, self-inverse). A third convention, M=L+R, S=L-R with a 1/2 on decode, also exists. All are exact and lossless; they differ by a 6 dB or 3 dB level offset in M/S meters and in where the gain staging lands. This is straightforward linear algebra, not taken from a standard.
- (c) "Mono bass" = split with a crossover, set side gain of the low band to 0 (S_low = 0), recombine. For the sum to remain flat, the crossover should be magnitude-complementary (e.g. Linkwitz-Riley or linear-phase); iZotope does not document its crossover topology in the page read.

### Gaps
- No standards body (AES/ITU/EBU) document found that mandates an M/S scaling convention.
- iZotope's crossover filter type (minimum-phase LR vs linear-phase) for Imager was not documented in the page read.
- "Recover Sides" (Ozone 10+ Imager) was not described in the Ozone 9 docs fetched; current Ozone 11/12 Imager docs (docs.izotope.com) returned HTTP 403.

## 2. Widening by decorrelation and Ozone Imager "Stereoize"

### Takeaway
iZotope documents Stereoize Mode I as a Haas-delay process and Mode II as velvet-noise decorrelation via convolution, and in both cases the generated signal is injected only into the Side channel, which is why iZotope calls it mono compatible: on fold-down (L+R) the added S cancels exactly. The comb-filtering risk on mono applies to widening methods that alter L and R asymmetrically (e.g. delaying one channel), not to pure M-to-S injection.

### Cited Findings
- (a) Mode I: "Haas Effect-based decorrelation processing. This mode creates a delayed copy of the mid channel signal and injects it into the side channel." Mode II: "a newly developed alternative... has a slightly different tonal quality from the original and helps to preserve transients at higher settings." "The Stereoize effect is completely mono compatible." (Source: [iZotope Ozone 9 Imager help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/imager/index.html))
- (a) "Mode I uses Haas delay principles to convert mid to side"; "Mode II uses Velvet Noise decorrelation and convolution to convert mid to side"; "Neither mode will compromise the mono compatibility of the source as they both create pure side-channel content." (Source: [iZotope Learn, 6 tips for Ozone Imager](https://www.izotope.com/en/learn/6-tips-for-using-imager-in-ozone-9.html))
- (press) Reviewers characterise Stereoize I as more "colorful"/phasey and Stereoize II as subtler. (Source: [Bedroom Producers Blog, Ozone Imager v2](https://bedroomproducersblog.com/2019/12/12/izotope-ozone-imager-v2/), via search snippet, not fetched)

### Inferences
- (c) Mono compatibility in the narrow sense (L+R contains no trace of the added signal) is mathematically true for pure S injection. However in stereo playback L = M + S' and R = M - S', so with S' = delayed M each speaker channel individually contains M plus/minus a delayed M, i.e. a comb filter per channel (complementary combs in L and R). Mode I therefore comb-filters each side individually even though the mono sum is clean; this is consistent with reviewers hearing it as "phasey". Mode II replaces the single delay with a velvet-noise (sparse random) FIR, which spreads the notches and sounds smoother.
- (c) Widening by inter-channel delay (Haas on one channel) or by different allpass chains in L and R does cause comb filtering/colouration on mono fold-down, because L+R then sums a signal with a delayed or phase-shifted copy of itself.

### Gaps
- iZotope does not publish delay times, velvet-noise density, or filter lengths for either mode.
- No AES paper by iZotope on Stereoize found. Velvet-noise decorrelation as a technique is in the academic literature (Aalto University work by Välimäki and colleagues), but I did not fetch those papers in this session, so it is listed here as a pointer, not a verified citation.

## 3. Phantom-centre extraction / upmixing; Avendano & Jot; Leapwing CenterOne

### Takeaway
The Avendano & Jot JAES 2004 paper is confirmed: it compares the STFTs of L and R, uses a similarity measure to estimate per-bin panning, and applies non-linear mapping functions to extract and re-pan sources; the inter-channel coherence ambience extraction belongs to their related 2002 work and patent. Leapwing does not publish CenterOne's algorithm; it is described as proprietary, not M/S based, and per Sound On Sound licensed from two French DSP companies.

### Cited Findings
- (b) Avendano, C. & Jot, J.-M., "A Frequency-Domain Approach to Multichannel Upmix", JAES vol. 52, no. 7/8, pp. 740-749, July 2004. The abstract describes STFT comparison of left and right, a similarity measure to identify panning coefficients per time-frequency region, mapping functions for extraction and re-panning, demonstrated in a 2-to-5 upmix. (Source: [AES E-Library elib 13016](https://www.aes.org/e-lib/browse.cfm?elib=13016))
- (b) The coherence-based ambience extraction (coherence near zero in reverberant, decorrelated TF regions, weighted by a non-linear mapping) is in "Frequency Domain Techniques for Stereo to Multichannel Upmix" (AES 22nd Int. Conf., 2002) and patent US7567845. (Sources: [AES E-Library elib 11131](https://www.aes.org/e-lib/browse.cfm?elib=11131); [US7567845B1](https://patents.google.com/patent/US7567845))
- (press) CenterOne "apparently doesn't use M-S techniques at all", relying on "sophisticated panning and spatial manipulation algorithms licensed from two French DSP companies"; Center Prominence boosts/cuts the L/R-correlated phantom centre "without modifying overall stereo width or frequency content"; recombined split outputs null perfectly against the original. (Source: [Sound On Sound, Leapwing CenterOne review](https://www.soundonsound.com/reviews/leapwing-audio-centerone))
- (vendor via retailer) "Leapwing's proprietary Center Prominence technology identifies the actual phantom center of your stereo signal, allowing you to change its level while leaving unique left and right information untouched"; v2 raised the range to +/-9 dB; v3 adds EQ, multiband and sidechain. (Sources: [Plugin Boutique CenterOne](https://www.pluginboutique.com/product/2-Effects/27-Stereo-Width/5252-CenterOne); [Sound On Sound, CenterOne v2](https://www.soundonsound.com/reviews/leapwing-centerone-v2); [Production Expert, CenterOne 3](https://www.production-expert.com/production-expert-1/leapwing-audio-centerone-3-phantom-centre-processing-plugin), via search snippets)
- (press) Center Width acts as a psychoacoustic "window" deciding whether e.g. a source panned 30% left lands in the L or C output. (Source: [Sound On Sound, CenterOne v2](https://www.soundonsound.com/reviews/leapwing-centerone-v2), via search snippet)

### Inferences
- (c) A "Center Width" that classifies sources by pan position is behaviourally consistent with a per-bin panning-index method of the Avendano-Jot type (mask by estimated pan angle), but Leapwing has not confirmed this. The perfect-null property implies a complementary split (C + L' + R' reconstructs input), which any mask-based method with masks summing to 1 provides.
- (c) PCA-based (per-band principal component / eigenvector) centre extraction is a known alternative in the upmix literature; not verified in this session.

### Gaps
- The Avendano-Jot 2004 full text is paywalled; exact similarity function and mapping curves not read.
- Leapwing's own site (leapwingaudio.com/centerone) returned 404; no first-party technical description found. Identity of the "two French DSP companies" not stated.
- No first-hand source on PCA upmix methods gathered.

## 4. Correlation meter and goniometer / vectorscope

### Takeaway
Vendor docs and press confirm the +1 (identical) to -1 (polarity inverted) scale and the 45-degree rotated L/R display in which mono is vertical; the normalised formula and integration time are not standardised in the sources found.

### Cited Findings
- (a) Ozone Imager correlation meter "indicates the degree of similarity (or correlation) between the left and right channels"; identical channels read +1. Lissajous: vertical patterns mean L and R similar (near mono), horizontal patterns mean very different channels with possible mono problems. Polar Sample plots dots per sample; Polar Level plots rays of sample averages. (Source: [iZotope Ozone 9 Imager help](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/imager/index.html))
- (press) Goniometer: L on one axis, R on the other, "the entire plot is rotated 45 degrees anticlockwise" so dual mono is a vertical line; +1 = identical signals, -1 = identical signals 180 degrees out of phase. (Source: [Sound On Sound, stereo audio metering](https://www.soundonsound.com/sound-advice/what-why-how-stereo-audio-metering))
- (open-source code) Correlation computed as Pearson correlation between L and R, range -1 to +1. (Source: [oximedia-metering correlation.rs](https://docs.rs/crate/oximedia-metering/latest/source/src/correlation.rs))

### Inferences
- (c) Rotating L/R axes by 45 degrees is exactly plotting M (vertical) against S (horizontal) under the 1/sqrt(2) convention, so "goniometer plots M vs S" is correct.
- (c) Typical meter formula: r = E[L R] / sqrt(E[L^2] E[R^2]), with E[] a running average (exponential or windowed). Most audio meters omit mean removal (audio is near zero-mean), so it is normalized cross-correlation at lag 0 rather than strict Pearson. Note r is computed on L/R, so it is unaffected by the M/S scaling choice.

### Gaps
- No standard (IEC/AES/EBU) found specifying the correlation meter integration time or formula in this session; vendors vary.

## 5. ITU-R BS.1770-5, EBU R128 / Tech 3341 / 3342, true peak

### Takeaway
All claimed values are confirmed from the standards text, with two corrections: the K-weighting is specified as two 48 kHz biquads (the "+4 dB above ~1.5 kHz" and "~38 Hz" figures are characterisations, best matched by libebur128's derived f0 = 1681.97 Hz, G = 3.9998 dB and f0 = 38.135 Hz), and the BS.1770-5 change versus -4 is the addition of Annex 4 for object-based / mixed channel-object audio (render first to a BS.2051 layout, then measure, and report renderer and layout). Tech 3342 requires short-term values at a rate of at least 10 Hz.

### Cited Findings
BS.1770-5 (11/2023, approved 2023; revision years 2006-2007-2011-2012-2015-2023), read directly:
- (a) Algorithm stages: K weighting, per-channel mean square, channel-weighted sum (LFE excluded), gating of 400 ms blocks overlapping by 75% with thresholds at -70 LKFS and -10 dB relative. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) Stage 1 (shelving filter modelling the head as a rigid sphere), 48 kHz: b0 = 1.53512485958697, b1 = -2.69169618940638, b2 = 1.19839281085285, a1 = -1.69065929318241, a2 = 0.73248077421585. Stage 2 (high pass, "RLB"): b0 = 1.0, b1 = -2.0, b2 = 1.0, a1 = -1.99004745483398, a2 = 0.99007225036621. Other sample rates must reproduce the same response. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) Mean square z_i = (1/T) integral y_i^2 dt; L_K = -0.691 + 10 log10(sum G_i z_i) LKFS; -0.691 cancels K-weighting gain at 997 Hz, so a 0 dBFS 997 Hz sine in L, C or R reads -3.01 LKFS. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) Channel weights (Annex 1, Table 3): L, R, C = 1.0 (0 dB); Ls, Rs = 1.41 (about +1.5 dB). Annex 3 (arbitrary layouts): G = 1.41 for |elevation| < 30 deg and 60 <= |azimuth| <= 120 deg; 1.00 otherwise (including all elevated channels). (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) Gating: Tg = 400 ms, overlap 75% (step 100 ms), incomplete final blocks discarded; Gamma_a = -70 LKFS; Gamma_r = (absolute-gated loudness) - 10. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) True peak (Annex 2): optional 12.04 dB attenuation (unnecessary in float), 4x oversampling 48 to 192 kHz, example order-48 4-phase FIR interpolator (12 taps per phase, coefficients tabulated), absolute value, 20log10 in dBTP. Higher rates need proportionately less oversampling (96 kHz: 2x); higher rates/ratios preferred. Informative attachment: a peak-sample meter can under-read by 3 dB for a tone at fs/4. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf))
- (a) New in -5: "recommends 3" plus Annex 4: object-based or mixed channel/object signals are first rendered to a loudspeaker configuration (BS.2051 for advanced sound systems) and measured with Annexes 1 and 3; loudspeaker configuration and rendering algorithm should be reported. Attachment to Annex 4 reports loudness differences of 2.1 to 4.1 LU across layouts with one renderer, and 0.3 (9+10+3) to 5.9 LU (0+2+0 stereo) across renderers for one layout. (Source: [ITU-R BS.1770-5 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf); [ITU-R BS.1770-5 table of contents](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!TOC-HTM-E.htm))
- (a) EBU Tech 3341 (V4, Nov 2023; V2 2011 changed relative gate from -8 to -10 LU): Momentary = sliding rectangular 0.4 s window, ungated; Short-term = sliding rectangular 3 s, ungated, live update at least 10 Hz; Integrated per BS.1770 gating, live update at least 1 Hz; no added ballistics (explicitly not the BS.1771 first-order IIR); scales "EBU +9" (-18 to +9 LU) default and "EBU +18" (-36 to +18 LU); target -23.0 LUFS = 0 LU; true-peak must meet test signals 15-23 tolerances. (Source: [EBU Tech 3341 PDF](https://tech.ebu.ch/docs/tech/tech3341.pdf))
- (a) EBU Tech 3342 (V4, Nov 2023; V3 Jan 2016 set minimum calculation frequency at least 10 Hz): LRA from short-term loudness (3 s sliding window), minimum overlap 2.9 s between blocks; absolute gate -70 LUFS, relative gate -20 LU below the absolute-gated integrated short-term level; LRA = 95th percentile minus 10th percentile. Reference MATLAB: ABS_THRES = -70, REL_THRES = -20, PRC_LOW = 10, PRC_HIGH = 95. (Source: [EBU Tech 3342 PDF](https://tech.ebu.ch/docs/tech/tech3342.pdf))
- (open-source) libebur128 derives the filters analytically: shelf f0 = 1681.974450955533 Hz, G = 3.999843853973347 dB, Q = 0.7071752369554196; high pass f0 = 38.13547087602444 Hz, Q = 0.5003270373238773 (bilinear with K = tan(pi f0/fs)); weights 1.41 for surround at +/-60, 90, 110 deg, 2.0 for dual mono; absolute gate implemented as -70 + 0.691 in energy; LRA percentiles 0.10 / 0.95; true peak via 49-tap Hann-windowed sinc polyphase, 4x below 96 kHz, 2x below 192 kHz, none at 192 kHz and above. (Source: [libebur128 ebur128.c](https://raw.githubusercontent.com/jiixyj/libebur128/master/ebur128/ebur128.c))

### Inferences
- (c) The claim "high shelf about +4 dB above ~1.5 kHz" is right in spirit; the analytically matched shelf corner is ~1.68 kHz with +4.0 dB. "RLB high-pass ~38 Hz" matches 38.1 Hz, Q ~0.5.
- (c) "Channel weight surround 1.41" is a linear power weight (applied to mean square), i.e. +1.5 dB, not an amplitude gain.
- (c) libebur128 appears to compute short-term blocks for LRA on a 1 s hop (counter reset to 20 of 30 x 100 ms units, as reported by the code extraction). If so that is coarser than the Tech 3342 V3 requirement (at least 10 Hz / 2.9 s overlap). Treat as a lead to check, not a confirmed defect.
- (c) True-peak 4x is a minimum for 48 kHz; with the example filter, residual under-read of inter-sample peaks remains possible, which is why Tech 3341 defines tolerance tests.

### Gaps
- BS.1770-5 itself contains no changelog listing all differences from -4; besides Annex 4 and recommends 3, any editorial changes in Annexes 1 to 3 were not diffed line-by-line against -4.
- EBU R 128 (the recommendation document itself) was not re-fetched; -23 LUFS target and -1 dBTP maximum are referenced via Tech 3341 (target) only. Max true-peak -1 dBTP is a gap in this note.

## 6. Spectrum analysers: FFT, smoothing, 4.5 dB/oct slope

### Takeaway
The 4.5 dB/oct display tilt is vendor-documented as the default in both FabFilter Pro-Q (pivot 1 kHz) and Voxengo SPAN; it is a display convention, not a standard. Voxengo exposes FFT block size, window overlap and fractional-octave smoothing. iZotope Tonal Balance Control internals were not documented in sources found.

### Cited Findings
- (a) Pro-Q Tilt "tilts the measured spectrum around 1 kHz with a specified slope"; "the default setting of 4.5 dB/oct results in a natural looking spectrum, resembling best how loudness is perceived by the human ear." (Source: [FabFilter Pro-Q 4 help, analyzer](https://fabfilter.com/help/pro-q/using/analyzer))
- (vendor forum) FabFilter staff: the first Pro-Q 4.00 installer defaulted to 0 dB/oct tilt while Pro-Q 3 used 4.5 dB/oct; later installers restored 4.5. (Source: [FabFilter forum](https://prod.fabfilter.com/forum/add-comment/6750), via search snippet)
- (a) Voxengo SPAN defaults to a 4.5 dB/oct slope; settings include Fourier block size in samples and FFT window overlap; larger block size improves low-frequency resolution; pink noise has a -3 dB/oct slope, so a 3 dB/oct setting displays it flat. (Sources: [Voxengo SPAN user guide PDF](https://www.voxengo.com/files/userguides/VoxengoSPAN_en.pdf/getbyname/Voxengo%20SPAN%20User%20Guide%20en.pdf); [Voxengo Q&A, spectrum analysis](https://www.voxengo.com/qna/spectrum-analysis-28/), via search snippets)
- (changelog) SPAN added 1/9, 1/12, 1/24 and 1/48 octave smoothing options across versions. (Source: [Softpedia SPAN changelog](https://www.softpedia.com/progChangelog/Voxengo-Span-Changelog-117026.html), secondary)

### Inferences
- (c) Pink noise per FFT bin falls 3 dB/oct; a 4.5 dB/oct tilt overcompensates by 1.5 dB/oct, so a typical music mix (which falls faster than pink at HF) looks roughly flat. Fractional-octave smoothing averages bin power over a band of constant relative width (e.g. f*2^(+/-1/(2n))), compensating the linear-frequency bin spacing on a log axis.

### Gaps
- Window type defaults (Hann vs Blackman-Harris etc.) for SPAN, Pro-Q and Tonal Balance Control not verified in this session.
- iZotope Tonal Balance Control's target-curve analysis method (band count, smoothing, averaging time) not documented in any source found; docs.izotope.com returned 403.
- Voxengo manual pages were only seen via search snippets (the HTML manual URL returned 404); smoothing details not read first-hand.
