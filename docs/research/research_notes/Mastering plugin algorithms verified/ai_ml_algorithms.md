# AI/ML and assistive algorithms in mastering modules (verified as of Dec 2026)

Labels used throughout: **(a)** vendor documented, **(b)** academic literature or open-source code, **(c)** inferred by the researcher.

## 1. Assistants (Ozone Master Assistant, sonible smart:EQ/smart:limit, FASTER MASTER, LANDR): what is disclosed?

### Takeaway
The claim "feature extraction, then comparison with genre target curves learned from corpora, then parameters set by rules or regression" is **confirmed for iZotope** by its own manuals (genre classifier blending 10 genre target curves; rule-like settings from crest factor, input level and loudness target). sonible discloses only a marketing-level description (spectral-region energy analysis against a chosen target profile). LANDR discloses only that a "patented AI engine" exists and that it uses genre/style analysis; no patent number or method was found. Mastering The Mix FASTER MASTER and sonible smart:limit were not documented in sources found.

### Cited Findings
- (a) iZotope: Master Assistant analysis started from "grouping a large variety of audio files into ten classes of musical genre"; it "analyzes your track to determine how similar it is to the different genre curves", "each genre curve is assigned a percentage of similarity" and "the percentages are used to create a unique target curve for your track." (Source: [Ozone 9 Help, Master Assistant](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/master-assistant/index.html))
- (a) iZotope Ozone 8 docs (per search snippet) state a "neural net classifier" maps incoming audio "to a unique target curve that represents a mixture of the 10 genre classes", e.g. "60% of the Pop target, 30% of the Rock target and 10% of the Country target", and that Master Assistant "will add up to 6 Peak Bell filters in Bands 2-7 in order to match the target curve." (Source: [Ozone 8 Help, Master Assistant](https://downloads.izotope.com/docs/ozone8/master-assistant/index.html)). Note: the Ozone 9 page I fetched did not repeat the phrase "neural net".
- (a) Parameter setting is largely rule based from extracted features: Dynamics "Sets Threshold values by learning the average input level"; crest factor decides whether Dynamics is enabled ("full crest factor range used by Master Assistant is -1 to 14", "ideal crest factor range is 3 to 10"); Maximizer "Sets Ceiling and Threshold based on the target loudness value and destination settings"; Dynamic EQ learns thresholds from band input levels. Requires at least 30 s of playback of the loudest section. (Source: [Ozone 9 Help, Master Assistant](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/master-assistant/index.html))
- (a) Loudness targets (Ozone 9): -14 LUFS (Low), -12 (Medium), -11 (High); Reference mode takes both target loudness and target EQ curve from the reference track; Destination sets ceiling (-1.0 dB streaming, -0.3 dB CD). (Source: [Ozone 9 Help, Master Assistant](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/master-assistant/index.html))
- (a) Ozone 12: Master Assistant described only as "AI-powered" "creative co-pilot"; Custom flow lets users pick "from dozens of genre targets, toggling specific modules, and setting loudness levels"; Stabilizer gained "25 new genre targets"; Bass Control is "an AI-powered tool that lets you easily balance low-end energy." No algorithmic detail. (Source: [iZotope blog, Why upgrade to Ozone 12](https://www.izotope.com/community/blog/ozone-12))
- (a) sonible: smart:EQ 4's "smart:filter" "automatically balances the signal based on a target Profile you choose"; older smart:EQ material says it "analyzes and compares the energies in different spectral regions of the incoming audio signals and then learns from the temporal and spectral patterns." (Sources: [sonible smart:EQ 4](https://www.sonible.com/?p=485991); [sonible smart:EQ 3 spectral balance](https://www.sonible.com/?p=162301))
- (b) Related academic work (not sonible's): DAFx 2024 paper uses a CNN instrument classifier to select "a spectral target from a bank of instrument-specific spectral distributions" aggregated over produced audio, then fits a parametric EQ. (Source: [DAFx24 paper 27](https://dafx.de/paper-archive/2024/papers/DAFx24_paper_27.pdf); [arXiv 2407.16691](https://arxiv.org/html/2407.16691v1)). A DAFx 2020 paper on neural parametric EQ matching is also relevant background. (Source: [DAFx2020 paper 7](https://dafx2020.mdw.ac.at/Proceedings/papers/DAFx2020_paper_7.pdf))
- (a) LANDR: plugin is "based on a patented AI engine" with "over a decade of R&D". (Source: [MusicRadar, LANDR Mastering Plugin](https://www.musicradar.com/news/landr-mastering-plugin)). MixGenius described using "big data and machine learning" and being "self-learning from the data we gather by users". (Source: [MusicRadar, MixGenius discusses LANDR](https://www.musicradar.com/news/tech/mixgenius-discusses-the-landr-automated-online-mastering-service-603304)). Engine "analyzes uploaded tracks and creates a mastering chain catered to the style and genre"; processing blocks reported as multiband compression, stereo correction, EQ, limiting, delay correction and exciter. (Source: [Wikipedia, LANDR](https://en.wikipedia.org/wiki/LANDR)). Technology originated from Queen Mary University of London research; QMUL cites 9.5M+ tracks mastered. (Sources: [Vice interview](https://www.vice.com/en/article/landr-technology-interview/); [QMUL impact page](https://www.qmul.ac.uk/eecs/research/research-impact/disrupting-the-music-industry-with-ai-algorithms/index.html))

### Inferences
- (c) The iZotope pipeline is a hybrid: an ML genre classifier producing mixture weights, then deterministic EQ fitting (up to 6 bells toward the blended curve) and rule-based dynamics/limiter settings. "Regression" for parameters is not documented by iZotope; "rules plus curve fitting" is the accurate description.
- (c) Features explicitly documented: long-term spectrum (vs. target curve), crest factor, average/band input level, integrated loudness. Stereo-width features are not documented for Master Assistant in the pages read (Imager is set separately in some versions).
- (c) The QMUL origin of LANDR is consistent with the Reiss group's intelligent mixing/mastering work, but the actual production method is undisclosed.

### Gaps
- No iZotope patent or AES paper describing Master Assistant was found (search returned only help docs).
- No LANDR/MixGenius patent number or claims found; Google Patents not surfaced by search.
- No sonible technical paper on smart:EQ "spectral balancing" or smart:limit found; their method beyond marketing text is unknown.
- Mastering The Mix FASTER MASTER: not researched successfully; no technical disclosure found.

## 2. Reference matching: Matchering and Ozone Match EQ

### Takeaway
The claim (average spectrum difference in mid and side, smoothed, applied as EQ, RMS match, limiter) is **confirmed in detail** by the Matchering source code: RMS match on M/S, per-channel (mid and side) average magnitude ratio from loudest segments, LOWESS smoothing on a log-frequency grid, linear-phase-style FIR via IRFFT plus Hann window, iterative RMS correction, then the Hyrax brickwall limiter. Ozone Match EQ is documented as capture/apply spectral matching with Smoothing and Amount and L/R or M/S modes, without algorithmic detail.

### Cited Findings
- (b) Matchering README: output has "the same RMS, FR, peak amplitude and stereo width as the REFERENCE track"; uses its own open source "Hyrax brickwall limiter". (Source: [sergree/matchering README](https://github.com/sergree/matchering))
- (b) Pipeline order in `stages.py`: (1) `__match_levels`: normalize reference, analyze levels into mid/side and "loudest pieces", compute RMS coefficient and amplify target; (2) `__match_frequencies`: `get_fir(..., "mid")` and `get_fir(..., "side")`, then `convolve`; (3) `__correct_levels`: loop `rms_correction_steps` times, clip, re-measure RMS, re-match; (4) `__finalize`: `limit(...)` then apply final amplitude coefficient. (Source: [matchering/stages.py](https://raw.githubusercontent.com/sergree/matchering/master/matchering/stages.py))
- (b) `get_fir`: STFT with boxcar window, `nperseg=fft_size`, `noverlap=0`; magnitude averaged over channels and frames (`np.abs(specs).mean((0, 2))`); target floored at `min_value`; `matching_fft = reference_average_fft / target_average_fft`; ratio interpolated to a log grid, smoothed with `smooth_lowess(lowess_frac, lowess_it, lowess_delta)`, interpolated back; DC bin zeroed; `fir = np.fft.irfft(...)`, then `ifftshift(fir) * hann(len(fir))`; applied with `signal.fftconvolve(..., "same")` to mid and side, then converted back to L/R. (Source: [match_frequencies.py](https://raw.githubusercontent.com/sergree/matchering/master/matchering/stage_helpers/match_frequencies.py))
- (b) Defaults: internal_sample_rate 44100, fft_size 4096, lin_log_oversampling 4, lowess_frac 0.0375, lowess_it 0, lowess_delta 0.001, rms_correction_steps 4, max_piece_size 15 s, max_length 900 s, threshold (2^15 minus 61)/2^15 (about 0.998); limiter attack 1, hold 1, release 3000 (ms units assumed), with filter coefficients/orders specified. (Source: [matchering/defaults.py](https://raw.githubusercontent.com/sergree/matchering/master/matchering/defaults.py))
- (a) Ozone Match EQ: capture a reference snapshot, then apply; "Smoothing determines the amount of precision to apply to the matched curve"; "Amount determines the amount of processing"; iZotope recommends Amount under 50% to "capture the overall tonal shape of the Reference as opposed to an exact match"; supports Mid/Side and Left/Right modes. (Sources: [Ozone 9 Help, Match EQ](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/match-eq/index.html); [iZotope, How to use Match EQ in Ozone 9](https://www.izotope.com/en/learn/how-to-use-match-eq-in-ozone-9.html); [Ozone 9 General Controls](https://s3.amazonaws.com/izotopedownloads/docs/ozone9/en/general-controls/index.html))
- (a) Ozone 8 docs: 100% amount with 0% smoothing "might be technically the closest match, but probably isn't the most effective combination." (Source: [Ozone 8 Equalizer help](https://downloads.izotope.com/docs/ozone8/equalizer/index.html))

### Inferences
- (c) Correction to the claim: Matchering's order is RMS match, then EQ (FIR), then iterative RMS correction with clipping, then limiter; "RMS match then limiter" is right but RMS matching also happens before EQ. Analysis uses only the loudest segments, not the whole-track average.
- (c) Matchering's FIR (symmetric after ifftshift + Hann) is effectively linear phase. Smoothing is LOWESS over a log-frequency axis (roughly constant-Q smoothing), not fractional-octave smoothing.
- (c) Whether Ozone Match EQ uses FIR/linear phase or minimum phase, and its smoothing method, is not stated in pages read.

### Gaps
- Matchering stereo-width matching: README claims it, but the code read shows width matched implicitly via separate mid and side RMS/EQ; no explicit width stage seen.
- Ozone 12 Match EQ overhaul details not retrieved.

## 3. Source separation architectures and vendor disclosures

### Takeaway
Academic lineage is confirmed: spectrogram masking (Spleeter, Open-Unmix) gave way to hybrid time/frequency models (HTDemucs, 9.20 dB SDR on MUSDB with extra data) and then band-split transformers (BS-RoFormer won SDX'23 Music Separation; Mel-RoFormer follow-up). iZotope documents mask-estimating neural networks per source for RX Music Rebalance, but discloses no architecture for Ozone Master Rebalance or Ozone 12 Stem EQ beyond "real-time" and "new neural nets" (for Stem Focus). GPU Audio's Soundcore SDK uses HS-TasNet for real-time separation.

### Cited Findings
- (b) HTDemucs (Rouard, Massa, Défossez, arXiv 2211.08553): with 800 extra songs, outperforms Hybrid Demucs by 0.45 dB; with sparse attention and per-source fine-tuning reaches 9.20 dB SDR on MUSDB, "performs poorly when trained only on MUSDB." (Source: [arXiv 2211.08553](https://arxiv.org/abs/2211.08553))
- (b) BS-RoFormer (arXiv 2309.02612) ranked first in SDX'23 Music Separation track, trained on MUSDB18HQ plus 500 extra songs. (Source: [arXiv 2309.02612](https://arxiv.org/abs/2309.02612v2))
- (b) Mel-RoFormer (arXiv 2310.01809) maps frequency bins to overlapping mel-scale subbands; beats BS-RoFormer on vocals, drums, other but worse on bass; in its MUSDB18HQ-only table, BS-RoFormer (L=6) averages 9.92 dB and Mel-RoFormer (L=6) 9.64 dB. (Source: [arXiv 2310.01809](https://arxiv.org/html/2310.01809v1))
- (b) A 2026 replication paper reports BS-RoFormer chunk SDR 11.99 dB average (vocals 12.72, bass 13.32, drums 12.91, other 9.01) vs BSRNN 8.97; it also argues optimized BSRNN variants outperform newer methods on open MUSDB18-HQ, showing heavy dependence on training details. (Source: [arXiv 2603.09187](https://arxiv.org/html/2603.09187v1))
- (b) SDR does not always align with human perception (listener study). (Source: [arXiv 2507.06917](https://www.arxiv.org/abs/2507.06917))
- (a) RX Music Rebalance: "processes your audio through several neural networks, each trained to identify and isolate a particular musical source"; trained with custom mixes as input and soloed stems as target, network "learns to output a mask"; Sensitivity trades separation sharpness vs. artifacts. (Source: [iZotope, Exploring the technology that makes RX 7 Music Rebalance possible](https://www.izotope.com/en/learn/exploring-the-technology-that-makes-rx-7-music-rebalance-possible.html)). RX 12 retrained the models and added Stem Split. (Source: [iZotope, Stem separation Music Rebalance RX 12](https://www.izotope.com/en/learn/stem-separation-music-rebalance))
- (a) Ozone 12 Stem EQ: EQ "the vocals, drums, bass, and instruments" of a stereo file; Stem Focus "now powered by new neural nets to offer better separation with fewer artifacts." (Source: [iZotope blog, Ozone 12](https://www.izotope.com/community/blog/ozone-12)). Reviews: real time, four stems; "no real-time separation can quite match the fidelity provided by offline processors" such as RX. (Sources: [Sound on Sound review](https://www.soundonsound.com/reviews/izotope-ozone-12-advanced?amp); [MusicTech review](https://musictech.com/reviews/plug-ins-effects/izotope-ozone-12-review/))
- (a) GPU Audio rebranded its pro audio division as Soundcore (Feb 2026); SDK module does real-time separation "based on the HS TasNet (Hybrid Spectrogram Time-domain Audio Separation Network) model", shown at ADC 2025; vendor claims real-time ratio 6.95x vs 0.58x PyTorch GPU and 0.18x CPU (unverified). Offered as SDK for licensing, not a consumer plugin. (Sources: [Synthtopia](https://www.synthtopia.com/content/2026/02/10/gpu-audio-announces-pro-audio-division-soundcore-gpu-powered-real-time-source-separation-solution/); [KVR](https://www.kvraudio.com/news/gpu-audio-real-time-source-separation-is-here-66087); [rekkerd.org](https://rekkerd.org/real-time-source-separation-from-your-gpu/))
- (a) Other real-time products: zplane Peel Stems 2 (VST3/AU/AAX), LALAL.AI DAW plugin. (Sources: [Sound on Sound, Peel Stems 2](https://www.soundonsound.com/news/peel-stems-2-zplane); [LALAL.AI blog](https://www.lalal.ai/blog/lalal-ai-releases-six-stem-vst-plugin-and-local-processing-in-the-desktop-app/))
- (a, secondary) iZotope/Boris FX "Photon" stem separation app reported as GPU-accelerated standalone/ARA with "12 custom-trained models" (reported via Mix Online snippet, not verified on primary page). (Source: [Mix Online](https://www.mixonline.com/?p=163619))

### Inferences
- (c) Spleeter and Open-Unmix as "U-Net masking": Spleeter is a U-Net mask estimator; Open-Unmix is actually a BiLSTM mask estimator, not a U-Net. This correction is from background knowledge; I did not fetch their papers in this session, so treat as needing a citation.
- (c) Ozone's real-time Stem EQ must be causal/low latency, so it is very unlikely to be a large offline RoFormer; architecture is undisclosed.
- (c) "SOTA as of 2026": band-split RoFormer family remains the reference point in published literature and community toolkits, but no verified full-track museval leaderboard number above about 12 dB average was found.

### Gaps
- No iZotope disclosure of Master Rebalance or Stem EQ architecture, stem count beyond 4, latency, or training data.
- No SDX 2025/2026 challenge results found; Papers with Code leaderboard not checked (site status uncertain).
- Spleeter/Open-Unmix primary papers not fetched this session.

## 4. De-limiting (Jeon & Lee; Ozone 12 Unlimiter)

### Takeaway
Confirmed: Jeon & Lee (WASPAA 2023) predict a per-sample gain in [0,1] (sample-wise gain inversion) instead of generating waveform, trained on musdb-XL-train; iZotope's own engineers state Ozone 12 Unlimiter "draws inspiration in particular" from this paper and run it in real time on CPU with low latency. Declipping literature was not researched in this session.

### Cited Findings
- (b) "Music De-limiter Networks via Sample-wise Gain Inversion", Chang-Bin Jeon and Kyogu Lee, WASPAA 2023, arXiv 2308.01187: network estimates sample-wise gain inversion parameters (range 0 to 1) from the limited signal; introduces musdb-XL-train (300k segments made with a commercial limiter on musdb-HQ); reports SI-SDR 24.0 dB reconstructing musdb-HQ from musdb-XL. Code/weights at github.com/jeonchangbin49/De-limiter; dataset distributed as gain parameters for copyright reasons. (Sources: [arXiv 2308.01187](https://arxiv.org/html/2308.01187v2); [GitHub De-limiter](https://github.com/jeonchangbin49/De-limiter))
- (a) iZotope blog interview with Alexey Lukin and Johannes Imort: Unlimiter "draws inspiration in particular from the paper 'Music De-Limiter Networks via Sample-Wise Gain Inversion' by Chang-Bin Jeon and Kyogu Lee"; challenge was running it in real time in a DAW on CPU with low latency. (Source: [iZotope blog, Inside Ozone 12](https://shopify.izotope.com/community/blog/inside-ozone-12), content seen via search snippet; the page was under maintenance when fetched)
- (a) Unlimiter: "Using cutting-edge machine learning, it can bring back lost transients and transparently revive tracks"; user sets threshold or clicks Learn. (Source: [iZotope blog, Ozone 12](https://www.izotope.com/community/blog/ozone-12); [iZotope Unlimiter feature page](https://www.izotope.com/en/products/ozone/features/new-unlimiter)). Analysis window adjustable up to 60 s (reviewer). (Source: [Sound on Sound review](https://www.soundonsound.com/reviews/izotope-ozone-12-advanced?amp))
- (b/press) MusicRadar notes a web de-limiter demo (Hugging Face) predated iZotope's "industry first" claim. (Source: [MusicRadar Ozone 12 Advanced review](https://www.musicradar.com/music-tech/fx/izotope-ozone-12-advanced-review))

### Inferences
- (c) The "Learn threshold" control suggests the product conditions the gain-inversion model on an estimated limiter threshold; not confirmed by iZotope.

### Gaps
- Declipping literature (e.g. sparse/consistent declipping, neural declippers) not covered in this session.
- Unlimiter model architecture, training data, and latency figures are undisclosed.

## 5. Research direction: differentiable DSP, automatic mixing/mastering, 2025 to 2026 papers

### Takeaway
Confirmed: DeepAFx-ST (Steinmetz, Bryan, Reiss, JAES 2022) predicts effect parameters from input plus reference using differentiable effects and self-supervised training; follow-ups move to inference-time optimization (ST-ITO) and, for mastering specifically, ITO-Master (2025), plus Diff-MST for mixing.

### Cited Findings
- (b) Steinmetz, Bryan, Reiss, "Style transfer of audio effects with differentiable signal processing", JAES, 1 Sept 2022, pp. 708-721, arXiv 2207.08759: network analyzes input and style reference, predicts effect parameters; effects integrated as differentiable operators; self-supervised, no paired data; evaluated on LibriTTS speech and MTG-Jamendo music; repo supports neural proxies, SPSA gradient estimation and autodiff DSP. (Sources: [AES e-Library](https://aes2.org/publications/elibrary-page/?id=21883); [arXiv 2207.08759](https://export.arxiv.org/abs/2207.08759); [GitHub DeepAFx-ST](https://www.github.com/adobe-research/DeepAFx-ST))
- (b) ST-ITO: style transfer via inference-time optimization over effect parameters instead of a trained predictor. (Source: [arXiv 2410.21233](https://arxiv.org/pdf/2410.21233))
- (b) DeepAFx (2021, arXiv 2105.04752) embeds third-party effects in networks, including automatic music mastering as an application. (Source: [arXiv 2105.04752](https://arxiv.org/abs/2105.04752v1))
- (b) Diff-MST (2024): differentiable mixing console with transformer controller and production style loss. (Source: [arXiv 2407.08889](https://arxiv.org/html/2407.08889v1))
- (b) Blind estimation of mastering effects with auto-encoder and DDSP/neural approximations (2023). (Source: [arXiv 2310.11781](https://arxiv.org/html/2310.11781v1))
- (b) ITO-Master (arXiv 2506.16889, 2025): white-box model estimates parameters of a differentiable mastering chain from a reference, with inference-time optimization and CLAP embeddings enabling text-prompt steering. (Source: [arXiv 2506.16889](https://arxiv.org/html/2506.16889v3))

### Inferences
- (c) The field's trajectory relevant to mastering plugins: from black-box classifiers plus rules (Master Assistant era) toward interpretable parameter estimation through differentiable or proxy effect chains, with reference or text conditioning.

### Gaps
- Martínez-Ramírez "Automatic multitrack mixing" papers not fetched this session (need citation).
- No exhaustive survey of 2026 neural mastering papers performed; only ITO-Master (2025) confirmed.
