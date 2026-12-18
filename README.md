## BAND LOG (v1.0)

A lightweight busy/idle and repeater traffic logger for **Open UV-5R Mini**.
Instead of only showing an instant S-meter reading, BAND LOG records carrier activity
over time on the current VFO frequency and draws a color-coded 120-column timeline.

### Why it's useful
When picking a clean simplex frequency, checking whether a repeater is actually used,
or tracking intermittent QRM, you can leave the radio unattended and see the channel's
history at a glance (2 minutes up to 2 hours depending on the selected time step).

## Screenshots
| Active Logging (145.520 MHz) | Paused / Quiet Channel (433.500 MHz) |
| :---: | :---: |
| ![BAND LOG active](screenshots/bandlog-active.jpeg) | ![BAND LOG paused](screenshots/bandlog-paused.jpeg) |

### Features
- **120-column duty-cycle timeline** (`COLOR_FAINT` idle, `COLOR_RX` low 1–25%, `COLOR_WARN` medium 26–65%, `COLOR_TX` heavy 66–100%)
- **Selectable time step:** 1s, 5s, 10s, 30s, or 60s per bar (2 min – 2 hr window)
- **Live stats:** instant dBm, overall busy %, carrier hit count, peak dBm, elapsed time, and battery %
- **Optional hit beep** on new carrier detection
- **Lightweight:** ~220 bytes static RAM, non-blocking 100 ms sampling, Tier 1 API only

### Controls
- `UP / DOWN` — Change time step (1s / 5s / 10s / 30s / 60s)
- `MENU` — Pause / Resume logging
- `1` — Toggle beep alert on new carrier
- `0` — Reset statistics and timeline
- `EXIT` — Leave app