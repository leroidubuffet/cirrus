# Host QA: Cirrus <version>

Procedure: [host-qa.md](../host-qa.md). Tester: <name>. Date: <date>. Machine and OS: <machine, OS version>.

Results: **pass**, **fail** (with an issue link), or **not tested** (with the reason).

| Host and version | Format | Rate | Reported latency | 1. Latency null | 2. Offline = realtime | 3. Switching | 4. Reload | Notes |
|---|---|---|---|---|---|---|---|---|
| Logic Pro | AU | 44.1 kHz | | | | | | |
| Logic Pro | AU | 48 kHz | | | | | | |
| Logic Pro | AU | 96 kHz | | | | | | |
| Logic Pro | AU | 192 kHz | | | | | | |
| Pro Tools | AAX | | | not tested | not tested | not tested | not tested | no AAX build yet |
| Ableton Live | VST3 | 44.1 kHz | | | | | | |
| Ableton Live | VST3 | 48 kHz | | | | | | |
| Ableton Live | VST3 | 96 kHz | | | | | | |
| Ableton Live | VST3 | 192 kHz | | | | | | |
| Ableton Live | AU | 48 kHz | | | | | | |
| Cubase | VST3 | 44.1 kHz | | | | | | |
| Cubase | VST3 | 48 kHz | | | | | | |
| Cubase | VST3 | 96 kHz | | | | | | |
| Cubase | VST3 | 192 kHz | | | | | | |
| REAPER | VST3 | 44.1 kHz | | | | | | |
| REAPER | VST3 | 48 kHz | | | | | | |
| REAPER | VST3 | 96 kHz | | | | | | |
| REAPER | VST3 | 192 kHz | | | | | | |
| REAPER | AU | 48 kHz | | | | | | |
| REAPER | CLAP | 48 kHz | | | | | | |
| FL Studio | VST3 | 44.1 kHz | | | | | | |
| FL Studio | VST3 | 48 kHz | | | | | | |
| FL Studio | VST3 | 96 kHz | | | | | | |
| FL Studio | VST3 | 192 kHz | | | | | | |

Expected latency: 469 samples at 44.1 kHz, 492 at 48 kHz, 767 at 96 kHz, 1189 at 192 kHz.

## Failures and follow-ups

<one line per failure: host, test, what happened, issue link>
