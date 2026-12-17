/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "news.h"

#include <stdio.h>
#include <string.h>

#include "dl.h"
#include "i18n.h"
#include "share.h"
#include "state.h"
#include "update.h"
#include "util.h"

#define NW_TICK_NS  3000000000ull         /* mira cada 3 segundos */
#define NW_UPD_MS   (6ull * 3600 * 1000)  /* buscar actualizaciones cada 6 horas */
#define NW_SEEN_MAX 16

static struct {
	Thread thr;
	LightEvent ev;
	volatile bool quit;
	// descargas: cómo estaba cada una la vuelta anterior
	struct { u32 id; int st; } prev[DL_MAX];
	int pn;
	bool primed;
	// compartir: lo recibido y las solicitudes ya avisadas
	u32 rrev;
	int rst;
	bool rprimed;
	int seen[NW_SEEN_MAX], ns;
	u64 upd_at; // cuándo se buscó la última vez
} N;

static bool want(int kind)
{
	state_lock();
	bool on = G.nw_home && (G.nw_mask & kind);
	state_unlock();
	return on;
}

static LightLock nlock = 1; // (newsInit y newsExit no aguantan dos hilos a la vez)

// la campanita de la web: los mismos avisos que la de la app
static LightLock flock = 1;
static NewsItem F[NF_MAX];
static int fn, fhead; // fhead: dónde va el siguiente
static u32 fnext, frev;

void news_feed_add(int src, const char *title, const char *body)
{
	LightLock_Lock(&flock);
	NewsItem *x = &F[fhead];
	memset(x, 0, sizeof *x);
	x->id = ++fnext, x->src = src, x->at = util_unix_now();
	util_strlcpy(x->title, title ? title : "", sizeof x->title);
	util_strlcpy(x->body, body ? body : "", sizeof x->body);
	fhead = (fhead + 1) % NF_MAX;
	if (fn < NF_MAX)
		fn++;
	frev++;
	LightLock_Unlock(&flock);
}

u32 news_feed_rev(void)
{
	LightLock_Lock(&flock);
	u32 r = frev;
	LightLock_Unlock(&flock);
	return r;
}

int news_feed_list(NewsItem *out, int max)
{
	LightLock_Lock(&flock);
	int n = fn < max ? fn : max;
	for (int i = 0; i < n; i++)
		out[i] = F[(fhead - 1 - i + NF_MAX * 2) % NF_MAX];
	LightLock_Unlock(&flock);
	return n;
}

// a las Notificaciones de la consola (el título, como mucho 32 caracteres)
void news_post(const char *title, const char *msg)
{
	LightLock_Lock(&nlock);
	if (R_FAILED(newsInit())) {
		LightLock_Unlock(&nlock);
		return;
	}
	u16 t16[33], m16[300];
	ssize_t tl = utf8_to_utf16(t16, (const u8 *)title, 32), ml = utf8_to_utf16(m16, (const u8 *)(msg ? msg : ""), 299);
	if (tl > 0) {
		if (ml < 0)
			ml = 0;
		t16[tl] = 0, m16[ml] = 0;
		Result r = NEWS_AddNotification(t16, (u32)tl, m16, (u32)ml, NULL, 0, false);
		util_log("news: %s (%08lX)", title, (unsigned long)r);
	}
	newsExit();
	LightLock_Unlock(&nlock);
}
#define post news_post

static void tick_dl(void)
{
	static DlItem it[DL_MAX];
	int n = dl_list(it, DL_MAX);
	for (int i = 0; i < n && N.primed; i++) {
		int was = -1;
		for (int k = 0; k < N.pn; k++)
			if (N.prev[k].id == it[i].id)
				was = N.prev[k].st;
		if (was != DL_RUN || it[i].st == was || !want(NW_DL))
			continue;
		const char *nm = it[i].name[0] ? it[i].name : it[i].host;
		char b[200], sz[24];
		if (it[i].st == DL_DONE && !it[i].installed && !(it[i].after_done && (it[i].after & DLA_INSTALL))) {
			bool ok = !it[i].err[0] && it[i].hash_ok != 0;
			util_fmt_size(sz, sizeof sz, it[i].total ? it[i].total : it[i].done);
			snprintf(b, sizeof b, "%s · %s", nm, sz);
			post(ok ? _("Descarga terminada") : _("La comprobación no coincide"), b);
		} else if (it[i].st == DL_FAIL && !(it[i].tries < DL_RETRIES && (!strcmp(it[i].err, "offline") || !strcmp(it[i].err, "net"))))
			post(_("No se pudo descargar"), nm);
	}
	N.pn = 0;
	for (int i = 0; i < n && N.pn < DL_MAX; i++)
		N.prev[N.pn].id = it[i].id, N.prev[N.pn++].st = it[i].st;
	N.primed = true;
}

