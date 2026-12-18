/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "util.h"
#include "i18n.h"

#include <arpa/inet.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

u64 util_ms(void)
{
	return svcGetSystemTick() / CPU_TICKS_PER_MSEC;
}

u64 util_unix_now(void)
{
	return (u64)time(NULL);
}

static const char *const WD_ES[] = {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"};
static const char *const WD_EN[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const WD_JA[] = {"日", "月", "火", "水", "木", "金", "土"};
static const char *const MO_ES[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};
static const char *const MO_EN[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static void fmt_date(char *out, size_t n, const struct tm *t)
{
	switch (g_lang) {
	case LANG_EN:
		snprintf(out, n, "%s, %s %d", WD_EN[t->tm_wday], MO_EN[t->tm_mon], t->tm_mday);
		break;
	case LANG_JA:
		snprintf(out, n, "%d/%d(%s)", t->tm_mon + 1, t->tm_mday, WD_JA[t->tm_wday]);
		break;
	default:
		snprintf(out, n, "%s %d %s", WD_ES[t->tm_wday], t->tm_mday, MO_ES[t->tm_mon]);
		break;
	}
}

void util_fmt_today(char *out, size_t n)
{
	time_t now = time(NULL);
	struct tm t;
	gmtime_r(&now, &t); /* el reloj de la 3DS ya está en hora local */
	fmt_date(out, n, &t);
}

// la fecha entera, como en la pantalla de bloqueo: «miércoles, 16 de diciembre»
void util_fmt_today_long(char *out, size_t n)
{
	static const char *const D_ES[] = {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"};
	static const char *const D_EN[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
	static const char *const M_ES[] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto",
	                                   "septiembre", "octubre", "noviembre", "diciembre"};
	static const char *const M_EN[] = {"January", "February", "March", "April", "May", "June", "July", "August",
	                                   "September", "October", "November", "December"};
	time_t now = time(NULL);
	struct tm t;
	gmtime_r(&now, &t);
	switch (g_lang) {
	case LANG_EN:
		snprintf(out, n, "%s, %s %d", D_EN[t.tm_wday], M_EN[t.tm_mon], t.tm_mday);
		break;
	case LANG_JA:
		snprintf(out, n, "%d月%d日 %s曜日", t.tm_mon + 1, t.tm_mday, WD_JA[t.tm_wday]);
		break;
	default:
		snprintf(out, n, "%s, %d de %s", D_ES[t.tm_wday], t.tm_mday, M_ES[t.tm_mon]);
		break;
	}
}

void util_fmt_now(char *out, size_t n)
{
	time_t now = time(NULL);
	struct tm t;
	gmtime_r(&now, &t);
	snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
}

void util_fmt_hm(char *out, size_t n, u64 unix_s)
{
	time_t ts = (time_t)unix_s;
	struct tm t;
	gmtime_r(&ts, &t);
	snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
}

void util_fmt_when(char *out, size_t n, u64 unix_s)
{
	time_t ts = (time_t)unix_s, now = time(NULL);
	struct tm t, tn;
	gmtime_r(&ts, &t);
	gmtime_r(&now, &tn);
	long day = (long)(ts / 86400), today = (long)(now / 86400);
	if (day == today)
		snprintf(out, n, "%s %02d:%02d", _("Hoy"), t.tm_hour, t.tm_min);
	else if (day == today - 1)
		snprintf(out, n, "%s %02d:%02d", _("Ayer"), t.tm_hour, t.tm_min);
	else if (g_lang == LANG_EN)
		snprintf(out, n, "%s %d", MO_EN[t.tm_mon], t.tm_mday);
	else if (g_lang == LANG_JA)
		snprintf(out, n, "%d/%d", t.tm_mon + 1, t.tm_mday);
	else
		snprintf(out, n, "%d %s", t.tm_mday, MO_ES[t.tm_mon]);
}

static char dec_sep(void)
{
	return g_lang == LANG_ES ? ',' : '.';
}

void util_fmt_size(char *out, size_t n, u64 b)
{
	static const char *const U[] = {"B", "KB", "MB", "GB", "TB"};
	if (b < 1024) {
		snprintf(out, n, "%u B", (unsigned)b);
		return;
	}
	double v = (double)b;
	int u = 0;
	while (v >= 1024.0 && u < 4) {
		v /= 1024.0;
		u++;
	}
	if (v >= 100.0)
		snprintf(out, n, "%.0f %s", v, U[u]);
	else {
		snprintf(out, n, "%.1f %s", v, U[u]);
		char *p = strchr(out, '.');
		if (p)
			*p = dec_sep();
	}
}

void util_fmt_speed(char *out, size_t n, u64 bps)
{
	char s[24];
	util_fmt_size(s, sizeof s, bps);
	snprintf(out, n, "%s/s", s);
}

void util_fmt_eta(char *out, size_t n, u64 secs)
{
	if (secs < 60)
		snprintf(out, n, _("%d s"), (int)secs);
	else if (secs < 3600)
		snprintf(out, n, _("%d min"), (int)((secs + 30) / 60));
	else
		snprintf(out, n, _("%d h %d min"), (int)(secs / 3600), (int)((secs % 3600) / 60));
}

/* el servicio de la batería se abre una vez; si no hay acceso a mcu::HWC, nivel aproximado de ptm */
static bool s_mcu, s_bat_init;

void util_battery_init(void)
{
	s_mcu = R_SUCCEEDED(mcuHwcInit());
	s_bat_init = true;
}

void util_battery_exit(void)
{
	if (s_mcu)
		mcuHwcExit();
	s_mcu = false;
}

bool util_mcu(void)
{
	if (!s_bat_init)
		util_battery_init();
	return s_mcu;
}

volatile bool g_ptm_busy;

int util_battery(bool *charging)
{
	static u64 last;
	static int pct = -1;
	static bool chg;
	u64 now = util_ms();
	if (!s_bat_init)
		util_battery_init();
	if ((pct < 0 || now - last > 5000) && !g_ptm_busy) { // (mientras se lee el registro de juego, ptm no contesta)
		last = now;
		u8 v = 0, c = 0;
		if (s_mcu && R_SUCCEEDED(MCUHWC_GetBatteryLevel(&v)) && v <= 100)
			pct = v;
		else if (R_SUCCEEDED(PTMU_GetBatteryLevel(&v)))
			pct = v >= 5 ? 100 : v * 20;
		chg = R_SUCCEEDED(PTMU_GetBatteryChargeState(&c)) && c;
	}
	if (charging)
		*charging = chg;
	return pct;
}

u32 util_ip(void)
{
	/* sin sesión de soc:U, gethostid() devuelve -1 (255.255.255.255), no 0 */
	long id = gethostid();
	return id == -1 ? 0 : (u32)id;
}

int util_wifi_status(void)
{
	/* ac:u solo se abre un momento: el sistema también lo usa */
	u32 st = 0;
	int r = -1;
	if (R_SUCCEEDED(acInit())) {
		if (R_SUCCEEDED(ACU_GetStatus(&st)))
			r = (int)st;
		acExit();
	}
	return r;
}

void util_rand_bytes(void *buf, size_t n)
{
	/* PS_GenerateRandomBytes usa el generador del sistema */
	static bool ok;
	if (!ok)
		ok = R_SUCCEEDED(psInit());
	if (!ok || R_FAILED(PS_GenerateRandomBytes(buf, n))) {
		u8 *p = buf;
		u64 x = svcGetSystemTick() ^ 0x9E3779B97F4A7C15ull;
		for (size_t i = 0; i < n; i++) {
			x ^= x << 13;
			x ^= x >> 7;
			x ^= x << 17;
			p[i] = (u8)x;
		}
	}
}

void util_rand_hex(char *out, int nchars)
{
	static const char H[] = "0123456789abcdef";
	u8 b[64];
	int nb = (nchars + 1) / 2;
	if (nb > (int)sizeof b)
		nb = sizeof b;
	util_rand_bytes(b, nb);
	for (int i = 0; i < nchars; i++)
		out[i] = H[(b[i / 2] >> ((i & 1) ? 0 : 4)) & 15];
	out[nchars] = 0;
}

size_t util_strlcpy(char *dst, const char *src, size_t n)
{
	size_t l = strlen(src);
	if (n) {
		size_t c = l < n - 1 ? l : n - 1;
		memcpy(dst, src, c);
		dst[c] = 0;
	}
	return l;
}

static int hexv(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

int util_url_decode(char *s)
{
	char *o = s;
	for (; *s; s++) {
		if (*s == '%') {
			int a = hexv(s[1]), b = a < 0 ? -1 : hexv(s[2]);
			if (b < 0)
				return -1;
			*o++ = (char)(a * 16 + b);
			s += 2;
		} else if (*s == '+') {
			*o++ = ' ';
		} else {
			*o++ = *s;
		}
	}
	*o = 0;
	return 0;
}

void util_utf16_to_utf8(char *out, size_t n, const u16 *in, size_t max_in)
{
	size_t o = 0;
	for (size_t i = 0; i < max_in && in[i]; i++) {
		u32 c = in[i];
		if (c >= 0xD800 && c < 0xDC00 && i + 1 < max_in && in[i + 1] >= 0xDC00 && in[i + 1] < 0xE000) {
			c = 0x10000 + ((c - 0xD800) << 10) + (in[i + 1] - 0xDC00);
			i++;
		}
		u8 b[4];
		int k;
		if (c < 0x80) {
			b[0] = c;
			k = 1;
		} else if (c < 0x800) {
			b[0] = 0xC0 | (c >> 6);
			b[1] = 0x80 | (c & 63);
			k = 2;
		} else if (c < 0x10000) {
			b[0] = 0xE0 | (c >> 12);
			b[1] = 0x80 | ((c >> 6) & 63);
			b[2] = 0x80 | (c & 63);
			k = 3;
		} else {
			b[0] = 0xF0 | (c >> 18);
			b[1] = 0x80 | ((c >> 12) & 63);
			b[2] = 0x80 | ((c >> 6) & 63);
			b[3] = 0x80 | (c & 63);
			k = 4;
		}
		if (o + k >= n)
			break;
		memcpy(out + o, b, k);
		o += k;
	}
	if (n)
		out[o < n ? o : n - 1] = 0;
}

bool util_utf8_valid(const char *s)
{
	const u8 *p = (const u8 *)s;
	while (*p) {
		int k;
		if (*p < 0x80)
			k = 0;
		else if ((*p & 0xE0) == 0xC0)
			k = 1;
		else if ((*p & 0xF0) == 0xE0)
			k = 2;
		else if ((*p & 0xF8) == 0xF0)
			k = 3;
		else
			return false;
		p++;
		while (k--) {
			if ((*p & 0xC0) != 0x80)
				return false;
			p++;
		}
	}
	return true;
}

static LightLock log_lock;
static bool log_init;

void util_log(const char *fmt, ...)
{
	if (!log_init) {
		LightLock_Init(&log_lock);
		log_init = true;
	}
	LightLock_Lock(&log_lock);
	FILE *f = fopen(LOG_PATH, "a");
	if (f) {
		/* el registro no crece sin límite */
		fseek(f, 0, SEEK_END);
		if (ftell(f) > 256 * 1024) {
			fclose(f);
			f = fopen(LOG_PATH, "w");
		}
	}
	if (f) {
		char t[16];
		util_fmt_hm(t, sizeof t, util_unix_now());
		fprintf(f, "[%s %llu] ", t, (unsigned long long)util_ms());
		va_list ap;
		va_start(ap, fmt);
		vfprintf(f, fmt, ap);
		va_end(ap);
		fputc('\n', f);
		fclose(f);
	}
	LightLock_Unlock(&log_lock);
}

size_t util_b64_decode(const char *in, size_t n, u8 *out)
{
	size_t o = 0;
	unsigned v = 0;
	int bits = 0;
	for (size_t i = 0; i < n; i++) {
		char c = in[i];
		int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : (c == '+' || c == '-') ? 62 : (c == '/' || c == '_') ? 63 : -1;
		if (d < 0) {
			if (c == '=')
				break;
			continue; // espacios, saltos de línea, %0A…
		}
		v = (v << 6) | (unsigned)d;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out[o++] = (u8)(v >> bits);
		}
	}
	return o;
}

static char CLIP[1024];
void clip_set_text(const char *s)
{
	util_strlcpy(CLIP, s ? s : "", sizeof CLIP);
}
const char *clip_text(void)
{
	return CLIP;
}

/* ---------------------------------------------------------------- vigilante de la interfaz */

volatile const char *g_where = "inicio";
volatile bool g_wd_pause;
volatile u32 g_frames;
static Thread wd_thr;
static volatile bool wd_quit;
extern int g_app_now; /* (main.c) la app abierta, para el registro */

static void wd_thread(void *arg)
{
	(void)arg;
	u32 last = g_frames;
	u64 t0 = util_ms(), worst = 0;
	bool stuck = false;
	const char *where = "";
	while (!wd_quit) {
		svcSleepThread(100000000ull);
		u32 f = g_frames;
		u64 now = util_ms();
		if (f != last || g_wd_pause) {
			if (stuck) {
				util_log("interfaz: vuelve tras %llu ms (estaba en %s, app %d)", (unsigned long long)(now - t0), where, g_app_now);
				if (now - t0 > worst)
					worst = now - t0;
			}
			stuck = false, last = f, t0 = now;
			continue;
		}
		if (!stuck && now - t0 >= 500) {
			stuck = true;
			where = (const char *)g_where;
			util_log("interfaz: parada desde hace %llu ms en %s (app %d)", (unsigned long long)(now - t0), where, g_app_now);
		}
	}
}

void wd_start(void)
{
	if (wd_thr)
		return;
	wd_quit = false;
	wd_thr = threadCreate(wd_thread, NULL, 16 * 1024, 0x19, -2, false); /* por delante de todo: aunque la interfaz no suelte la CPU */
}

void wd_stop(void)
{
	if (!wd_thr)
		return;
	wd_quit = true;
	threadJoin(wd_thr, 1000000000ull);
	threadFree(wd_thr);
	wd_thr = NULL;
}

void util_sdpath(char *out, size_t n, const char *path)
{
	const char *c = strchr(path, ':'), *sl = strchr(path, '/');
	if (c && (!sl || c < sl))
		snprintf(out, n, "%s", path);
	else
		snprintf(out, n, "sdmc:%s", path);
}
