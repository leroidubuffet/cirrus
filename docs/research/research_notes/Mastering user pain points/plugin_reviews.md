# User reviews and complaints about leading mastering plugins (2024 to Dec 2026)

Method note: about 20 web searches and fetches (Dec 2026). Most evidence comes from press reviews' cons sections, vendor release notes, and forum threads (KVR, Gearspace, Logic Pro Help, Avid DUC, Dogs On Acid). Forum posts are single users and anecdotal; several "review" sites (Lord Reverb, MixingGPT, MusicProductionWiki, Dubspot blog, AI Velocity Lab, Audiophiles.co) look SEO or partly auto generated and are flagged as low weight. Quotes below are only those surfaced verbatim by the tools; everything else is paraphrase. Format: claim (source link). Older sources (before 2024) are flagged [OLD].

## 1. Product by product: recurring praise and complaints

### Takeaway
Across tools, the dominant complaints are CPU cost of "intelligent" processing (Ozone Stem EQ and IRC 5, soothe, Elevate, Weiss DS1-MK3, LANDR), AI assistants that over process or flatten (Ozone Master Assistant, smart:EQ 4, LANDR), paid upgrade fatigue (Pro-C 3, smart:EQ, Ozone Advanced at $499), and missing basic controls in simplified tools (LANDR: no HPF/LPF or true peak target; LEVELS: fixed window, few presets). Praise concentrates on transparency (soothe3, Weiss, Stem EQ) and speed to a good starting point.

### Cited Findings

