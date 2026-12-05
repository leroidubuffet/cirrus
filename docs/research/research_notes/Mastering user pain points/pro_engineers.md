# Pain points and unmet needs of professional mastering engineers with plugin tools and workflows (2024 to Dec 2026)

Scope note: about 16 search and fetch calls. Gearspace, Reddit, the Tapatalk Pro Recording Workshop thread and the AES paper page returned 403 errors or did not appear in search, so most forum evidence comes from KVR, search snippets of Gearspace and vendor or press pages. Many of the strongest sources (Ian Shepherd posts) predate 2024 and are flagged. "Independent sources" counts are counts of distinct URLs and authors I actually saw, not a measure of prevalence. Quotes are taken from the fetched pages or search snippets. Where I only saw a snippet, it is marked (snippet).

Provisional ranking by recurrence across the sources I found (highest first):
1. True-peak and inter-sample peak uncertainty, plus meter disagreement (6+ sources)
2. Loudness target confusion and client loudness expectations (6+ sources)
3. Codec-induced clipping that true peak does not reliably predict (4 sources)
4. AI mastering: distrust of results, price pressure, "no explanation" (6+ sources, mostly opinion)
5. Oversampling vs. aliasing vs. linear-phase pre-ringing trade-off (5 forum sources, no controlled tests)
6. Session recall broken by plugin updates or ID changes (4 to 5 sources)
7. Dolby Atmos/Apple spatial deliverable confusion, especially binaural rendering (4 sources)
8. Licensing/iLok failures (4+ forum sources, not mastering-specific)
9. Revisions and approval rounds (2 sources, older)

## 1. What pros complain about in current mastering plugins (metering, true peak, oversampling, recall, licensing)

### Takeaway
The most technically consistent complaint is that true-peak readings are estimates that differ between meters and limiters and do not guarantee clean playback after encoding. Close behind is the unresolved trade-off between aliasing and the pre-ringing from linear-phase oversampling filters. Recall breakage after plugin updates and iLok failures are recurring but more general irritations.