static bool seen(int rid)
{
	for (int i = 0; i < N.ns; i++)
		if (N.seen[i] == rid)
			return true;
	if (N.ns == NW_SEEN_MAX)
		memmove(N.seen, N.seen + 1, (NW_SEEN_MAX - 1) * sizeof N.seen[0]), N.ns--;
	N.seen[N.ns++] = rid;
	return false;
}

static void tick_share(void)
{
	ShareXfer x;
	share_recv_state(&x);
	if (x.rev != N.rrev || x.st != N.rst) {
		if (N.rprimed && want(NW_SHARE)) {
			char m[96];
			if (x.st == SF_DONE) {
				char b[96];
				snprintf(m, sizeof m, _("Recibido de %s"), x.who);
				snprintf(b, sizeof b, _("Está en %s"), SHARE_RECV_DIR);
				post(m, b);
			} else if (x.st == SF_NOSPACE)
				post(_("No hay espacio en la SD para recibirlo"), x.who);
			else if (x.st == SF_FAIL)
				snprintf(m, sizeof m, _("No se pudo recibir de %s"), x.who), post(m, NULL);
		}
		N.rrev = x.rev, N.rst = x.st;
	}
	N.rprimed = true;
	SharePrompt sp[4];
	int n = share_pending(sp, 4);
	for (int i = 0; i < n; i++) {
		if (seen(sp[i].rid) || !want(NW_REQ))
			continue;
		char t[96], m[160];
		if (sp[i].kind == SP_PAIR)
			snprintf(t, sizeof t, _("«%s» quiere vincularse"), sp[i].who);
		else if (sp[i].kind == SP_FILES)
			snprintf(t, sizeof t, sp[i].count == 1 ? _("«%s» te envía 1 elemento") : _("«%s» te envía %d elementos"), sp[i].who, sp[i].count);
		else
			snprintf(t, sizeof t, _("«%s» solicita una app"), sp[i].who);
		if (sp[i].kind == SP_SEND)
			snprintf(m, sizeof m, _("Solicita «%s». Vuelve a i3DS antes de 2 minutos para responder."), sp[i].item);
		else
			snprintf(m, sizeof m, "%s", _("Vuelve a i3DS antes de 2 minutos para responder."));
		post(t, m);
	}
}

static void tick_upd(void)
{
	UpdInfo u;
	upd_get(&u);
	bool sixh;
	state_lock();
	sixh = G.upd_6h;
	state_unlock();
	u64 now = util_ms();
	if (u.st == UPD_CHECKING)
		N.upd_at = now;
	else if (sixh && now - N.upd_at >= NW_UPD_MS && (u.st == UPD_IDLE || u.st == UPD_LATEST || u.st == UPD_ERROR)) {
		N.upd_at = now;
		upd_check();
	}
	if (u.st != UPD_AVAILABLE || !u.latest[0])
		return;
	state_lock();
	bool same = !strcmp(G.nw_ver, u.latest);
	if (!same) {
		util_strlcpy(G.nw_ver, u.latest, sizeof G.nw_ver);
		G.dirty_cfg = true;
	}
	state_unlock();
	if (same || !want(NW_UPD))
		return;
	char t[64];
	snprintf(t, sizeof t, _("i3DS %s ya está disponible"), u.latest);
	post(t, _("Instálala desde Ajustes → Actualizaciones."));
}

static void news_thread(void *arg)
{
	(void)arg;
	N.upd_at = util_ms(); // (al abrir ya se busca, si está activado)
	while (!N.quit) {
		tick_dl();
		tick_share();
		tick_upd();
		LightEvent_WaitTimeout(&N.ev, NW_TICK_NS);
	}
}

void news_init(void)
{
	if (N.thr)
		return;
	LightEvent_Init(&N.ev, RESET_ONESHOT);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	N.thr = threadCreate(news_thread, NULL, 16 * 1024, prio + 2, -2, false);
}

void news_exit(void)
{
	if (!N.thr)
		return;
	N.quit = true;
	LightEvent_Signal(&N.ev);
	threadJoin(N.thr, 2000000000ull);
	threadFree(N.thr);
	N.thr = NULL;
}
