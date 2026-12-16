/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "wx.h"
#include "cJSON.h"
#include "dl.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WX_EVERY (15 * 60 * 1000ull) // cada cuánto se vuelve a pedir
#define WX_RETRY (60 * 1000ull)      // si falló, cuándo se prueba otra vez
#define WX_STALE (60 * 60 * 1000ull) // más viejo que esto, no se enseña

static struct {
	LightLock lock;
	bool init, busy, done;
	Thread thr;
	WxInfo info;
	u64 at, tried;            // cuándo llegó y cuándo se pidió
	bool geo;                 // el sitio ya se sabe (se pregunta una vez por sesión)
	char city[48];
	double lat, lon;
} W;

typedef struct {
	char *p;
	size_t n, cap;
} Buf;

static size_t wr(char *d, size_t sz, size_t nm, void *u)
{
	Buf *b = u;
	size_t k = sz * nm;
	if (b->n + k + 1 > 64 * 1024)
		return 0;
	if (b->n + k + 1 > b->cap) {
		size_t c = b->cap ? b->cap * 2 : 8 * 1024;
		while (c < b->n + k + 1)
			c *= 2;
		char *q = realloc(b->p, c);
		if (!q)
			return 0;
		b->p = q, b->cap = c;
	}
	memcpy(b->p + b->n, d, k);
	b->n += k;
	b->p[b->n] = 0;
	return k;
}

// GET a memoria (datos públicos: sin comprobar el certificado, como SoundCloud); NULL si no llegó
static cJSON *get_json(const char *url)
{
	Buf b = {0};
	long code = 0;
	dl_set_thread_noverify(true);
	int r = dl_fetch(url, "application/json", wr, NULL, &b, &code);
	if (r != DLF_OK || !b.n) {
		free(b.p);
		b = (Buf){0};
		code = 0;
		r = dl_fetch_curl(url, "application/json", wr, &b, &code);
	}
	cJSON *j = r == DLF_OK && code < 300 && b.p ? cJSON_Parse(b.p) : NULL;
	free(b.p);
	return j;
}

static double num(const cJSON *o, const char *k, double def)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsNumber(v) ? v->valuedouble : def;
}

static bool locate(void)
{
	// ip-api.com (sin clave) y, si no responde, ipwho.is
	cJSON *j = get_json("http://ip-api.com/json/?fields=status,city,lat,lon");
	const cJSON *c = j ? cJSON_GetObjectItemCaseSensitive(j, "city") : NULL;
	if (!cJSON_IsString(c)) {
		cJSON_Delete(j);
		j = get_json("https://ipwho.is/?fields=success,city,latitude,longitude");
		c = j ? cJSON_GetObjectItemCaseSensitive(j, "city") : NULL;
		if (!cJSON_IsString(c)) {
			cJSON_Delete(j);
			return false;
		}
		W.lat = num(j, "latitude", 0), W.lon = num(j, "longitude", 0);
	} else
		W.lat = num(j, "lat", 0), W.lon = num(j, "lon", 0);
	util_strlcpy(W.city, c->valuestring, sizeof W.city);
	cJSON_Delete(j);
	return true;
}

static int kind_of(int code)
{
	if (code <= 1) return WX_CLEAR;
	if (code == 2) return WX_PARTLY;
	if (code == 3) return WX_CLOUD;
	if (code == 45 || code == 48) return WX_FOG;
	if (code >= 51 && code <= 57) return WX_DRIZZLE;
	if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
	if (code >= 95) return WX_STORM;
	return WX_RAIN; // (61-67, 80-82)
}

static void thread_main(void *arg)
{
	(void)arg;
	bool ok = W.geo || locate();
	WxInfo in = {0};
	if (ok) {
		W.geo = true;
		char url[256];
		snprintf(url, sizeof url,
		         "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code,is_day"
		         "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=1",
		         W.lat, W.lon);
		cJSON *j = get_json(url);
		const cJSON *cur = j ? cJSON_GetObjectItemCaseSensitive(j, "current") : NULL;
		const cJSON *day = j ? cJSON_GetObjectItemCaseSensitive(j, "daily") : NULL;
		const cJSON *mx = day ? cJSON_GetObjectItemCaseSensitive(day, "temperature_2m_max") : NULL;
		const cJSON *mn = day ? cJSON_GetObjectItemCaseSensitive(day, "temperature_2m_min") : NULL;
		if (cJSON_IsObject(cur) && cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(cur, "temperature_2m"))) {
			in.ok = true;
			util_strlcpy(in.city, W.city, sizeof in.city);
			in.temp = num(cur, "temperature_2m", 0);
			in.code = (int)num(cur, "weather_code", 0);
			in.kind = kind_of(in.code);
			in.day = num(cur, "is_day", 1) != 0;
			in.tmax = cJSON_IsArray(mx) && cJSON_IsNumber(cJSON_GetArrayItem(mx, 0)) ? cJSON_GetArrayItem(mx, 0)->valuedouble : in.temp;
			in.tmin = cJSON_IsArray(mn) && cJSON_IsNumber(cJSON_GetArrayItem(mn, 0)) ? cJSON_GetArrayItem(mn, 0)->valuedouble : in.temp;
		}
		cJSON_Delete(j);
	}
	LightLock_Lock(&W.lock);
	if (in.ok) {
		in.rev = W.info.rev + 1;
		W.info = in;
		W.at = util_ms();
	}
	W.done = true;
	LightLock_Unlock(&W.lock);
}

static void reap(void)
{
	if (W.busy && W.done) {
		threadJoin(W.thr, U64_MAX);
		threadFree(W.thr);
		W.busy = W.done = false;
	}
}

void wx_want(void)
{
	if (!W.init)
		LightLock_Init(&W.lock), W.init = true;
	reap();
	u64 now = util_ms();
	if (W.busy || !util_ip())
		return;
	if (W.at && now - W.at < WX_EVERY)
		return;
	if (W.tried && now - W.tried < WX_RETRY)
		return;
	W.tried = now;
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	W.done = false;
	W.thr = threadCreate(thread_main, NULL, 32 * 1024, prio + 2, -2, false);
	W.busy = W.thr != NULL;
}

void wx_get(WxInfo *out)
{
	if (!W.init) {
		memset(out, 0, sizeof *out);
		return;
	}
	LightLock_Lock(&W.lock);
	*out = W.info;
	if (!W.at || util_ms() - W.at > WX_STALE)
		out->ok = false;
	LightLock_Unlock(&W.lock);
	if (!util_ip())
		out->ok = false;
}

void wx_exit(void)
{
	if (W.busy) {
		threadJoin(W.thr, U64_MAX);
		threadFree(W.thr);
		W.busy = false;
	}
}