**iZotope Ozone 11 / 12**
- Ozone 12's Stem EQ is widely presented as the standout new feature; MusicTech's headline: "iZotope Ozone 12's AI assistant is cool, but the Stem EQ is the real star" ([MusicTech review](https://musictech.com/reviews/plug-ins/izotope-ozone-12-review/); full text blocked to fetch, headline only).
- CPU spikes reported as the most repeated complaint, "especially with Stem EQ and IRC 5 running together"; another reviewer reports glitches on a travel laptop with Stem EQ ([Lord Reverb, low weight](https://lordreverb.com/plugins/izotope-ozone-12-advanced-review/); [Matthew S first impressions](https://matthewess.com/izotope-ozone-12-advanced-first-impressions-review/); [Sounds of Revolution](https://www.sounds-of-revolution.com/review-izotope-ozone-12/)). Exact attribution of each quote across these three pages was not verified individually.
- Unlimiter described as "not a magic fix", closer to a subtle transient restorer, results vary by source material ([Gear Gods](https://geargods.net/news/izotope-ozone-12-the-gear-gods-review/); [MusicProductionWiki](https://musicproductionwiki.com/articles/izotope-ozone-12-review)).
- Stem EQ cannot diagnose what needs fixing (it can brighten a vocal but not tell you it needed it) ([MixingGPT, vendor of a competing tool, low weight](https://mixinggpt.com/blog/izotope-ozone-12-whats-new-2026)).
- Master Assistant reported to over process orchestral/classical material; framed even by iZotope as a starting point ([Internet Tattoo](https://www.internettattoo.com/blog/izotope-ozone-12-whats-new-in-the-mastering-plugin-update); [Sounds of Revolution](https://www.sounds-of-revolution.com/review-izotope-ozone-12/)).
- Stem Focus adds no new stem types and no "other" category; Advanced tier called expensive; workflow changes "evolutionary, not revolutionary" for veterans ([Lord Reverb, low weight](https://lordreverb.com/plugins/izotope-ozone-12-advanced-review/); [Matthew S](https://matthewess.com/izotope-ozone-12-advanced-first-impressions-review/)).
- Key features (Stem EQ, Unlimiter) are Advanced only, which drives the upgrade price complaint ([search synthesis of the above reviews](https://www.sounds-of-revolution.com/review-izotope-ozone-12/)).

**FabFilter Pro-L 2 / Pro-Q 4 / Pro-C 3 / Pro-MB**
- Pro-L 2: users on KVR disputed its true peak behaviour, reporting inter-sample overs at a 0 dB ceiling and none at -0.5 dB; FabFilter's developer replied they use 8x oversampling and acknowledged "a small issue with true peak detection at 96 kHz and higher sample rates" ([KVR thread](https://www.kvraudio.com/forum/viewtopic.php?p=6951468); [KVR thread 2](https://www.kvraudio.com/forum/viewtopic.php?p=6947159)) [OLD, circa 2018 to 2019].
- Pro-L 2 feature request: a user said limiting multiple stems without exceeding the true peak target was "next to impossible" (FabFilter forum) ([FabFilter forum](https://prod.fabfilter.com/forum/add-comment/3097)) [date unverified].
- Pro-L 2 is described by users as very light on CPU ([Gearspace thread](https://gearspace.com/threads/fabfilter-eat-the-cpu-bad.870796/)) [OLD].
- Pro-Q 4: cons listed as $179 full price, Character modes adding CPU overhead, and spectral dynamics not replacing soothe2/Gullfoss for heavy resonance work ([Stock Music Musician](https://www.stockmusicmusician.com/blog/fab-filter-pro-q-3-review-tips)).
- Pro-C 3: main complaint is $199 price hard to justify for Pro-C 2 owners using one or two styles; upward compression easy to overuse; "bright" saturation mode labelling unclear ([Lord Reverb, low weight](https://lordreverb.com/plugins/fabfilter-pro-c-3-review/); [Pluginerds](https://pluginerds.com/fabfilter-pro-c-3-review/)).
- Pro-C 3 CPU reports conflict: light across many instances ([ANR, Apr 2026](https://audionewsroom.net/2026/04/fabfilter-pro-c-3-review-the-compressor-that-does-it-all.html)) versus impractical beyond about two instances at highest oversampling on an M2 MacBook Pro ([Lord Reverb, low weight](https://lordreverb.com/plugins/fabfilter-pro-c-3-review/)).
- No 2024 to 2026 Pro-MB specific complaints were found.

**oeksound soothe2 / soothe3**
- soothe2 called CPU intensive in large sessions ([Magnetic Magazine, Aug 2024](https://magneticmag.com/2024/08/soothe2-review/)); hungrier than Gullfoss, load driven by band count, speed and oversampling ([KVR thread](https://www.kvraudio.com/forum/viewtopic.php?t=563217&start=30)).
- Latency figures cited: soothe2 about 40 ms, Gullfoss about 20 ms ([Producer School](https://theproducerschool.com/blogs/featured-blogs/soothe2-vs-gullfoss-which-smart-eq-plugin-is-right-for-you)); an older KVR post cites 2048 samples for soothe ([KVR](https://www.kvraudio.com/forum/viewtopic.php?t=563217&start=15)) [OLD].
- soothe3 (2026): praised as most transparent resonance suppressor ([MusicTech](https://musictech.com/reviews/plug-ins/oeksound-soothe3-review/)); cons: expensive for first time buyers (about $249 to $259 depending on source), easy to over process especially in Hard mode, cheaper alternatives (Gullfoss $199, Pro-Q 4 $179, Smooth Operator about $69) ([MusicProductionWiki](https://musicproductionwiki.com/articles/soothe-3-review); [KERN, competitor, low weight](https://kernaudio.io/guides/resonance/smooth-vs-soothe-3)).
- A TV dubbing mixer found Soft mode unpredictable on noisy dialogue and said the low latency mode "doesn't solve the core issue we face in huge post-production templates" ([Production Expert](https://www.production-expert.com/production-expert-1/oeksound-soothe3-review-audio-professionals-put-it-to-the-test)).
- Upgrade from soothe2 was cheap ($55 / €50 / £45) with a free grace period for recent buyers; sources disagree on grace window dates ([MixingGPT](https://mixinggpt.com/blog/soothe-2-vs-soothe-3-upgrade-comparison-2026); [Production Expert](https://www.production-expert.com/production-expert-1/oeksound-soothe3-is-it-worth-upgrading)). Reviewers broadly praised this upgrade pricing.

**Soundtheory Gullfoss**
- Described as mild on CPU, normally a single master bus instance ([KVR](https://www.kvraudio.com/forum/viewtopic.php?t=563217&start=30); [Producer School](https://theproducerschool.com/blogs/featured-blogs/soothe2-vs-gullfoss-which-smart-eq-plugin-is-right-for-you)); Gullfoss Live around 2 ms latency ([Dubspot blog, low weight](https://blog.dubspot.com/plugins/compare/gullfoss-vs-soothe2)). No strong 2024 to 2026 complaint corpus found.

**sonible smart:EQ 4 / smart:limit**
- Group mode dips are static and do not duck with the vocal ([MusicTech](https://musictech.com/reviews/sonible-smarteq-4-review-future-of-ai-mixing/)); no sidechain, no selective resonance suppression ([Sounds of Revolution](https://www.sounds-of-revolution.com/review-sonible-smart-eq4/)).
- Genre profile choice strongly shapes the result on a mix bus ([Audio Plugin Guy](https://www.audiopluginguy.com/review-sonible-smarteq4/)).
- Users felt it "sucked life out of the midrange" and handled DnB drums poorly for lack of genre data ([Dogs On Acid](https://www.dogsonacid.com/threads/anyone-tried-sonible%E2%80%99s-smart-eq-4.824104/)).
- Gearspace users: smart curve hard to read; REAPER state recall bug (confirmed by sonible per the poster); a complaint about poor support; objections to frequent paid major versions instead of patches ([Gearspace p.11](https://gearspace.com/threads/sonible-smart-eq-4-intelligent-equalizer.1419937/page-11); [Gearspace thread](https://gearspace.com/board/product-alerts-older-than-2-months/1419937-sonible-smart-eq-4-intelligent-equalizer.html)).
- No usable 2024 to 2026 user reviews of smart:limit were found.

**Weiss (Softube) DS1-MK3 / MM-1 / DS5**
- DS1-MK3: steep learning curve, high CPU particularly at high sample rates ([Audiophiles.co, low weight](https://audiophiles.co/softube-weiss-ds1-mk3/)); child plugins add more latency and CPU ([SonicScoop](https://sonicscoop.com/new-software-review-weiss-ds1-mk3-mastering-processor-softube/)) [OLD, 2021 era].
- Anecdotal CPU: DS1 about 10% in a heavy Live project vs MM-1 about 4 to 5% ([KVR](https://www.kvraudio.com/forum/viewtopic.php?t=503220)) [OLD].
- MM-1: less manual control; Wide and Loud styles "invite 'louder = better' mistakes" ([Dubspot blog, low weight](https://blog.dubspot.com/plugins/weiss-mm-1)).
- No DS5 user reviews found.

**Newfangled Audio Elevate**
- CPU hog on older machines; reduce bands to lower CPU; "a lot of latency"; crash in REAPER on an older system ([Gearspace](https://gearspace.com/threads/eventide-newfangled-audio-elevate.1180441/page-6); [Audiophiles.co](https://audiophiles.co/newfangled-audio-elevate-mastering-bundle/)).
- Artifacts "very noticeable on acoustic recordings"; clipper too distorted for full mixes; no per band thresholds ([Gearspace](https://gearspace.com/board/mastering-forum/1180441-eventide-newfangled-audio-elevate.html); [Mix](https://www.mixonline.com/technology/review-newfangled-audio-elevate-bundle)) [Mix review OLD].
- LUFS metering not enabled by default; still called "one of the best limiters on the market" ([Adrian Milea](https://adrianmilea.com/newfangled-audio-elevate-review/)).

**LANDR Mastering Plugin**
- MusicRadar cons: "No low- or high-cut filters. No control over target true peak level. Noise when switching mastering style." ([MusicRadar](https://www.musicradar.com/reviews/landr-mastering-plugin-review)).
- No manual; skilled engineers want deeper parameters ([Mix](https://www.mixonline.com/technology/landr-mastering-plug-in-a-mix-real-world-review)).
- User sourced cons: unsuitable for metal, heavy CPU ([Equipboard](https://equipboard.com/items/landr)); Thomann customer rating 3.2/5 on a small sample ([Thomann](https://www.thomannmusic.com/landr_mastering_plugin_pro_reviews.htm)).

**Mastering The Mix (LEVELS and family)**
- Too simple for veterans yet parameter heavy for beginners; only one mixing and one mastering preset; non resizable window; price high for a meter that needs BassRoom for Bass Space ([Plugin Boutique / BPB](https://www.pluginboutique.com/articles/957); [Equipboard](https://equipboard.com/items/mastering-the-mix-levels); [KVR reviews](https://www.kvraudio.com/product/levels-by-mastering-the-mix/reviews)) [mostly OLD].
- Praised as affordable and easy ([Sound On Sound](https://www.soundonsound.com/reviews/mastering-mix-levels)) [OLD].

**Youlean Loudness Meter 2**
- Praised as among the most accurate LUFS meters, readable, frequently updated (v2.5.10 Nov 2024) ([KVR reviews](https://www.kvraudio.com/product/youlean-loudness-meter-by-youlean/reviews); [KVR forum](https://www.kvraudio.com/forum/viewtopic.php?p=7905941)).
- Complaints: does not remember visual state or offer a preset for preferred visuals; AU crash in REAPER on an old version; Mix lists "could use RMS measurements" ([KVR reviews](https://www.kvraudio.com/product/12750/reviews); [Mix](https://www.mixonline.com/?p=135223)) [OLD].

**Waves L-series, UAD, ADPTR Metric AB**
- No 2024 to 2026 L2/L3 specific user criticism found. See licensing section for Waves subscription backlash.
- UAD: Trustpilot TrustScore about 2/5; complaints about installer bloat, UA Connect breaking UAD Console, macOS blocking the UAD extension, and conflicting iLok statements; one user says Spark "doesn't solve latency" ([Trustpilot UA](https://nz.trustpilot.com/review/uaudio.com)). Not specific to Precision Limiter or Precision Maximizer.
- No usable ADPTR Metric AB user reviews were found.

### Inferences
- "Smart" processors are perceived as CPU and latency expensive; a new plugin that is light by default with an optional heavy HQ mode would address a cross brand complaint.
- AI assistants are accepted as starting points but criticised when they flatten character or ignore genre; transparency of what the AI did and easy partial acceptance seem to matter more than full automation.
- Simplified tools (LANDR, LEVELS) lose credibility for missing basic controls (filters, true peak target, resizable UI, presets).

### Gaps
- No verbatim MusicTech, SOS or MusicRadar cons lists for Ozone 12 could be retrieved (403).
- No 2024 to 2026 user corpora found for Pro-MB, smart:limit, Weiss DS5, Waves L-series, UAD mastering plugins, ADPTR Metric AB. Plugin Boutique and Trustpilot per product reviews were not read directly.
- Reddit threads were not surfaced by searches.

## 2. Licensing friction and pricing perceptions

### Takeaway
The biggest 2026 licensing story is Native Instruments' insolvency and the split sale (iZotope to Boris FX; NI, Plugin Alliance and Brainworx to inMusic). Vendors say licences remain active, but commentary frames it as an ecosystem trust problem. Subscription only moves remain toxic (Waves 2023 reversal). Paid major upgrades are the commonest pricing complaint.

### Cited Findings
- NI GmbH entered preliminary insolvency on 27 Jan 2026 ([CDM](https://cdm.link/ni-insolvency/)); the CEO told users "Business continues as usual at Native Instruments, iZotope, Plugin Alliance and Brainworx" ([MusicTech](https://musictech.com/news/industry/native-instruments-ceo-updates-users-business-continues-as-usual-at-native-instruments-izotope-plugin-alliance-and-brainworx/)).
- iZotope left NI and joined Boris FX; Boris FX and iZotope state all iZotope licences and subscriptions remain fully active ([MusicTech](https://musictech.com/news/industry/izotope-joins-boris-fx-exits-native-instruments/)); NI, Plugin Alliance and Brainworx went to inMusic ([Music Manta](https://www.musicmanta.com/news/native-instruments-acquired-inmusic-brands); [Time To House](https://timetohouse.com/en/articles/native-instruments-izotope-boris-fx-breakup)). Sources disagree on transfer dates (1 July vs 2 July 2026; one says inMusic completion after Sept 2026) ([Lukas Wojcik](https://www.lukaswojcik.com/blog/en/music-production/what-happened-to-native-instruments-2026-insolvency-inmusic-brand-split/); [Sean Kim](https://blog.imseankim.com/native-instruments-inmusic-acquisition-kontakt-traktor-izotope-2026/)).
- iZotope plugins reportedly cannot currently be bought via Plugin Alliance ([search synthesis citing Sean Kim blog](https://blog.imseankim.com/native-instruments-inmusic-acquisition-kontakt-traktor-izotope-2026/)).
- Commentary piece frames the episode as "the price of trusting an ecosystem" ([Making A Scene](https://www.makingascene.org/your-studio-has-new-landlords-native-instruments-izotope-and-the-price-of-trusting-an-ecosystem/)).
- Ozone licensing bugs: 12.0.2 fixed "valid activation/license being ignored during the 10-day trial period"; 11.2.0 fixed a crash when Ozone 11 Advanced was activated with a Splice licence ([iZotope release notes](https://www.izotope.com/en/products/release-notes/ozone-advanced-release-notes)).
- Waves announced subscription only (Creative Access) in March 2023, faced a petition of 1,900+ and reversed within days, CTO calling the move "sudden and disruptive" ([Gearnews](https://www.gearnews.com/waves-returns-perpetual-licenses-after-huge-backlash/); [RA](https://ra.co/news/78778); [Sonicstate](https://sonicstate.com/news/2023/03/29/-waves-backtracks/)) [OLD, 2023, but still the reference case].
- Paid upgrade fatigue: sonible users object to frequent paid major versions ([Gearspace](https://gearspace.com/board/product-alerts-older-than-2-months/1419937-sonible-smart-eq-4-intelligent-equalizer.html)); Pro-C 3 $199 hard to justify for Pro-C 2 owners ([Lord Reverb](https://lordreverb.com/plugins/fabfilter-pro-c-3-review/)); Ozone 12 Advanced upgrade value questioned ([Lord Reverb](https://lordreverb.com/plugins/izotope-ozone-12-advanced-review/)). Counter example: soothe3's $55 upgrade and grace period were praised ([Production Expert](https://www.production-expert.com/production-expert-1/oeksound-soothe3-is-it-worth-upgrading)).
- UAD: iLok requirement for free licences complained about, while another reviewer thanks UA for dropping iLok (conflicting) ([Trustpilot](https://nz.trustpilot.com/review/uaudio.com)).

### Inferences
- Perpetual licences, cheap or free upgrade windows, and a clear statement about licence survival if the company is sold would be selling points in a post NI climate.

### Gaps
- No primary data on activation limit complaints for 2024 to 2026 found; no direct user forum evidence of NI insolvency causing failed activations.

## 3. Host compatibility, stability, latency, updates breaking sessions

### Takeaway
Ozone has the best documented stability trail: Logic AU hangs (2024), Pro Tools hangs and GUI slowness (2025 to 2026), Master Assistant crashes. Latency is a recurring complaint for lookahead or "intelligent" tools (Elevate, soothe, Weiss). Little direct evidence was found on offline render differences or latency misreporting.

### Cited Findings
- Logic 11: Ozone 11 dropdowns became unresponsive and Logic flagged an AU as unstable; also reported on Logic 10.8.1 with Ozone 11.1 ([Logic Pro Help](https://www.logicprohelp.com/forums/topic/156114-ozone-11-crashes-sort-of-in-logic-1101/)); separate thread on iZotope plugins failing validation, fixed for one user by granting Full Disk Access ([Logic Pro Help](https://www.logicprohelp.com/forums/topic/150310-izotope-plugins-consistently-crashing-validation/)) [validation thread OLD].
- Ozone 12 in Pro Tools: GUI problem thread; users reported slowness and memory leaks in long sessions, addressed in 12.1.0 ([Avid DUC](https://duc.avid.com/showthread.php?t=432847)).
- Release note fixes 2024 to 2026: crash after running Master Assistant (12.0.2, Sep 2025); slow UI loading and instantiation (12.1.0, Dec 2025); mono to stereo instances not outputting stereo (12.1.0); Pro Tools hang when pasting settings or loading host presets, crash running Master Assistant at 192 kHz, macOS Tahoe text and Logic window resize rendering bugs (12.2.0, 20 Oct 2026); Dynamics module crash on presets/crossover changes (11.2.0) ([iZotope release notes](https://www.izotope.com/en/products/release-notes/ozone-advanced-release-notes)). The release notes have no known issues section.
- Unverified claims that Ozone 12.2.0 crashes Pro Tools 2026.11.1 appear only on a piracy site's comments; excluded as unreliable ([search result](https://soundforgepro.com/ozone-12-not-working/) mentions an unresolved Pro Tools case).
- Older Ozone issue page: Pro Tools crash on Monterey ([iZotope support](https://support.izotope.com/hc/en-us/articles/6658309656593-Pro-Tools-Crash-on-Monterey)) [OLD].
- sonible smart:EQ 4 REAPER state recall bug ([Gearspace](https://gearspace.com/threads/sonible-smart-eq-4-intelligent-equalizer.1419937/page-11)); Elevate crash in REAPER and high latency ([Gearspace](https://gearspace.com/threads/eventide-newfangled-audio-elevate.1180441/page-6)); Youlean old AU crash in REAPER ([KVR](https://www.kvraudio.com/product/12750/reviews)) [OLD].
- Pro-L 2 true peak accuracy issue at 96 kHz and above acknowledged by FabFilter ([KVR](https://www.kvraudio.com/forum/viewtopic.php?p=6951468)) [OLD].
- UAD: macOS blocking UAD extension, reinstall loops, UA Connect vs Console conflicts ([Trustpilot](https://nz.trustpilot.com/review/uaudio.com)).

### Inferences
- High sample rate paths (192 kHz) and AI analysis steps are crash hotspots; a new plugin should test these and host preset/state recall in REAPER, Pro Tools and Logic explicitly.

### Gaps
- No evidence found on offline render vs realtime differences or PDC misreporting for any of the listed tools in 2024 to 2026.
- No Ableton specific Ozone stability reports surfaced.

## 4. Features users explicitly request

### Takeaway
Requests are concrete and modest: reliable true peak across stems and sample rates, HPF/LPF and true peak target in AI masterers, more stem categories, dynamic (not static) AI EQ moves with sidechain, remembered UI state and presets, resizable windows, RMS metering, LUFS on by default.

### Cited Findings
- True peak control safe across multiple stems ([FabFilter forum](https://prod.fabfilter.com/forum/add-comment/3097)); true peak accuracy at high sample rates ([KVR](https://www.kvraudio.com/forum/viewtopic.php?p=6951468)).
- LANDR: low/high cut filters, target true peak control, a manual, deeper parameters ([MusicRadar](https://www.musicradar.com/reviews/landr-mastering-plugin-review); [Mix](https://www.mixonline.com/technology/landr-mastering-plug-in-a-mix-real-world-review)).
- Ozone: an "other" stem category and more stem types ([Lord Reverb](https://lordreverb.com/plugins/izotope-ozone-12-advanced-review/)).
- smart:EQ 4: dynamic ducking in group mode, sidechain, resonance suppression, clearer curve display ([MusicTech](https://musictech.com/reviews/sonible-smarteq-4-review-future-of-ai-mixing/); [Sounds of Revolution](https://www.sounds-of-revolution.com/review-sonible-smart-eq4/); [Gearspace](https://gearspace.com/threads/sonible-smart-eq-4-intelligent-equalizer.1419937/page-11)).
- Elevate: per band thresholds; LUFS metering on by default ([Mix](https://www.mixonline.com/technology/review-newfangled-audio-elevate-bundle); [Adrian Milea](https://adrianmilea.com/newfangled-audio-elevate-review/)).
- Youlean: remember visual state/presets; RMS measurement ([KVR](https://www.kvraudio.com/product/12750/reviews); [Mix](https://www.mixonline.com/?p=135223)).
- LEVELS: more presets, resizable window ([BPB via Plugin Boutique](https://www.pluginboutique.com/articles/957); [Equipboard](https://equipboard.com/items/mastering-the-mix-levels)).
- soothe3 in post: low latency mode that works in huge templates ([Production Expert](https://www.production-expert.com/production-expert-1/oeksound-soothe3-review-audio-professionals-put-it-to-the-test)).

### Inferences
- A plugin combining an explainable assistant, robust true peak (multi stem, all sample rates), basic filters, resizable UI with remembered state and LUFS on by default would address requests across several brands.

### Gaps
- Vendor feature request boards (iZotope, FabFilter wishlist threads, KVR wishlists) were not systematically mined; support responsiveness evidence is thin (one sonible complaint, UAD Trustpilot).
