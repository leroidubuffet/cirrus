# Mastering Workflows, Chain Order and Plugin Industry Trends (as of December 2026)

Research date: 2026-12-05. About 20 search and fetch calls. Most items come from search result summaries of trade press (Sound On Sound, MusicRadar, Mix, KVR, CDM, Gearnews) and vendor press releases. Pre-2025 material is flagged as such.

## 1. Chain order, philosophy, parallel and stem mastering, referencing

### Takeaway
The commonly published default order is still corrective EQ, then compression/dynamics, then saturation/color, then stereo imaging, then limiting, then dither. Working engineers and vendors stress that this order is a starting point and that "less is more". Stem mastering is treated as a premium, partly "mixing" service. Reference matching is now built into AI assistants (Ozone 12 Custom flow, Sept 2025).

### Cited Findings
- A community mastering wiki lists the order EQ, compression, saturation, stereo imaging, limiting, dither, but notes that working engineers "emphasize that the chain should serve the music rather than follow rules". Source: [LWMR wiki, Mastering Workflows](https://tuttopassastudios.github.io/LWMR-wiki/Topics/Mastering/Mastering-Workflows)
- iZotope advises keeping a chain "to as little as possible to effectively achieve the desired result"; LANDR: "less is often more when it comes to mastering" (vendor blogs, undated). Sources: [iZotope, ideal mastering signal chain](https://www.izotope.com/en/learn/what-is-an-ideal-mastering-signal-chain); [LANDR, Mastering Chain](https://blog.landr.com/mastering-chain)
- Emily Lazar (UAD interview, date not shown, likely pre-2025): uses UAD plug-ins to get individual tracks right before they hit her analog chain; prefers working "precisely rather than aggressively"; notes that an EQ placed directly before a multiband compressor opens wide sculpting options. Source: [UAD, Emily Lazar on Mastering Hits](https://www.uaudio.com/blogs/ua/emily-lazar)
- Joe LaPorta (Sterling Sound; MusicRadar interview, date not confirmed, post "Flowers" Grammy so 2024 or later): does everything in Pyramix on a PC, using "a few plugins here and there"; discussion also covers loudness and AI. Source: [MusicRadar, Joe LaPorta](https://www.musicradar.com/news/joe-laporta-mastering-engineer-bowie)
- Idania Valencia (Charli XCX "Brat" mastering engineer, NAMM 2025 interview): her most used limiters are FabFilter Pro-L 2 and iZotope Ozone Maximizer. Source: [MusicRadar, Idania Valencia](https://musicradar.com/artists/producers-engineers/idania-valencia-charli-xcx-brat)
- Thomas "Plec" Johansson: Weiss DS1 and EQ1 (hardware and the Softube DS1 plugin) are on nearly every master he does (Weiss blog, date not confirmed). Source: [Weiss interview](https://weiss.ch/blog/pro-audio/interview-thomas-plec-johansson/)
- Piper Payne (Neato Mastering; Sound On Sound profile, Dec 2018, pre-2025): moved from SADiE to Reaper; prefers letting clients keep their own character rather than imposing a signature sound. Source: [SOS, Piper Payne](https://www.soundonsound.com/people/piper-payne)
- Joe Caithness (iZotope profile): fully in the box with Ozone, RX and Plugin Alliance tools, building an album level chain. Source: [iZotope, Joe Caithness](https://izotope.com/en/learn/joe-caithness)
- Ian Shepherd (SOS interview, 2023, pre-2025): integrated LUFS "is not a target loudness for mixing or mastering", it is about distribution levels; estimated 80 to 90 percent of online listening is normalised; long campaign for musicality over over-limiting. Source: [SOS, Ian Shepherd loudness and dynamics](https://www.soundonsound.com/techniques/ian-shepherd-loudness-dynamics)
- Spotify's current artist docs: normalization at about -14 LUFS (ITU 1770) applies to all formats including lossless; recommends true peak below -2 dBTP if the master is louder than -14 LUFS (another page version says -1 dBTP for lossy); web player and third-party devices do not normalize. Source: [Spotify, Loudness normalization](https://support.spotify.com/artists/article/loudness-normalization/)
- Stem mastering: a Gearspace poster calls stem mastering "not really mastering, it's just more mixing" and charges more for it (thread date not visible). Vendors say stems are most useful when the stereo mix has problems that cannot be fixed at the sum, typically 5 to 8 stems, priced per stem. Sources: [Gearspace, Mastering by stem](https://gearspace.com/threads/mastering-by-stem.700748/); [Gearnews, Stem vs full mix mastering](https://www.gearnews.com/stem-mastering-vs-full-mix-mastering-studio/); [Mastering The Mix, stem guide](https://www.masteringthemix.com/pages/how-to-stem-master-a-song)
- iZotope Ozone 12 (released early Sept 2025): new Stem EQ (EQ on up to four separated stems of a stereo file, in Advanced), Bass Control, Unlimiter, IRC 5 maximizer; Master Assistant "Custom flow" lets users pick genre profiles, upload reference tracks, set LUFS targets and processing strength. Prices: Elements $55, Standard $219, Advanced $499. Sources: [KVR, Ozone 12](https://www.kvraudio.com/news/izotope-releases-ozone-12-64709); [Attack Magazine](https://www.attackmagazine.com/news/izotope-announces-ozone-12-with-new-stem-eq-bass-control-and-unlimiter/); [SOS, Ozone 12 Advanced review](https://www.soundonsound.com/reviews/izotope-ozone-12-advanced?amp)

### Inferences
- Stem separation inside mastering plugins (Ozone 12 Stem EQ, GPU Audio Soundcore separation, see section 4) blurs the line between stereo and stem mastering; expect "stem-ish" corrections on stereo files to become routine.
- Top engineers who are publicly documented (LaPorta, Lazar) still describe hybrid or DAW-centric workflows with few plugins, consistent with "less is more".

### Gaps
- No 2024 to 2026 primary interviews found giving specific chains for Bob Katz, Mandy Parnell, Dave Kutch or Piper Payne (only the 2018 Payne profile).
- No dated 2025/2026 coverage retrieved for ADPTR Metric AB or Mastering The Mix REFERENCE 2 updates; their role in referencing is well known but not freshly sourced here.
- Parallel processing practice in mastering not specifically sourced.

## 2. Mastering DAWs/hosts and built-in tools

### Takeaway
2025 to 2026 saw major releases across mastering hosts: WaveLab 13 (Jan 2026, adds Dolby Atmos mastering), Pyramix 16 (Mar 2026), Sequoia 2026 and 2026.5 under new owner Boris FX, and PreSonus Studio One rebranded as Fender Studio Pro 8 with its Project page renamed the Mastering page.

### Cited Findings
- Steinberg WaveLab 13: press release dated Jan 28, 2026 (previewed at NAMM 2026); headline is Dolby Atmos music mastering plus 30+ new features, Master and Album montages for immersive projects, MasterRig 2 update, new plug-ins (VocalChain, Underwater, UltraShaper), multicore rendering. Requires Windows 10+ or macOS 15+. Pro $499.99 / 499 EUR, Elements $99.99. Sources: [Steinberg press release PDF](https://ocl-steinberg-live.steinberg.net/_storage/asset/913731/storage/master/Press%20Release%20-%202026-01-28%20-%20WaveLab%2013%20-%20EN.pdf); [Synthtopia, Jan 29 2026](https://www.synthtopia.com/content/2026/01/29/steinberg-wavelab-13-now-available-heres-whats-new/); [rekkerd.org](https://rekkerd.org/steinberg-launches-wavelab-13-stereo-and-dolby-atmos-mastering-software/)
- Sequoia/Samplitude: Boris FX bought Sequoia, Samplitude and Music Studio from MAGIX (announced Aug 21, 2025), forming Boris FX Germany GmbH with all developers retained. Sources: [SOS](https://www.soundonsound.com/news/boris-fx-acquire-sequoia-samplitude-music-studio); [Boris FX press](https://blog.borisfx.com/press/boris-fx-acquires-pro-audio-post-production-mastering-and-broadcast-tools)
- Sequoia now uses year naming: Sequoia 2026 (Jan 2026) added a GPU-accelerated video engine; Sequoia 2026.5 added a Spatial Panner unifying stereo, surround and immersive panning; priced $595/year or $95/month (subscription). Sources: [Digital Production, Jan 29 2026](https://digitalproduction.com/2026/01/29/sequoia-2026-gives-audio-post-a-video-engine/); [Boris FX, Sequoia 2026.5](https://borisfx.com/news/sequoia-2026-5-one-panner-every-format/)
- Boris FX also acquired Vegas Pro, Sound Forge and Acid Pro from MAGIX (announced Apr 2, 2026). Source: [Boris FX press](https://blog.borisfx.com/press/boris-fx-acquires-vegas-pro-sound-forge-and-acid-pro)
- Merging Pyramix 16 announced Mar 31, 2026; Elements, Pro and Premium versions; Windows 11 only (Mac via Parallels). Sources: [SOS](https://www.soundonsound.com/news/merging-technologies-launch-pyramix-16); [Neumann newsroom](https://newsroom.neumann.com/merging-technologies-announces-pyramix-16)
- SADiE: no 2025/2026 major release found; latest found items are V6.1.x compatibility updates. Source: [ProSoundWeb item](https://www.prosoundweb.com/?p=53528)
- Fender Studio Pro 8 (rebrand of PreSonus Studio One Pro 7): Project page renamed Mastering page, "songs" became "sessions"; sessions can be imported without separate mixdown, pauses 2 to 10 s, outputs Red Book CD, disc image, DDP image, audio files, publishing to SoundCloud/TuneCore/Fender Studio Pro+. Sources: [SOS review, Fender Studio Pro 8](https://soundonsound.com/reviews/fender-studio-pro-8); [Fender manual, Mastering chapter](https://fenderstudiopromanual.fender.com/en/Content/Mastering_Topics/Chapter-Mastering.htm); [Macworld](https://www.macworld.com/article/3037910/fender-studio-pro-daw-review-powerful-updated-rebranded.html)

### Inferences
- Boris FX is now a significant consolidator of mastering/editing tools (Sequoia, Samplitude, Sound Forge, and from July 2026 iZotope Ozone and RX), with subscription pricing on Sequoia.
- Atmos support is now a headline feature in dedicated mastering hosts (WaveLab 13, Sequoia 2026.5 panner), signalling the market expects immersive mastering inside the mastering DAW.

### Gaps
- No fresh 2025/2026 sources retrieved on Logic Pro, Ableton Live or Reaper mastering features, ARA integration in mastering hosts, or clip-based processing specifics.

## 3. Immersive and spatial (Dolby Atmos) mastering

### Takeaway
Atmos mastering has moved from "re-render through the Renderer" to dedicated tools that master ADM BWF files with plug-ins (Fiedler Mastering Console 2.0, Sept 2025; WaveLab 13, Jan 2026). Apple Music remains the main commercial driver via a royalty incentive; Spotify still offers no Atmos as of Jan 2026.

### Cited Findings
- Fiedler Audio Mastering Console 2.0 launched Sept 29, 2025: masters ADM BWF files "just as it is known from mastering stereo mixes", hosts object-based audio mastering (OBAM) plug-ins across the whole Atmos mix, builds gapless Atmos albums from mixed-source ADM files, batch processes ADM and stereo versions; Dolby approved; v1 monitored up to 9.1.6 plus headphones. $399 (intro $299 to Oct 26, 2025). SOS reviewed v2 in Feb 2026; KVR lists v2.1.6. Sources: [KVR news](https://www.kvraudio.com/news/fiedler-audio-releases-mastering-console-v2-0-64896); [Sonicstate, Sept 30 2025](https://sonicstate.com/amped/2025/09/30/fiedler-audio-launches-mastering-console-20-/); [SOS review](https://www.soundonsound.com/reviews/fiedler-audio-mastering-console-2?amp); [Mix](https://www.mixonline.com/technology/news-products/fiedler-audio-mastering-console-2-0-debuts)
- WaveLab 13 adds Dolby Atmos music mastering with Master and Album montages (Jan 2026). Source: [rekkerd.org](https://rekkerd.org/steinberg-launches-wavelab-13-stereo-and-dolby-atmos-mastering-software/)
- Apple delivery rules: Atmos files generated from stereo mixes are not allowed; must be made from multitracks or stems; Apple strongly suggests delivering both stereo and Atmos. Source: [Apple, Delivering Dolby Atmos audio](https://itunespartner.apple.com/music/support/5216-delivering-dolby-atmos-audio)
- Apple Music pays up to 10 percent more royalty share for content available in Spatial Audio, regardless of whether listeners play the spatial version (announced Dec 2023, pre-2025). Source: [MacRumors, Dec 2023](https://www.macrumors.com/2023/12/11/apple-music-to-incentivize-spatial-audio/)
- Apple Music added Atmos on Windows (April 2025), requiring a paid Dolby Access licence after a 7-day trial. Source: [Digital Music News, Apr 13 2025](https://www.digitalmusicnews.com/2025/04/13/apple-music-quietly-adds-dolby-atmos-support-for-windows/)
- Spotify still had no Dolby Atmos playback as of Jan 2026. Source: [Yahoo Tech](https://tech.yahoo.com/audio/articles/spotify-still-doesn-t-support-073000962.html)
- Tidal still lists Atmos (and Sony 360RA) per a Sept 2026 comparison; Sonos forum posts from Feb 2026 dispute whether Tidal Atmos plays on Sonos. Sources: [freeyourmusic comparison](https://freeyourmusic.com/blog/tidal-vs-spotify-vs-amazon-music-sound-quality-comparison); [Sonos community](https://en.community.sonos.com/controllers-music-services-229131/some-settings-don-t-work-on-tidal-6933056)
- Apple announced the Apple Spatial Audio Format (ASAF) at WWDC 2025; impact on music mastering not yet clear. Source: [T3](https://www.t3.com/tech/audio/apples-spatial-audio-upgrade-could-run-rings-around-dolby-atmos)

### Inferences
- The Fiedler and WaveLab releases suggest a convergence toward a "stereo-like" Atmos mastering workflow (ADM in, plug-in chain, album assembly, ADM out) with stereo and Atmos mastered side by side for consistency.

### Gaps
- No independent 2025/2026 data on the share of releases mastered in Atmos or on engineer demand trends; Dolby's "two-thirds of Billboard top 100 artists" figure is an undated vendor claim. Source: [TechRadar](https://www.techradar.com/news/dolby-claim-two-thirds-of-top-100-billboard-artists-are-now-available-in-atmos)
- Nugen Audio Atmos tools (e.g. Halo, ISL) not freshly sourced.

## 4. Industry and technology trends (formats, GPU, licensing, consolidation, AI)

### Takeaway
2026 was dominated by the Native Instruments insolvency and break-up: inMusic bought NI (completed June 30, 2026), Boris FX bought iZotope (July 2, 2026), and founder Dirk Ulrich bought back Plugin Alliance and Brainworx (July 15, 2026). CLAP keeps growing but remains absent from Logic and Pro Tools. Spotify's DDEX-based AI credit disclosure entered beta in 2026.

### Cited Findings
- Native Instruments entered preliminary insolvency in January 2026 (NI GmbH plus three German holding companies; US operations outside the proceedings), moving to formal insolvency in March 2026 with an M&A process. Sources: [MusicRadar](https://musicradar.com/music-tech/native-instruments-has-been-placed-in-preliminary-insolvency); [CDM, Mar 19 2026](https://cdm.link/ni-ma-update/); [NI CEO update, Mar 2026](https://blog.native-instruments.com/update-from-nick-williams-ceo-march-2026/)
- inMusic (Akai, Moog, Alesis, Denon DJ) signed to acquire NI on May 7, 2026; completion reported June 30, 2026 (one source says effective July 1). Source: [MusicRadar](https://www.musicradar.com/music-tech/the-tools-you-rely-on-today-will-keep-working-and-the-tools-you-will-rely-on-tomorrow-are-actively-being-built-inmusic-confirms-native-instruments-acquisition-bringing-it-under-the-same-ownership-as-moog-akai-pro-and-many-more)
- Boris FX acquired iZotope (RX, Ozone, Neutron, Nectar), announced July 2, 2026, coordinated with the inMusic deal; licences and subscriptions unaffected; iZotope run as a business unit within Boris FX Pro Audio alongside Sound Forge and Acid Pro. Sources: [Boris FX press](https://blog.borisfx.com/press/boris-fx-acquires-izotope-the-award-winning-leader-in-intelligent-audio-technology); [SOS](https://www.soundonsound.com/news/izotope-acquired-boris-fx); [MusicTech](https://musictech.com/news/izotope-joins-boris-fx-exits-native-instruments/)
- Dirk Ulrich re-acquired Brainworx and Plugin Alliance from inMusic via his holding RCKFRC (which also owns Apogee and Manley), effective July 15, 2026. Previously sold to Francisco Partners in 2022. Sources: [Plugin Alliance founder letter](https://www.plugin-alliance.com/blogs/news/a-letter-from-the-founder); [SOS](https://www.soundonsound.com/news/dirk-ulrich-reacquires-plugin-alliance-brainworx); [Gearnews](https://www.gearnews.com/dirk-ulrich-is-back-brainworx-plugin-alliance/)
- Soundwide (the 2022 NI/iZotope/Plugin Alliance/Brainworx group) is therefore effectively dissolved by mid-2026 (inference from the three deals above; no source explicitly using the Soundwide name was retrieved).
- CLAP: Wikipedia (mid-2026) counts 15 supporting DAWs, 93 developers, 394 plugins; Bitwig and Reaper are the main hosts, Studio One 7 added support (2024); Antares (July 2026) shows no CLAP in Logic Pro or Pro Tools; FabFilter, u-he, TAL offer CLAP. Sources: [Wikipedia, CLAP](https://en.wikipedia.org/wiki/CLever_Audio_Plug-in); [Antares blog 2026](https://www.antarestech.com/blog/vst3-au-aax-clap-plugin-formats-2026); [Sweetwater](https://www.sweetwater.com/insync/clap-the-new-clever-audio-plug-in-format/); [KVR CLAP tracking thread](https://www.kvraudio.com/forum/viewtopic.php?p=8997562)
- GPU Audio: SDK released free (March 2025); beta plugins retired; Pro Audio division branded "Soundcore" (Feb 2026) focused on GPU real-time source separation; AnalogX Genesis Pro (Oct 2026) runs neural models on Soundcore. Sources: [Synthtopia, Feb 10 2026](https://www.synthtopia.com/content/2026/02/10/gpu-audio-announces-pro-audio-division-soundcore-gpu-powered-real-time-source-separation-solution/); [Sonicstate, Oct 27 2026](https://sonicstate.com/news/2026/10/27/analogx-launches-genesis-pro); [SOS, SDK](https://www.soundonsound.com/news/gpu-audios-sdk-released)
- Licensing: Waves went subscription-only in March 2023 then reinstated perpetual licences after backlash (pre-2025); Waves subscriptions are not rent-to-own. Plugin Alliance and Slate subscription models existed pre-2023; no 2025/2026 policy changes found. Sources: [RA](https://ra.co/news/78778); [MusicRadar](https://www.musicradar.com/news/waves-plugin-subscription-service-uproar)
- Sequoia moved to subscription pricing under Boris FX ($595/yr, $95/mo). Source: [Boris FX](https://borisfx.com/news/sequoia-2026-5-one-panner-every-format/)
- AI disclosure: Spotify (Sept 25, 2025) committed to a DDEX industry standard for AI disclosures covering AI vocals, instrumentation or post-production, with 15 labels/distributors committed; beta launched April 16 (2026) showing AI credits in Song Credits; absence of a credit does not mean no AI was used. Sources: [Spotify newsroom](https://newsroom.spotify.com/2025-09-25/spotify-strengthens-ai-protections/); [TechCrunch](https://techcrunch.com/2025/09/25/spotify-updates-ai-policy-to-label-tracks-cut-down-on-spam); [MBW](https://www.musicbusinessworldwide.com/spotify-to-show-ai-tags-in-song-credits-where-artists-have-chosen-to-disclose-through-their-label-or-distributor/)

### Inferences
- The DDEX disclosure covers "post-production", so AI mastering (Ozone Master Assistant, online AI mastering) could in principle fall under disclosure, though it is voluntary and artist driven.
- GPU and ML processing is arriving in mastering mainly via source separation (Soundcore, Ozone Stem EQ) rather than GPU-hosted EQ/limiters.
- Ownership churn (Boris FX, inMusic, RCKFRC) is the key business story for mastering engineers' toolchains in 2026; all buyers publicly promised licence continuity.

### Gaps
- EU AI Act labelling obligations for music not covered by retrieved sources.
- No 2025/2026 confirmation of Ableton, Logic or Pro Tools adding CLAP; no AAX/VST3 policy changes (e.g. VST3 open-sourcing) retrieved.
- No current pricing or policy changes for Plugin Alliance MEGA, Slate All Access, Waves Ultimate or NI/iZotope Everything Bundle after the 2026 ownership changes.
- Open-source/free mastering tools trend not sourced.
