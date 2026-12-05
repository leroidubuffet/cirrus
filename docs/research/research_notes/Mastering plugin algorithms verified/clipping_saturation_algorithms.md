# DSP algorithms behind clippers, saturation and analog emulation in mastering plugins (verified Dec 2026)

Labels used throughout: **(a) vendor documented**, **(b) academic literature**, **(c) inferred**. Items not confirmed by a source fetched in this session are placed in Gaps, even where they are widely repeated.

## 1. Clippers: waveshapers, aliasing, oversampling and ADAA; what SnapClip, StandardCLIP and KClip disclose

### Takeaway
The ADAA attribution is correct: Parker, Zavalishin and Le Bivic introduced it at DAFx 2016 (Brno), and the standard first order formula is confirmed. NovoNotes markets SnapClip with ADAA plus oversampling, but this comes from the product listing and review copy; no NovoNotes technical document stating the ADAA order was found. StandardCLIP discloses oversampling up to 256x and named clip modes. KClip discloses only oversampling (32x in KClip 3) and hard/soft modes.

### Cited Findings
- (b) "Reducing the Aliasing of Nonlinear Waveshaping Using Continuous-Time Convolution" by Julian D. Parker, Vadim Zavalishin and Efflam Le Bivic, DAFx 2016, Brno. The abstract describes a continuous time approximation of the sampled signal, the nonlinearity applied in that domain, and analytically applied convolution filtering. The method reduces aliasing noticeably, especially combined with low order oversampling, and extends to feedback systems. [DAFx archive](https://dafx.de/paper-archive/details/vem_XXF5qBbfiWOH2RVVAA)
- (b) The authors were at Native Instruments. First order ADAA: y[n] = (F1(x[n]) minus F1(x[n-1])) / (x[n] minus x[n-1]), where F1 is the antiderivative of the nonlinearity f. When |x[n] minus x[n-1]| is at or below a tolerance, the ill conditioned case falls back to f((x[n]+x[n-1])/2). [Chowdhury, CCRMA ADAA notebook](https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html)
- (b) The theory was developed further in an IEEE paper by Bilbao, Esqueda, Parker and Välimäki. The CCRMA page links an IEEE SPL PDF; an Edinburgh repository copy also exists. [CCRMA notebook](https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html); [Edinburgh Pure PDF](https://www.pure.ed.ac.uk/ws/files/26997332/07499828.pdf)
- (b) Later work reports that ADAA and oversampling work best together. [Vicanek, "Antialiased distortion"](https://www.vicanek.de/articles/AADistortion.pdf)
- (b) ADAA needs an analytic antiderivative for each new nonlinearity. The initial piecewise linear interpolation step is a rough approximation, so the 2025 paper proposes numerical approximation of the antiderivative. [DAFx25 paper 30](https://dafx25.dii.univpm.it/wp-content/uploads/2025/09/DAFx25_paper_30.pdf)
- (b) There is newer ADAA work: combined derivative/antiderivative antialiasing, and antialiasing of neural distortion models through fine tuning. [DAFx archive](https://dafx.de/paper-archive/details/ipdAiRl7vCBKH-p3HY6_IQ); [arXiv 2505.11375](https://arxiv.org/html/2505.11375v1)
- (a, via listing) KVR's product listing describes SnapClip's anti-aliasing as "powered by ADAA (Antiderivative Anti-Aliasing)". [KVR SnapClip](https://www.kvraudio.com/product/snapclip-by-novonotes)
- (third party) A Dubspot review lists SnapClip Pro with up to 64x oversampling plus ADAA, and says Inflate runs through the same oversampling and ADAA path. [Dubspot SnapClip Pro 2026](https://blog.dubspot.com/novonotes-snapclip-pro-2026); [Dubspot plugin page](https://blog.dubspot.com/plugins/novonotes-snapclip-pro)
- (third party, superseded) For the original free SnapClip, a 2023/24 promotion said "up to 256x oversampling" was a planned feature. This conflicts with the 64x figure for Pro. [Rekkerd](https://rekkerd.org/free-snapclip-visual-clipper-plugin-by-novonotes-limited-time/)
- (a) The StandardCLIP manual says it reduces aliasing by oversampling, up to a factor of 256. [StandardCLIP manual](https://siraudiotools.com/StandardCLIP_manual.php)
- (a) StandardCLIP v1.1 (Oct 2015) added clip modes. "Soft Clip Classic" is the default and the original algorithm. Reviews describe one hard clip mode and two soft clip styles, Classic and Pro. In Pro Tools, AudioSuite rendering uses the online oversampling factor. [KVR news v1.1](https://www.kvraudio.com/news/sir-audio-tools-updates-standardclip-to-v1-1-31328); [Production Expert](https://www.pro-tools-expert.com/production-expert-1/six-of-our-favourite-clipper-plugins-2023)
- (a, via listing) KClip 3 offers 32x oversampling and is described as a transparent, adjustable hard/soft clipper for mastering. No anti-aliasing method beyond oversampling is disclosed. [KVR KClip](https://www.kvraudio.com/product/kclip-by-kazrog); [MusicTech KClip 3](https://musictech.com/products/kazrog-kclip-3-plugin/)
- (practitioner) Oversampling a clipper suppresses only the aliasing that the clipper itself generates, not aliasing already in the input. [Gearspace thread](https://gearspace.com/threads/last-plugin-on-master-bus-aliasing-cure.1422479/)

### Inferences
- (c) Hard clip (sign(x)·min(|x|,1)) and soft clip curves such as tanh, arctan and the cubic x minus x³/3 all have closed form first antiderivatives (for example, the antiderivative of tanh is ln cosh), which explains why they are the textbook ADAA targets. This is standard math, but this session fetched no dedicated source for the list of curves.
- (c) SnapClip combining ADAA with oversampling matches the paper's own recommendation that ADAA is most effective with low order oversampling.
- (c) Vendors usually do not disclose their oversampling filter design (halfband IIR or FIR polyphase, minimum or linear phase). None of the clipper sources fetched specify it.

### Gaps
- No NovoNotes primary technical page or manual stating the ADAA order (first or second) or the oversampling filter type was retrieved. The "uses ADAA" claim rests on the KVR listing and reviews, which are probably vendor supplied text.
- The exact title and year of Bilbao, Esqueda, Parker and Välimäki were not confirmed from the fetched page text. From memory, it is "Antiderivative Antialiasing for Memoryless Nonlinearities," IEEE Signal Processing Letters, 24(7), 2017. This is unverified in this session.
- StandardCLIP and KClip: the waveshaper equations and the oversampling filter types (halfband/polyphase, phase response) are not disclosed in the sources found.
- No source was found in which other clippers (for example, Newfangled Saturate, FabFilter Saturn's clipper, Venn ClipVenn) disclose ADAA use. This was not searched exhaustively.

## 2. Tape emulation: Jiles-Atherton hysteresis, solvers, loss effects and wow/flutter (CHOW Tape)

### Takeaway
The claim is confirmed, with corrections. CHOW Tape models hysteresis with Jiles-Atherton, but the plugin offers several solvers (RK2, RK4, NR4, NR8, a State Transition Network and a legacy V1), not only RK4. The documented loss effects are spacing, thickness and gap. The manual does not describe NAB/CCIR curves: its pre/post emphasis is a generic, user adjustable complementary filter pair. "Head bump" does not appear in the manual.

### Cited Findings
- (b) Jatin Chowdhury, "Real-Time Physical Modelling for Analog Tape Machines," DAFx 2019. It derives a tape machine model from physical principles and implements a Sony TC-260 in real time. [DAFx archive](https://dafx.de/paper-archive/details/Z5Ow_E5YHVxvndTAyeEuzA); [GitHub AnalogTapeModel](https://github.com/jatinchowdhury18/AnalogTapeModel)
- (a) The ChowTape manual says hysteresis uses the Jiles-Atherton model (Jiles and Atherton 1984, "Theory of ferromagnetic hysteresis," J. Appl. Phys.). The "Hysteresis Mode" control selects the real time solver: 2nd order Runge-Kutta (RK2), 4th order Runge-Kutta (RK4), 4 iteration Newton-Raphson (NR4), 8 iteration Newton-Raphson (NR8), State Transition Network (STN) and V1. RK solvers are cheaper and less accurate than NR. STN is a cheaper approximation of NR8, with a reference to Parker et al. (2019), "Modelling of Nonlinear State-Space Systems using a Deep Neural Network," DAFx 2019. [ChowTape manual PDF](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)
- (a) The manual exposes Drive, Saturation and Bias. Lower bias widens the hysteresis loop, which produces the "deadzone" effect of underbiased tape. [ChowTape manual](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)
- (a) The "Tone" section is a pre-emphasis filter before hysteresis and an exactly inverse post-emphasis filter after it ("similar to RIAA filters"), with Bass, Treble and Frequency controls. [ChowTape manual](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)
- (a) The playhead loss effects are Spacing (cm), Thickness (cm), Gap (mm) and Azimuth, all dependent on tape speed (continuous, quantizable to 3.75, 7.5, 15 and 30 ips). [ChowTape manual](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)
- (a) The flutter characteristic was captured from a Sony TC-260. Wow has Depth, Rate, Variance and Drift controls. The plugin also has degradation, chew, compression and oversampling controls. [ChowTape manual](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)

### Inferences
- (c) The solver menu shows that "solved numerically (RK4)" is just one option. A more accurate wording is "numerically integrated with RK2/RK4 or solved implicitly with Newton-Raphson, user selectable."
- (c) Gap, spacing and thickness losses follow the classic magnetic recording loss formulas (for example, spacing loss of about 54.6·d/λ dB). The manual names the effects but does not give the equations.

### Gaps
- The DAFx 2019 paper text was not retrieved, so the solver used in the paper itself is unconfirmed (my recollection is RK4 in the original paper, unverified).
- Head bump: neither the manual nor the fetched sources confirm it in CHOW Tape. It may exist in the source code (loss filter), but this was not checked.
- NAB/CCIR(IEC) standard equalization curves: no source shows CHOW Tape implements them. Which commercial tape plugins disclose NAB/CCIR curves (UA Ampex ATR-102, Studer A800, etc.) was not researched in this session.

## 3. Circuit modeling (WDF, nodal DK, Newton-Raphson, LUTs) and disclosures by UA, Brainworx (TMT) and Kiive

### Takeaway
The academic attributions in the claim match standard literature, but this session did not fetch primary copies of Fettweis 1986, Werner 2016, Yeh or Holters and Zölzer. They are listed as unverified. Among vendors, UA discloses an approach that mixes circuit modeling with output matched "black box" tuning depending on the product. No primary technical disclosure was found for Brainworx TMT or Kiive.

### Cited Findings
- (a) UA's Dave Berners calls circuit ("whitebox") modeling the most accurate known digital approach. UA engineers say that for some products, particularly channel strips, they rely more on algorithms tuned to match the output, and they use component modeling more as the gear gets more complicated. [Mix, "Audio Gear Modeling Demystified Part 1"](https://www.mixonline.com/business/audio-gear-modeling-demystified-part-1); [Sound On Sound, "Plug-in Modelling: How Industry Experts Do It"](https://www.soundonsound.com/techniques/plug-in-modelling-how-industry-experts-do-it)
- (a) UA Unison is a hybrid, not a DSP algorithm alone: the plugin changes the Apollo preamp's analog input impedance and gain staging in real time, so the source sees impedance that matches the target hardware. [UA press release](https://www.uaudio.com/blogs/press/unison)
- (third party) Pulsar Audio states that some developers, Pulsar included for "Massive," use SPICE-like circuit solvers and wave digital filters. [Pulsar Audio blog](https://pulsar.audio/?p=860249)
- (third party) Kiive Audio is described only as making "analog modeled plugins". No modeling technique is named. [Equipboard](https://equipboard.com/brands/kiive-audio); [Plugin Alliance Kiive](https://www.plugin-alliance.com/collections/kiive-audio)
- (b, open source example) Chowdhury's KlonCentaur repo is a public implementation of circuit level modeling of a pedal (WDF and other methods). [GitHub KlonCentaur](https://github.com/jatinchowdhury18/KlonCentaur)

### Inferences
- (c) A typical industry pipeline is WDF or nodal DK (state space) for the linear and reactive network, with Newton-Raphson (often a few iterations, warm started) or precomputed lookup tables for the nonlinearity. Vendors rarely confirm which they use. Only Pulsar's statement was found in this session.
- (c) Brainworx TMT is widely described in marketing as modeling component tolerance variation per channel. The search returned only generic tolerance analysis pages, so the specific mechanism (for example, per channel randomized component values inside a circuit model) is not confirmed.

### Gaps
- Not fetched or verified in this session: Fettweis, "Wave Digital Filters: Theory and Practice," Proc. IEEE 74(2), 1986; Kurt J. Werner, Stanford PhD thesis (2016) on WDF with R-type adaptors; Yeh, Abel and Smith, nodal DK method (IEEE TASLP 2010) and Yeh's Stanford thesis (2009); Holters and Zölzer, DAFx 2011, nodal DK with variable parts. These are recalled citations and should be checked before publication.
- Brainworx/Plugin Alliance TMT: no primary page was retrieved. The search engine returned irrelevant results.
- Kiive Audio: no public disclosure of method (WDF, SPICE, black box) was found.
- UA's specific use of WDF, DK or LUTs for any given plugin is not publicly documented in the sources found.

## 4. Dynamic convolution (Sintefex/Kemp) and Acustica Audio VVKT

### Takeaway
The Sintefex patents are confirmed by number from a trade press announcement: US 7,039,194 (Dynamic Convolution) and US 7,095,860 (digital simulation of dynamics processors), inventor Michael (Mike) Kemp, licensed to Focusrite for Liquid Mix and Liquid Channel. Acustica describes VVKT as a Volterra kernel generalization that replaces convolution, with kernels stored in tree data structures and "up to nine harmonics" reproduced. It does not explain "vectorial" and cites no patent.

### Cited Findings
- (a/press) Sintefex Audio and inventor Mike Kemp were granted US 7,039,194 (Dynamic Convolution process) and US 7,095,860 (method of digitally simulating dynamics processors by storing parameters of an analogue system). The technology is used in the FX8000 Replicator and licensed to Focusrite Liquid Mix and Liquid Channel. [LSi Online news](https://old.lsionline.com/news/sintefex-granted-us-patents-in-audio-processing--w64yw0)
- (b) Kemp, "Analysis and Simulation of Non-Linear Audio Processes Using Finite Impulse Responses Derived at Multiple Impulse Amplitudes," AES 106th Convention, 1999 (paper commonly called "Dynamic Convolution"). Impulse responses recorded at multiple amplitudes are applied by dynamic convolution, and the method can simulate valve amplification and analog recording. [Scribd copy, "Dyna Conv"](https://es.scribd.com/document/65951204/Dyna-Conv)
- (b) A3Lab (Università Politecnica delle Marche) presented an efficient DSP implementation of dynamic convolution using principal component analysis. [SlideShare](https://fr.slideshare.net/a3labdsp/an-efficient-dsp-implementation-of-a-dynamic-convolution-using-principal-component-analysis-presentation)
- (a) Acustica's tech page: "Vectorial Volterra Kernels Technology (V.V.K.T.)." The Volterra theorem is applied as a "complete rethinking, replacement, and generalized substitution of the convolution algorithm." "Volterra kernels are stored in tree data structures capable of managing up to 100,000 elements in real-time." The approach is said to allow "accurate sampling, processing, and reproduction of up to nine harmonics." The engine is named "Acqua Engine," hardware is sampled at all input gain stages, and no patents are mentioned. [Acustica VVKT page](https://tech.acustica-audio.com/vvkt-technology/); [Acustica tech home](https://tech.acustica-audio.com)
- (third party) An AES section meeting covered "Volterra kernel based sampling and the future of convolution audio software." [AES section report](https://aes.org/sections/reports/?ID=1715)
- (third party) The 100,000 element figure comes from old Nebula docs that reference a Pentium IV 3 GHz. VVKT plugins are noted for high CPU use. [Nebula 3 User's Guide (Scribd)](https://es.scribd.com/document/205107994/Nebula3-Users-Guide); [MusicRadar Nebula 3 review](https://www.musicradar.com/reviews/tech/acustica-audio-nebula-3-23022)

### Inferences
- (c) "Up to nine harmonics" implies sampled kernels up to roughly ninth order, most likely in a diagonal or simplified Volterra form (separate kernels per harmonic order, often obtained with exponential sine sweep methods). Acustica does not state this.
- (c) The "Core" engine name in the claim corresponds to Acustica's current engine branding. The fetched VVKT page uses "Acqua Engine," and a "Hyper" engine upgrade (2022, then v2) is also mentioned.

### Gaps
- Full patent texts, claims, and legal or expiry status for US 7,039,194 and 7,095,860 were not retrieved from Google Patents (both filed around 2000 to 2002 and very likely expired by 2026; unverified).
- No Acustica patent was found. The meaning of "vectorial" is undisclosed.
- The Acustica "Core" engine version naming as of Dec 2026 was not confirmed.

## 5. Neural modeling: LSTM/GRU, WaveNet/TCN, NAM A1/A2, grey box, and Baby Audio TAIP

### Takeaway
The black box literature by Wright, Damskägg, Juvela and Välimäki (2019 to 2020) is confirmed. Note that Lauri Juvela is a coauthor of the 2020 Applied Sciences paper and the claim omits him. NAM A2 is real: released June 2, 2026 by TONE3000 (Steve Atkinson's NAM) in Full and Lite variants, open source and "slimmable," but the fetched launch page does not disclose layer level internals. Baby Audio describes TAIP as a neural network trained on dry and tape recorded pairs of a 1970s European machine. No DDSP or grey box claim was found.

### Cited Findings
- (b) Wright, Damskägg, Juvela and Välimäki, "Real-Time Guitar Amplifier Emulation with Deep Learning," Applied Sciences 10(3):766, 21 Jan 2020, DOI 10.3390/app10030766 (Aalto University and Neural DSP). It compares a feedforward WaveNet-style model with a recurrent model. About 3 minutes of training audio suffices, the best models were rated "excellent," and the models run in real time. [MDPI](https://www.mdpi.com/2076-3417/10/3/766/xml); [Aalto research portal](https://research.aalto.fi/en/publications/real-time-guitar-amplifier-emulation-with-deep-learning/)
- (b) That paper cites Zhang et al.'s earlier multi layer LSTM amp model and the authors' own earlier single layer RNN with real time C++. [MDPI](https://www.mdpi.com/2076-3417/10/3/766/xml)
- (b) End to end controllable amp modeling (2024). [arXiv 2403.08559](https://arxiv.org/pdf/2403.08559)
- (b) Parker et al. (DAFx 2019) model nonlinear state space systems with a DNN, which is the basis of CHOW Tape's STN solver and an example of grey box or hybrid modeling. [ChowTape manual references](https://ccrma.stanford.edu/~jatin/chowdsp/Products/ChowTapeManual.pdf)
- (a) NAM A2 was released June 2, 2026. Its architecture was "rebuilt from the ground up." A2-Full uses 30 to 40% less CPU than A1. A2-Lite runs at 50% CPU on a 600 MHz ARM Cortex-M7. A1-Standard and A1-Nano are named as predecessors. [TONE3000 A2 intro](https://www.tone3000.com/blog/introducing-neural-amp-modeler-nam-architecture-2-a2)
- (a) A2 is described as "slimmable": one capture can scale its compute on the fly. It is fully open source, A1 captures still load, and old plugins and firmware cannot load A2. [TONE3000 A2 slimmable](https://www.tone3000.com/blog/a2-next-generation-neural-amp-modeler); [Guitar World](https://www.guitarworld.com/gear/amp-modeler-pedals/tone3000-nam-architecture-2); [TONE3000 guide](https://tone3000.com/guides/nam-a2-the-complete-guide)
- (a) Vendor listening tests compare A2 with Neural DSP, ToneX and Line 6 Proxy. There is no independent verification. [TONE3000 listening test](https://www.tone3000.com/blog/nam-a2-listening-test)
- (a) The NAM GitHub README describes itself only as "Neural network emulator for guitar amplifiers" and says it handles training and exporting .nam files. Architectures are not listed on the landing page. [GitHub NAM](https://github.com/sdatkinson/neural-amp-modeler)
- (a/press) Baby Audio TAIP uses a neural network instead of traditional DSP, trained on pairs of dry and tape recorded audio. It is described as an emulation of a 1971 European tape machine ("early 70s" in the App Store listing). [MusicTech review](https://www.musictech.com/reviews/plug-ins/baby-audio-taip-review/); [Avid marketplace](https://www.avid.com/plugins/baby-audio-taip); [App Store](https://apps.apple.com/us/app/taip-baby-audio/id6446287957); [MusicRadar](https://www.musicradar.com/news/baby-audio-taip-ai-plugin)

### Inferences
- (c) NAM A1-Standard is commonly known to be a WaveNet-style dilated convolution model (a TCN family architecture), and NAM also supports LSTM. This is not confirmed from the pages fetched here.
- (c) "Slimmable" suggests a slimmable network design (width scalable at inference), which lets one A2 model run at Full or Lite cost.
- (c) TAIP pairs a neural model with conventional DSP elements (wow/flutter, noise, EQ). Marketing implies this, but the split was not verified.

### Gaps
- A2 internals (layer types, channels, receptive field, sample rate, latency) were not found in the fetched TONE3000 pages. The architecture code in the NAM repos was not inspected.
- Wright, Damskägg and Välimäki's 2019 papers (DAFx 2019 "Real-time black-box modelling with recurrent neural networks"; SMC 2019 WaveNet distortion paper) and the GRU vs LSTM comparisons were not fetched in this session.
- DDSP grey box work (for example, Engel et al. 2020 DDSP; differentiable WDF/state space hybrids) was not researched in this session.
- Baby Audio's own TAIP page returned 404 (babyaud.io/taip). The neural architecture (RNN, TCN, etc.) is undisclosed in the sources found.
