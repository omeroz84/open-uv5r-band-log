//@file bandlog.c
// BAND LOG: Busy/Idle & repeater traffic logger for Open UV-5R Mini
// Monitors the current VFO frequency, tracks duty cycle, hit count,
// peak dBm, and draws a 120-column timeline.
#include "app/userapp.h"

#define APP_VERSION "1.0"

#define BAR_COLS       120
#define BAR_X0         4
#define BAR_Y_TOP      38
#define BAR_HEIGHT     34
#define SAMPLE_MS      100U   // 10 samples per second
#define UI_REFRESH_MS  500U

static const uint16_t k_bucket_secs[5] = { 1, 5, 10, 30, 60 };

static uint8_t  s_hist[BAR_COLS];   // duty % (0..100) per column
static uint8_t  s_hist_count;
static uint8_t  s_hist_head;

static uint8_t  s_bucket_idx;       // index into k_bucket_secs
static bool     s_paused;
static bool     s_alert_beep;
static bool     s_redraw;
static bool     s_prev_busy;

static uint32_t s_next_sample;
static uint32_t s_next_ui;

static uint32_t s_total_samples;
static uint32_t s_busy_samples;
static uint16_t s_bkt_samples;
static uint16_t s_bkt_busy;
static uint16_t s_hits;

static int16_t  s_live_dbm;
static int16_t  s_peak_dbm;
static uint32_t s_elapsed_sec;
static uint8_t  s_sub_sec;

static void reset_stats(void)
{
	memset(s_hist, 0, sizeof(s_hist));
	s_hist_count    = 0;
	s_hist_head     = 0;
	s_total_samples = 0;
	s_busy_samples  = 0;
	s_bkt_samples   = 0;
	s_bkt_busy      = 0;
	s_hits          = 0;
	s_peak_dbm      = -160;
	s_live_dbm      = -160;
	s_elapsed_sec   = 0;
	s_sub_sec       = 0;
	s_prev_busy     = false;
	s_redraw        = true;
}

static void enter(void)
{
	s_bucket_idx  = 1;              // default: 5s per bar (10 min total)
	s_paused      = false;
	s_alert_beep  = false;
	s_next_sample = gAppsUptimeMs;
	s_next_ui     = gAppsUptimeMs;
	reset_stats();
}

static void leave(void)
{
}

static AppsResult_t key(KEY_Code_t k)
{
	if (k == KEY_ACT_EXIT)
		return APPS_EXIT;

	if (k == KEY_ACT_MENU) {
		s_paused = !s_paused;
		RADIO_Beep(s_paused ? 700 : 1200, 60);
		s_redraw = true;
	} else if (k == KEY_ACT_UP) {
		if (s_bucket_idx < 4) {
			s_bucket_idx++;
			s_bkt_samples = 0;
			s_bkt_busy    = 0;
			s_redraw      = true;
		}
	} else if (k == KEY_ACT_DOWN) {
		if (s_bucket_idx > 0) {
			s_bucket_idx--;
			s_bkt_samples = 0;
			s_bkt_busy    = 0;
			s_redraw      = true;
		}
	} else if (k == KEY_0) {
		RADIO_Beep(900, 80);
		reset_stats();
	} else if (k == KEY_1) {
		s_alert_beep = !s_alert_beep;
		RADIO_Beep(s_alert_beep ? 1400 : 600, 50);
		s_redraw = true;
	}

	return APPS_STAY;
}

static void push_bucket(uint8_t duty)
{
	s_hist[s_hist_head] = duty;
	s_hist_head = (uint8_t)((s_hist_head + 1) % BAR_COLS);
	if (s_hist_count < BAR_COLS)
		s_hist_count++;
}

static void draw_timeline(void)
{
	uint8_t i;
	uint8_t start;

	// Clear timeline area and draw frame lines
	ST7735S_FillRect(BAR_X0, BAR_Y_TOP, BAR_COLS, BAR_HEIGHT, COLOR_BG);
	ST7735S_FillRect(BAR_X0, BAR_Y_TOP - 1, BAR_COLS, 1, COLOR_FAINT);
	ST7735S_FillRect(BAR_X0, BAR_Y_TOP + BAR_HEIGHT, BAR_COLS, 1, COLOR_FAINT);

	if (s_hist_count < BAR_COLS)
		start = 0;
	else
		start = s_hist_head;

	for (i = 0; i < s_hist_count; i++) {
		uint8_t idx  = (uint8_t)((start + i) % BAR_COLS);
		uint8_t duty = s_hist[idx];
		uint8_t x    = (uint8_t)(BAR_X0 + i);
		uint16_t col;
		uint8_t h;

		if (duty == 0) {
			col = COLOR_FAINT;
			h   = 2;
		} else {
			if (duty <= 25)
				col = COLOR_RX;
			else if (duty <= 65)
				col = COLOR_WARN;
			else
				col = COLOR_TX;

			h = (uint8_t)(2 + ((uint16_t)duty * (BAR_HEIGHT - 2)) / 100U);
			if (h > BAR_HEIGHT)
				h = BAR_HEIGHT;
		}

		ST7735S_FillRect(x, (uint8_t)(BAR_Y_TOP + BAR_HEIGHT - h), 1, h, col);
	}
}

