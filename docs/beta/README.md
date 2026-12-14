# Closed beta

The M1 beta (issue #27) puts the delivery limiter in front of 2 or 3 working mastering engineers, the listening panel, and a wider group of testers. The panel's feedback, the metrics below and the bug list feed the M1 release decision (#31).

The first half of this page is for testers; the second half is for running the beta.

## For testers

### Installing

Download the installer for your system from the beta release on the [Releases page](https://github.com/leroidubuffet/cirrus/releases) (the ones marked Pre-release). Builds are unsigned until the signing certificates arrive (#5): on macOS right-click the installer and choose Open, and in Windows SmartScreen choose More info, then Run anyway. The release notes repeat these steps.

The plugin's header shows the build, for example `M1 0.1.0-beta.1`, in amber. Quote it in every report.

### What to try

Use Cirrus as the last stage of real masters, on material you know well, next to your usual limiter.

1. Choose the destination first (Spotify or Apple Music) and master to it as you normally would.
2. Compare Cirrus with your usual limiter at the same loudness. The A/B and delta controls help; match levels before you judge. For a blind comparison, bounce both and use `cirrus-cli blind` ([listening.md](../listening.md)).
3. Read the Issues panel and the delivery checks. Do you agree with them? Would you deliver on them?
4. Bounce offline and compare with what you heard in realtime.
5. Save, close and reopen the session.

Hard material is the most useful: heavy sub bass, dense mixes, sparse acoustic recordings and mixes that arrive already limited.

### Reporting

- **After each session**, file a [Beta session report](https://github.com/leroidubuffet/cirrus/issues/new?template=beta-session.yml). It takes about three minutes; the ratings are counted for the beta review, so please use the choices offered.
- **For anything that breaks**, file a [Beta bug report](https://github.com/leroidubuffet/cirrus/issues/new?template=beta-bug.yml), one bug per report. A delivery report (JSON) or the host's crash log helps; the build and your settings are in the report.

Issues are public. If you would rather not post publicly, send the same answers to the maintainer privately and they will file them for you without your name. Never attach audio you do not have the right to share; describing the material is enough.

### Privacy

Cirrus never contacts the network: no telemetry, no update check, no crash upload. Everything the beta learns comes from what you choose to report.

## Running the beta

### The panel

| Group | Who | Asked for |
|---|---|---|
| Listening panel | 2 or 3 working mastering engineers, recruited and paid as the plan describes | At least 3 session reports each per beta build that changes the sound, and a short call at the end of the beta |
| Wider testers | Mixing engineers, producers and artists who master their own work | Session reports and bug reports when they use it |

Keep the roster (names, contact details, agreements) outside the repository.

### Cadence

- One beta build per two-week iteration, cut with the release pipeline ([releasing.md](../releasing.md)) as `x.y.z-beta.N`. The changelog says what changed and what to listen for.
- Tell the panel when a build is out; the release notes are the message.
- Triage new reports at least weekly: label bugs with their module, and link duplicates.
- Run `python3 tools/beta/metrics.py --build <build>` at the end of each iteration and paste the output into the iteration notes.

### Metrics

Cirrus collects nothing on its own, so the beta metrics are counts of what testers report. `tools/beta/metrics.py` reads every issue made with the beta forms and prints:

- session and bug counts, and the number of testers;
- for each build: the mean of the four ratings (sound against the usual limiter, transparency, trust in the delivery checks, ease of use), the median minutes to a deliverable master, and how many testers would use it on paid work;
- coverage by host and format, roles and destinations;
- problems ticked in sessions, bugs by severity, crashes, and the open blockers.

Issues labelled `beta` but not made with a form are listed and left out of the counts. Rename a form field only together with the script; a test checks they agree.

### Exit criteria

The beta can end when, for the build proposed for release:

| Criterion | Target |
|---|---|
| Mastering engineers with 3 or more sessions | 2 or more |
| Mean sound, transparency and trust ratings | 3.5 or more each, out of 5 |
| Testers who would use it on paid work | half or more |
| Open crashes and blocking bugs | none |

These targets are proposals, to confirm or change at the #31 review; they live at the top of `metrics.py`. `metrics.py --build <build> --check` exits with 1 until every one passes. Passing them does not decide the release by itself: #31 also reviews what the panel wrote, and records the decision.

### Blind tests

The panel's comparisons with their own chains, and the team's comparisons between builds, run as ABX tests with `cirrus-cli blind` ([listening.md](../listening.md)). Note the result of each in the iteration notes.

### Listening test set

Plan: 15 to 20 masters across genres, including heavy sub bass, dense metal, sparse acoustic and already over-limited material. The audio stays out of the repository, because the rights usually do not allow redistribution. Keep a list of the tracks, their source and what each one tests next to the roster, and give the panel the same list so sessions can be compared.