### Cited Findings
**True peak and meter inconsistency (6+ sources)**
- A GearSpace poster estimates that different true-peak meters can disagree by about +/- 0.1 dB on the same file. They call this minor at a -1 dBTP target (snippet; one user's estimate) — [Gearspace "-1 TP" thread](https://gearspace.com/threads/1-tp.1075631/)
- Sound On Sound: most true-peak meters use 4x oversampling, with a potential error margin of about 0.6 dB, which is why the ITU suggests a -1 dBTP ceiling (snippet) — [Sound On Sound, "Should I believe my meters"](https://www.soundonsound.com/sound-advice/q-should-believe-my-meters)
- A Gearspace mastering-forum thread reportedly included iZotope's Alexey Lukin explaining why different meters give different true-peak readings and how oversampling affects them. Members said a published video "glossed over" details (snippet, not fetched) — [Gearspace "Peak headroom"](https://gearspace.com/threads/peak-headroom.1235777/)
- KVR thread from April 2024: a user sees downloaded masters reading "+0.6 dB" true peak in Youlean. Posters disagree on whether a true-peak limiter can catch everything. soundmodel: "There's no true peak limiter that acts on all true peaks". plexuss: "It's an estimation and prediction and it's not fool proof." BertKoor: "Limiters are essentially clipping." — [KVR, "Insights on True Peak Exceedance" (Apr 2024)](https://www.kvraudio.com/forum/viewtopic.php?p=8889266)
- Users in an older KVR thread report "True Peak way above 0dB even with limiter applied" (date not confirmed) — [KVR](https://www.kvraudio.com/forum/viewtopic.php?p=8313549)
- Not everyone treats true peak as important. Waves quotes a mastering engineer who calls worrying about true peaks above 0 pointless, and a KVR user says many respected engineers ignore it (snippet) — [Waves, "10 Mastering Myths Busted"](https://www.waves.com/mastering-myths-busted-audio-myth-busting)

**Oversampling, aliasing, linear-phase pre-ringing (5 forum sources, all anecdotal)**
- FabFilter, on its own forum: oversampling filters are linear phase, so "it's either oversampling with the slight pre-ring or it's aliasing." A steep enough non-linear-phase oversampling filter "is not possible" (snippet) — [FabFilter forum](https://prod.fabfilter.com/forum/add-comment/6985)
- A Gearspace user heard and saw "pre echo" on a linear-phase EQ cut that "gets much worse using steeper slopes and is mainly an issue in the low end" (snippet) — [Gearspace, linear-phase pre-ringing examples](https://gearspace.com/threads/linear-phase-pre-ringing-audio-examples.782708/latest)
- Gearspace: aliasing matters for nonlinear processing such as "distortion or limiting" but not for linear EQ. Another user asks whether to avoid oversampling on limiters, and the thread does not settle it (snippet, older thread) — [Gearspace, sample rates and aliasing](https://gearspace.com/threads/sample-rates-and-aliasing.815465/post-8815322)
- A poster in a mastering discussion knows no mastering engineers who regularly use linear-phase EQ (snippet) — [Ableton forum](https://forum.ableton.com/viewtopic.php?p=1805989)
- Skeptics: a DIY Audio poster sees "no compelling evidence" that linear-phase pre-ringing is audible (snippet) — [diyAudio](https://www.diyaudio.com/community/goto/post?id=2693080)

**Recall and update breakage (4 to 5 sources)**
- On Gearspace, "slate vtm and brainworx bx digital v2 are not recalling the right settings on some old mixes" (snippet, undated) — [Gearspace, plugin settings not recalling](https://gearspace.com/threads/plugin-settings-not-recalling.1002267/)
- A vendor support article explains that when an update changes the plugin ID, the "DAW will now see it as a different plugin, so it will not recall settings in previous sessions". It advises documenting settings before updating (snippet) — [Joey Sturgis Tones support](https://joeysturgistones.zendesk.com/hc/en-us/articles/40185225094292-I-have-updated-a-plugin-but-now-in-previous-sessions-in-my-DAW-it-says-the-plugin-is-not-available)
- Soundtoys warns that some version updates can "possibly change the sound of your sessions" (snippet) — [Soundtoys support](https://support.soundtoys.com/article/72-session-recall-from-soundtoys-4-to-5)
- Sonnox documents plugin recall issues in Magix hosts, which include the mastering DAW Sequoia/Samplitude (snippet) — [Sonnox support](https://support.sonnox.com/hc/en-gb/articles/33954590406418-Sonnox-Plugin-Recall-Issues-in-Magix-Hosts-What-You-Need-to-Know)
- Musik Hack ships Master Plan 1.5 as a separate install "so sessions using the previous iteration aren't disrupted". This is a vendor workaround that shows the problem is recognized (snippet) — [Sound On Sound news](https://www.soundonsound.com/news/musik-hack-introduce-master-plan-2)

**Licensing and iLok (4+ sources, general rather than mastering-specific)**
- On Gearspace, a user's defective dongle means "iLok wants me to pay big time $$$" to move licenses. Another user reports iZotope software "no longer able to communicate with my iLok" (snippets, undated) — [Gearspace "iLok too bad"](https://gearspace.com/threads/ilok-too-bad.778213/); [Gearspace "iLok issue"](https://gearspace.com/threads/ilok-issue.1021722/)
- There is a Gearspace thread titled "iLok down again", about outages (content not fetched) — [Gearspace](https://gearspace.com/threads/ilok-down-again.1426809/)
- KVR, late 2025: a user lost old dongles and access to the associated email accounts. Other users report no problems (snippet) — [KVR "Thoughts on iLok?"](https://www.kvraudio.com/forum/viewtopic.php?p=9162067)
- A July 2026 Sound On Sound forum thread is titled "iLok Failure - some lessons to be learnt!" (only the title was seen) — [Sound On Sound forum](https://www.soundonsound.com/file/289228)

### Inferences
- A "glass box" true-peak processor would answer a real complaint by publishing its oversampling factor or reconstruction method, its measured worst-case error, and agreement with a reference reconstruction such as 16x or higher. The disagreement is less about the size of the error and more about not knowing which meter to trust.
- The oversampling debate is framed as a forced choice between aliasing and pre-ring. A tool that measures and displays both (aliasing products and filter impulse response) for the user's actual settings would turn a forum argument into data.
- Recall stability matters: frozen DSP versions with a "legacy algorithm" mode, never changing plugin IDs, and human-readable settings export.

### Gaps
- No primary 2024 to 2026 data on latency or CPU complaints specific to mastering plugins was found within the call budget.
- Could not fetch Gearspace or Reddit pages (403 or no results), so post counts and dates for those threads are unverified.
- No controlled listening tests on pre-ringing audibility in mastering were found.

## 2. Delivery pain: loudness targets, codec clipping, Apple Digital Masters, Atmos, DDP/metadata

### Takeaway
Engineers face a gap between what they can measure (LUFS, dBTP) and what actually happens after platform encoding and normalization. Ian Shepherd's widely cited position is that true peak is only a warning and cannot predict codec clipping. Atmos/Apple deliverables add confusion because Apple renders its own binaural version.

### Cited Findings
- Ian Shepherd (2018, older): "There's no way to know for sure if encoding will cause clipping, or how much". "True Peak doesn't necessarily predict how much clipping will take place". True peak "gives a reasonable indication of when encoder clipping is likely to occur." Some players reduce to fixed bit depth right after decoding, which bakes the clipping in — [Production Advice, Spotify true peak (Sep 2018)](https://productionadvice.co.uk/spotify-upload-true-peak/)
- Spotify: "leaves 1 dB headroom for lossy encodings". It recommends -2 dBTP for masters louder than -14 LUFS, and its limiter engages at -1 dB on sample values (snippet) — [Spotify for Artists, loudness normalization](https://artists.spotify.com/help/article/loudness-normalization)
- Recommended ceilings conflict across sources (-1, -2 and sometimes -3 dBTP), and per-service codecs differ (Ogg Vorbis for Spotify; AAC/Opus for YouTube, per third-party guides) (snippet) — [Sound On Sound, mastering for streaming](https://www.soundonsound.com/techniques/mastering-streaming-services); [Rob Kleiner](https://www.robkleiner.com/resources/mastering-music-for-streaming-platforms)
- Ian Shepherd (2018, older): streaming levels should not be treated as targets, and readers ask "well how loud should we master things, then?!" He recommends measuring loudness penalty per service and comparing versions loudness-matched — [Production Advice, "No LUFS targets" (Jun 2018)](https://productionadvice.co.uk/no-lufs-targets/)
- iZotope: normalization "was never to force, or even encourage" engineers to a level, and platforms can change reference levels later (snippet) — [iZotope, mastering for streaming](https://www.izotope.com/en/learn/mastering-for-streaming-platforms)
- Apple Digital Masters requires auditioning through the current Apple AAC encoder (the ADM Droplet, RoundTripAAC, or Sonnox Pro-Codec), using command-line tools afconvert and afclip for clip checks. The workflow is fragmented across CLI tools and plugins (snippets) — [Apple Digital Masters PDF](https://apple.com/itunes/docs/apple-digital-masters.pdf); [Apple Discussions excerpt](https://discussions.apple.com/thread/250842039); [Sonarworks blog](https://www.sonarworks.com/blog/?p=3573)
- Atmos: Apple requires an ADM BWF plus a 2.0 stereo master. The Dolby playbook targets the loudest album track at -18 LKFS and -1 dBTP. Sources conflict on whether ADM binaural metadata is used on Apple devices. An Apple Developer Forums engineer reports that Apple applies its own spatialization that ignores Dolby binaural settings (anecdotal) — [Apple Developer Forums](https://developer.apple.com/forums/thread/832980); [Dolby delivery playbook](https://dolby.com/siteassets/dolby-institute/dolby-atmos-music-accelerator/dolby-atmos-music-delivery-playbook-1.pdf); [Mix, Apple spatial audio explained](https://www.mixonline.com/recording/how-to-apple-spatial-audio-explained)
- CareerExplorer names Atmos, vinyl and high-profile work as areas where engineers are better protected from automation (snippet, low-authority) — [CareerExplorer](https://www.careerexplorer.com/careers/mastering-engineer/ai-impact/)

### Inferences
- The codec-aware check is the clearest unmet need. Engineers want to know the actual post-encode peak and clipping for each relevant codec (AAC via Apple's encoder, Vorbis, Opus) at the delivered bitrate, rather than a dBTP proxy. Today this means juggling afclip, RoundTripAAC and Pro-Codec style plugins.
- "Loudness penalty" style per-service previews, plus loudness-matched comparison, are established pro habits that a plugin could integrate.

### Gaps
- No 2024 to 2026 primary sources found on DDP/album assembly pain, ISRC/metadata errors, or whether Sonnox Pro-Codec is still sold. These need a separate search.
- No direct engineer quotes from 2024 to 2026 on Opus or AAC clipping were found. The best evidence predates 2024.

## 3. Client communication: loudness expectations, revisions, references, approvals

### Takeaway
Engineers either conform to client loudness demands ("the client is always right") or educate clients using normalization arguments. Revisions are usually a minority of jobs, but open-ended rounds are a known business risk. Evidence from 2024 to 2026 is thin.

### Cited Findings
- An AES page on audio loudness ("Insights from Professionals") quotes an engineer who conforms to client targets because "the client is always right". Another says it's "a lot easier for the mastering engineer to go louder…not so easy to undo" (snippet; the page returned 403, so the date and authors are unverified) — [AES](https://aes2.org/?p=59290)
- Alex Saltz (Reverb interview, date not confirmed): "No need to crush a master with limiting if it's going to come down in level in streaming". Some clients want masters to "hit hard", others leave room for dynamics (snippet) — [Reverb](https://reverb.com/news/interview-mastering-engineer-alex-saltz-on-the-final-stage-of-a-records-production)
- Gearspace "How many revisions": one engineer says revisions occur on about "10-15% of the tracks" and charges after two, because some clients use revisions to cover dissatisfaction with earlier stages. Others disagree (snippet, older) — [Gearspace](https://gearspace.com/threads/how-many-revisions.994445/)
- Sound On Sound has a piece on understanding client feedback (not fetched) — [Sound On Sound](https://www.soundonsound.com/sound-advice/understanding-client-feedback)

### Inferences
- An exportable, loudness-matched comparison against the client's reference, showing what the master will sound like after normalization on each service, is a ready-made client education tool. It addresses "make it as loud as X".

### Gaps
- No 2024 to 2026 primary sources on approval-file workflows (for example watermarked or streaming previews) were found.

## 4. Views on AI mastering and assistants

### Takeaway
Pros mostly see AI mastering as a threat to budget and entry-level work rather than to high-end work. They distrust the sound and want explanation and control. Reviewers do praise the Ozone 12 assistant as a starting point.

### Cited Findings
- On a September 2025 Pro Recording Workshop thread, engineers call AI masters "squashed and harsh… unlistenable", and one expects only high-end studios to survive (snippet; the page returned 403) — [Tapatalk PRW](https://www.tapatalk.com/groups/prorecordingworkshop/viewtopic.php?p=438416)
- KVR (2024): Ozone's AI "doesn't tell you things like your HH is too loud. You need human feedback." (snippet) — [KVR "AI vs Human mastering"](https://www.kvraudio.com/forum/viewtopic.php?p=8991803)
- MusicTech's Ozone 12 review (2025) calls the Master Assistant an "absolute game-changer" for mastering engineers, though the headline says the Stem EQ is "the real star" — [MusicTech](https://musictech.com/reviews/plug-ins-effects/izotope-ozone-12-review/)
- Paul Ashmore calls AI mastering pointless and says it will "never replace the engineer" (snippet, date not confirmed) — [Audio Animals](https://audioanimals.co.uk/news/interviews/paul-ashmore-interview-on-the-future-of-mastering)
- Lipless describes fitting AI mastering into his workflow while making the judgment calls by ear (snippet) — [Native Instruments blog](https://blog.native-instruments.com/lipless/)
- MusicTech feature: LANDR says it does not aim to replace engineers. Schultz speculates that a lot of what we call mastering might diminish (snippet) — [MusicTech](https://www.musictech.net/features/trends/ai-mastering-artists-engineers-music/)
- What Hi-Fi has British engineers on AI, quoted in its headline as "we discount our own emotional and experiential life at our peril" — [What Hi-Fi](https://www.whathifi.com/streaming-entertainment/we-discount-our-own-emotional-and-experiential-life-at-our-peril-british-sound-engineers-on-the-future-of-music-in-an-ai-world)

### Inferences
- For pros, a "transparent assistant" should diagnose and explain (for example "hi-hat band +3 dB vs. reference", "true-peak overs after AAC encode at 1:23") rather than auto-process. The KVR complaint maps directly to this gap.

### Gaps
- No survey data on AI adoption among professional mastering engineers was found.

## 5. Workflow wishes stated publicly

### Takeaway
I found few explicit vendor feature-request threads within the budget. The wishes have to be inferred from workarounds: printing backups for recall, using separate CLI tools for codec checks, using Loudness Penalty previews, and documenting plugin settings before updates.

### Cited Findings
- A recall workaround: print stems or tracks with the plugins "printed" if you plan to recall a session years later (snippet) — [Gearspace](https://gearspace.com/threads/plugin-settings-not-recalling.1002267/)
- A codec workaround: auditioning AAC through the ADM Droplet or RoundTripAAC, plus afclip checks — [Sonarworks](https://www.sonarworks.com/blog/?p=3573)
- A loudness workaround: Loudness Penalty site and preview for per-service, loudness-matched comparison (2018) — [Production Advice](https://productionadvice.co.uk/no-lufs-targets/)
- A true-peak workaround: some engineers use a clipper or a lower ceiling instead of trusting true-peak limiting (Apr 2024) — [KVR](https://www.kvraudio.com/forum/viewtopic.php?p=8889266)

### Inferences
- The inferred wish list: a single plugin that shows post-codec peaks per service, a reference-grade true-peak readout with disclosed method, measured aliasing and pre-ring for the current settings, loudness-matched A/B with references and normalization previews, and stable recall across versions.

### Gaps
- Explicit feature-request threads (on the FabFilter, iZotope or Gearspace product forums) were not reachable. These should be checked manually. Reddit r/mastering content did not surface in searches.