static char *put_2d(char *p, uint32_t v)
{
	*p++ = (char)('0' + ((v / 10) % 10));
	*p++ = (char)('0' + (v % 10));
	*p   = '\0';
	return p;
}

static void draw_ui(bool full)
{
	char b[22];
	char mhz[12];
	char *o;
	uint32_t duty_pct = 0;
	uint32_t mins;
	uint32_t secs;

	if (full) {
		Clear("BAND LOG", "");
	}

	// Title right: RUN / PAUSE + bucket size
	o = Put(b, s_paused ? "PAU " : "RUN ");
	o = PutInt(o, k_bucket_secs[s_bucket_idx]);
	Put(o, "S");
	UI_TitleRight(b, s_paused ? COLOR_WARN : COLOR_RX);

	// Row 1: Frequency + live dBm
	APPS_FormatMhz(mhz, gVfo.freq);
	o = Put(b, mhz);
	o = Put(o, "  ");
	o = PutInt(o, s_live_dbm);
	Put(o, "DBM");
	Print(1, b, s_prev_busy ? COLOR_RX : COLOR_TEXT);

	// Timeline bar graph (pixel rows 38..71)
	draw_timeline();

	// Row 5: Busy % and Hits
	if (s_total_samples > 0)
		duty_pct = (s_busy_samples * 100U) / s_total_samples;

	o = Put(b, "BUSY ");
	o = PutInt(o, (int)duty_pct);
	o = Put(o, "%  HITS ");
	PutInt(o, s_hits);
	Print(5, b, COLOR_ACCENT);

	// Row 6: Peak dBm and Alert state
	o = Put(b, "PEAK ");
	o = PutInt(o, s_peak_dbm);
	o = Put(o, "  BP:");
	Put(o, s_alert_beep ? "ON" : "OFF");
	Print(6, b, COLOR_INFO);

	// Row 7: Elapsed time + Battery
	mins = s_elapsed_sec / 60U;
	secs = s_elapsed_sec % 60U;
	o = Put(b, "T ");
	if (mins >= 60U) {
		o = put_2d(o, mins / 60U);
		*o++ = ':';
		o = put_2d(o, mins % 60U);
	} else {
		o = put_2d(o, mins);
		*o++ = ':';
		o = put_2d(o, secs);
	}
	o = Put(o, "  BAT ");
	o = PutInt(o, BATTERY_Percent());
	Put(o, "%");
	Print(7, b, COLOR_TEXT);

	// Row 9: Controls hint
	Print(9, "U/D:SEC MN:PAU 0:RST", COLOR_DIM);
}

static AppsResult_t tick(bool full)
{
	uint32_t now = gAppsUptimeMs;

	if (!s_paused && now >= s_next_sample) {
		bool busy;
		int16_t dbm;
		uint16_t bkt_target;

		s_next_sample = now + SAMPLE_MS;

		dbm  = (int16_t)(RADIO_Rssi() / 2 - 160);
		busy = RADIO_Carrier();

		s_live_dbm = dbm;
		if (dbm > s_peak_dbm)
			s_peak_dbm = dbm;

		s_total_samples++;
		s_bkt_samples++;

		if (busy) {
			s_busy_samples++;
			s_bkt_busy++;
			if (!s_prev_busy) {
				s_hits++;
				if (s_alert_beep)
					RADIO_Beep(1300, 35);
			}
		}
		s_prev_busy = busy;

		s_sub_sec++;
		if (s_sub_sec >= 10) {
			s_sub_sec = 0;
			s_elapsed_sec++;
		}

		bkt_target = (uint16_t)(k_bucket_secs[s_bucket_idx] * 10U);
		if (s_bkt_samples >= bkt_target) {
			uint8_t b_duty = (uint8_t)(((uint32_t)s_bkt_busy * 100U) / s_bkt_samples);
			push_bucket(b_duty);
			s_bkt_samples = 0;
			s_bkt_busy    = 0;
			s_redraw      = true;
		}
	}

	if (now >= s_next_ui) {
		s_next_ui = now + UI_REFRESH_MS;
		s_redraw  = true;
	}

	if (full || s_redraw) {
		s_redraw = false;
		draw_ui(full);
	}

	return APPS_STAY;
}

USER_APP("BAND LOG", enter, key, tick, leave,
         "UP/DN  TIME STEP\n"
         "MENU   PAUSE/RUN\n"
         "1      HIT BEEP\n"
         "0      RESET\n"
         "EXIT   LEAVE");
