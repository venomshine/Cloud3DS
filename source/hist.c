/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "hist.h"
#include "app.h"
#include "util.h"
#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HIST_PATH APP_DIR "/historial.json"

static HistEnt *H;   /* HIST_MAX entradas, la 0 la más nueva */
static int n;
static u32 rev;
static LightLock lock;
static bool ready;

static void save_locked(void)
{
	cJSON *r = cJSON_CreateArray();
	for (int i = 0; i < n; i++) {
		cJSON *o = cJSON_CreateObject();
		cJSON_AddStringToObject(o, "url", H[i].url);
		cJSON_AddStringToObject(o, "name", H[i].name);
		cJSON_AddStringToObject(o, "host", H[i].host);
		cJSON_AddNumberToObject(o, "when", (double)H[i].when);
		cJSON_AddNumberToObject(o, "size", (double)H[i].size);
		cJSON_AddBoolToObject(o, "installed", H[i].installed);
		cJSON_AddItemToArray(r, o);
	}
	char *txt = cJSON_PrintUnformatted(r);
	cJSON_Delete(r);
	if (!txt)
		return;
	const char *tmp = HIST_PATH ".tmp"; /* escritura atómica: temporal y renombrar */
	FILE *f = fopen(tmp, "wb");
	if (f) {
		size_t l = strlen(txt);
		bool ok = fwrite(txt, 1, l, f) == l;
		ok = fclose(f) == 0 && ok;
		if (ok) {
			remove(HIST_PATH);
			rename(tmp, HIST_PATH);
		}
	}
	free(txt);
}

static const char *jstr(const cJSON *o, const char *k)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsString(v) ? v->valuestring : "";
}

void hist_init(void)
{
	if (ready)
		return;
	LightLock_Init(&lock);
	H = calloc(HIST_MAX, sizeof *H);
	ready = H != NULL;
	if (!ready)
		return;
	FILE *f = fopen(HIST_PATH, "rb");
	if (!f)
		return;
	fseek(f, 0, SEEK_END);
	long l = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *b = l > 0 && l < 1024 * 1024 ? malloc(l + 1) : NULL;
	if (b && fread(b, 1, l, f) == (size_t)l) {
		b[l] = 0;
		cJSON *r = cJSON_Parse(b);
		const cJSON *o;
		cJSON_ArrayForEach(o, r)
		{
			if (n >= HIST_MAX || !jstr(o, "url")[0])
				continue;
			HistEnt *e = &H[n++];
			util_strlcpy(e->url, jstr(o, "url"), sizeof e->url);
			util_strlcpy(e->name, jstr(o, "name"), sizeof e->name);
			util_strlcpy(e->host, jstr(o, "host"), sizeof e->host);
			const cJSON *w = cJSON_GetObjectItemCaseSensitive(o, "when"), *s = cJSON_GetObjectItemCaseSensitive(o, "size");
			e->when = cJSON_IsNumber(w) ? (u64)w->valuedouble : 0;
			e->size = cJSON_IsNumber(s) ? (u64)s->valuedouble : 0;
			e->installed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "installed"));
		}
		cJSON_Delete(r);
	}
	free(b);
	fclose(f);
}

void hist_add(const char *url, const char *name, const char *host, u64 size, bool installed)
{
	if (!ready || !url || strncmp(url, "http", 4))
		return;
	LightLock_Lock(&lock);
	int at = -1;
	for (int i = 0; i < n; i++)
		if (!strcmp(H[i].url, url)) {
			at = i;
			break;
		}
	if (at < 0) /* uno nuevo: se aparta el más viejo si no cabe */
		at = n < HIST_MAX ? n++ : HIST_MAX - 1;
	memmove(&H[1], &H[0], at * sizeof *H);
	HistEnt *e = &H[0];
	memset(e, 0, sizeof *e);
	util_strlcpy(e->url, url, sizeof e->url);
	util_strlcpy(e->name, name && name[0] ? name : url, sizeof e->name);
	util_strlcpy(e->host, host ? host : "", sizeof e->host);
	e->when = util_unix_now();
	e->size = size;
	e->installed = installed;
	rev++;
	save_locked();
	LightLock_Unlock(&lock);
}

int hist_count(void)
{
	return ready ? n : 0;
}

u32 hist_rev(void)
{
	return rev;
}

bool hist_get(int i, HistEnt *out)
{
	if (!ready)
		return false;
	LightLock_Lock(&lock);
	bool ok = i >= 0 && i < n;
	if (ok)
		*out = H[i];
	LightLock_Unlock(&lock);
	return ok;
}

void hist_del(int i)
{
	if (!ready)
		return;
	LightLock_Lock(&lock);
	if (i >= 0 && i < n) {
		memmove(&H[i], &H[i + 1], (n - i - 1) * sizeof *H);
		n--;
		rev++;
		save_locked();
	}
	LightLock_Unlock(&lock);
}

void hist_clear(void)
{
	if (!ready)
		return;
	LightLock_Lock(&lock);
	n = 0;
	rev++;
	remove(HIST_PATH);
	LightLock_Unlock(&lock);
}
