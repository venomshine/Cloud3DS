/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "share.h"
#include "ciabuild.h"
#include "cJSON.h"
#include "dl.h"
#include "install.h"
#include "fsx.h"
#include "state.h"
#include "titles.h"
#include "util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define SH_FILE APP_DIR "/compartir.json"
#define SH_REQS 16
#define SH_HIDE 64

enum { J_NONE, J_DISCOVER, J_PAIR, J_CATALOG, J_REQ, J_MINE };
#define SH_BUILD_DIR "/3ds/i3DS/compartir" /* los instaladores armados de apps instaladas, hasta que se terminan de bajar */
#define SH_BUILD_KEEP (2 * 60 * 60 * 1000ull) /* (o hasta 2 horas, si la otra consola no lo llega a bajar) */

typedef struct {
	int rid, kind; // SP_PAIR o SP_SEND
	int st;        // 0 esperando, 1 aceptado (listo para enviar), 2 rechazado, 3 aceptado y armándose su CIA, 4 no se pudo armar
	u64 t;
	// vincular: quién y lo que trae
	char pid[17], pname[48], code[8], tok_theirs[33], tok_mine[33];
	u32 ip;
	int port;
	// enviar: a quién y qué
	int peer;
	char path[256], name[64];
	u64 size, tid; // tid: una app instalada (se arma su CIA al aceptarlo)
	bool asked;    // (ya se le preguntó a la consola)
	u32 hid;       // su entrada en el historial
	// archivos que ofrece (SP_FILES): su lote, cuántos son y, aceptado, cómo va su descarga
	char oid[17];
	int count, dirs, files, fst;
	u64 fdone;
	char fcur[64];
	volatile bool fcancel;
} Req;

static struct {
	LightLock lock;
	LightEvent ev;
	Thread thr;
	volatile bool quit;
	int sock;
	char id[17];
	SharePeer p[SHARE_PEERS];
	u64 seen[SHARE_PEERS];
	int np;
	u32 rev;
	// lo que piden otras (servidor)
	Req rq[SH_REQS];
	int nrq, next_rid;
	// lo que ofrece esta consola
	ShareItem *mine;
	int nmine;
	u64 mine_at;
	char hide[SH_HIDE][256];
	int nhide;
	// trabajos de la pantalla (en el hilo)
	struct { int type, peer, item; } job[8];
	int nj;
	// vincular
	int pair_peer, pair_st;
	char pair_code[8];
	volatile bool pair_cancel;
	// catálogo de otra consola
	ShareItem *cat;
	int ncat, cat_peer;
	bool cat_loading, cat_failed;
} S = {.sock = -1, .pair_peer = -1, .cat_peer = -1};

static void lock(void) { LightLock_Lock(&S.lock); }
static void unlock(void) { LightLock_Unlock(&S.lock); }

static u32 hist_add(const char *peer, bool out, int kind, const char *name, int count, int dirs, u64 size, int st, const char *path);
static void hist_set(u32 id, int st, const char *path);
static void recv_queue(Req *r);
// el id de una consola (con el cerrojo de Compartir tomado)
static const char *peer_id(int peer)
{
	return peer >= 0 && peer < S.np ? S.p[peer].id : "";
}

/* lo pedido a otras consolas que se está bajando: se sigue hasta que acaba (aunque se cierre su lista) */
static struct {
	u32 did, hid;
	u64 tid;
	u16 ver;
	int st;
	bool cia;
} TR[16];

/* enviar archivos (uno cada vez) */
#define SF_MAX 1000 /* archivos de un envío */

typedef struct {
	char rel[256]; // dentro de lo enviado: «Fotos/2026/a.png»
	char abs[300]; // en la SD
	u64 size;
} SendF;

static struct {
	Thread thr;
	LightEvent ev;
	ShareXfer x;
	char oid[17];
	char **sel; // lo elegido (rutas), hasta que el hilo lo recorre
	int nsel;
	SendF *f;
	int nf;
	volatile bool cancel;
	u32 hid;
} O;

/* recibirlos */
static struct {
	Thread thr;
	LightEvent ev;
	int q[8], nq;
	ShareXfer x;
	int rid;
	FILE *fp;
	volatile bool cancel;
} RV = {.rid = -1};

static void rand_hex(char *out, int n) // n caracteres hexadecimales
{
	u8 b[32];
	int k = n / 2;
	if (R_SUCCEEDED(psInit())) {
		PS_GenerateRandomBytes(b, k);
		psExit();
	} else
		for (int i = 0; i < k; i++)
			b[i] = (u8)(svcGetSystemTick() >> (i % 8) ^ rand());
	for (int i = 0; i < k; i++)
		sprintf(out + i * 2, "%02x", b[i]);
	out[n] = 0;
}

/* ---------------------------------------------------------------- guardar */

static void save(void)
{
	cJSON *j = cJSON_CreateObject(), *a = cJSON_CreateArray(), *h = cJSON_CreateArray();
	lock();
	cJSON_AddStringToObject(j, "id", S.id);
	for (int i = 0; i < S.np; i++) {
		const SharePeer *p = &S.p[i];
		if (!p->paired)
			continue;
		cJSON *e = cJSON_CreateObject();
		cJSON_AddStringToObject(e, "id", p->id);
		cJSON_AddStringToObject(e, "name", p->name);
		cJSON_AddNumberToObject(e, "ip", (double)p->ip);
		cJSON_AddNumberToObject(e, "port", p->port);
		cJSON_AddStringToObject(e, "out", p->tok_out);
		cJSON_AddStringToObject(e, "in", p->tok_in);
		cJSON_AddBoolToObject(e, "trusted", p->trusted);
		cJSON_AddItemToArray(a, e);
	}
	for (int i = 0; i < S.nhide; i++)
		cJSON_AddItemToArray(h, cJSON_CreateString(S.hide[i]));
	unlock();
	cJSON_AddItemToObject(j, "peers", a);
	cJSON_AddItemToObject(j, "hide", h);
	char *s = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	if (!s)
		return;
	FILE *f = fopen(SH_FILE ".tmp", "wb");
	if (f) {
		bool ok = fwrite(s, 1, strlen(s), f) == strlen(s);
		ok = fclose(f) == 0 && ok;
		if (ok) {
			remove(SH_FILE);
			rename(SH_FILE ".tmp", SH_FILE);
		}
	}
	free(s);
}

static void load(void)
{
	FILE *f = fopen(SH_FILE, "rb");
	char *b = NULL;
	if (f) {
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fseek(f, 0, SEEK_SET);
		b = sz > 0 && sz < 256 * 1024 ? malloc(sz + 1) : NULL;
		size_t n = b ? fread(b, 1, sz, f) : 0;
		if (b)
			b[n] = 0;
		fclose(f);
	}
	cJSON *j = b ? cJSON_Parse(b) : NULL;
	free(b);
	const cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id"), *a = cJSON_GetObjectItemCaseSensitive(j, "peers"),
	            *h = cJSON_GetObjectItemCaseSensitive(j, "hide"), *e;
	if (cJSON_IsString(id) && strlen(id->valuestring) == 16)
		util_strlcpy(S.id, id->valuestring, sizeof S.id);
	cJSON_ArrayForEach(e, a)
	{
		if (S.np >= SHARE_PEERS)
			break;
		SharePeer *p = &S.p[S.np];
		memset(p, 0, sizeof *p);
		const cJSON *pi = cJSON_GetObjectItemCaseSensitive(e, "id"), *pn = cJSON_GetObjectItemCaseSensitive(e, "name"),
		            *ip = cJSON_GetObjectItemCaseSensitive(e, "ip"), *po = cJSON_GetObjectItemCaseSensitive(e, "port"),
		            *to = cJSON_GetObjectItemCaseSensitive(e, "out"), *ti = cJSON_GetObjectItemCaseSensitive(e, "in"),
		            *tr = cJSON_GetObjectItemCaseSensitive(e, "trusted");
		if (!cJSON_IsString(pi) || !cJSON_IsString(to) || !cJSON_IsString(ti))
			continue;
		util_strlcpy(p->id, pi->valuestring, sizeof p->id);
		util_strlcpy(p->name, cJSON_IsString(pn) ? pn->valuestring : "3DS", sizeof p->name);
		p->ip = cJSON_IsNumber(ip) ? (u32)ip->valuedouble : 0;
		p->port = cJSON_IsNumber(po) ? po->valueint : 80;
		util_strlcpy(p->tok_out, to->valuestring, sizeof p->tok_out);
		util_strlcpy(p->tok_in, ti->valuestring, sizeof p->tok_in);
		p->trusted = cJSON_IsTrue(tr);
		p->paired = true;
		S.np++;
	}
	cJSON_ArrayForEach(e, h)
	{
		if (S.nhide < SH_HIDE && cJSON_IsString(e))
			util_strlcpy(S.hide[S.nhide++], e->valuestring, sizeof S.hide[0]);
	}
	cJSON_Delete(j);
	if (!S.id[0])
		rand_hex(S.id, 16);
}

/* ---------------------------------------------------------------- lo que se ofrece */

static bool rd(FILE *f, u64 off, void *b, size_t n)
{
	return fseek(f, (long)off, SEEK_SET) == 0 && fread(b, 1, n, f) == n;
}
static u32 le32(const u8 *b) { return b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24; }
static u32 be32(const u8 *b) { return (u32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static u64 align64(u64 x) { return (x + 63) & ~63ull; }

bool share_cia_homebrew(const char *path)
{
	char sp[300];
	snprintf(sp, sizeof sp, "sdmc:%s", path);
	FILE *f = fopen(sp, "rb");
	if (!f)
		return false;
	bool ok = false;
	u8 h[0x20];
	if (rd(f, 0, h, sizeof h)) {
		u32 hs = le32(h), cs = le32(h + 8), ts = le32(h + 12), ms = le32(h + 16);
		u64 tmd = align64(align64(align64(hs) + cs) + ts), con = align64(tmd + ms);
		u8 sig[4];
		if (hs == 0x2020 && rd(f, tmd, sig, 4)) {
			u32 st = be32(sig);
			u64 hdr = tmd + (st == 0x10004 || st == 0x10001 ? 0x140 : st == 0x10003 || st == 0x10000 ? 0x240 : 0x80);
			u8 th[0xC4], ch[0x30], nc[0x200];
			if (rd(f, hdr, th, sizeof th) && rd(f, hdr + 0xC4 + 0x900, ch, sizeof ch) && rd(f, con, nc, sizeof nc)) {
				u64 tid = (u64)be32(th + 0x4C) << 32 | be32(th + 0x50);
				u32 hi = (u32)(tid >> 32), uniq = ((u32)tid) >> 8;
				bool enc = (ch[7] & 1) != 0;                       // el contenido 0 (su tipo: 1 = cifrado con la clave del título)
				bool ncch = !memcmp(nc + 0x100, "NCCH", 4);
				bool nocrypto = ncch && (nc[0x18F] & 0x04);       // NCCH sin cifrar
				bool maker00 = ncch && nc[0x110] == '0' && nc[0x111] == '0'; // (el de makerom: el homebrew)
				ok = hi == 0x00040000 && !enc && nocrypto && (maker00 || (uniq >= 0xF0000 && uniq <= 0xFFFFF));
			}
		}
	}
	fclose(f);
	return ok;
}

static bool hidden_path(const char *p)
{
	for (int i = 0; i < S.nhide; i++)
		if (!strcmp(S.hide[i], p))
			return true;
	return false;
}

// lo que ofrece esta consola: sus apps homebrew instaladas (en el hilo de Compartir o en el del servidor, nunca en la interfaz)
static void refresh_mine(bool force)
{
	u64 now = util_ms();
	lock();
	bool fresh = !force && S.mine && now - S.mine_at < 30000;
	unlock();
	if (fresh)
		return;
	CbTitle *t = NULL;
	int nt = cb_list(&t);
	ShareItem *out = malloc(sizeof(ShareItem) * SHARE_ITEMS);
	if (!out) {
		free(t);
		return;
	}
	int n = 0;
	for (int i = 0; i < nt && n < SHARE_ITEMS; i++) {
		ShareItem *it = &out[n];
		memset(it, 0, sizeof *it);
		snprintf(it->path, sizeof it->path, "@t%016llX", (unsigned long long)t[i].tid);
		util_strlcpy(it->name, t[i].name, sizeof it->name);
		util_strlcpy(it->author, t[i].author, sizeof it->author);
		it->kind = SK_TITLE, it->size = t[i].size;
		it->tid = t[i].tid, it->ver = t[i].version;
		it->has_icon = t[i].has_icon;
		memcpy(it->icon, t[i].icon, sizeof it->icon);
		it->hidden = hidden_path(it->path);
		it->id = n++;
	}
	free(t);
	lock();
	free(S.mine);
	S.mine = out, S.nmine = n, S.mine_at = now;
	S.rev++;
	unlock();
}

/* ---------------------------------------------------------------- red */

static void peer_seen(const char *id, const char *name, u32 ip, int port)
{
	if (!id[0] || !strcmp(id, S.id))
		return;
	lock();
	int i = 0;
	while (i < S.np && strcmp(S.p[i].id, id))
		i++;
	if (i == S.np && S.np < SHARE_PEERS) {
		memset(&S.p[i], 0, sizeof S.p[i]);
		util_strlcpy(S.p[i].id, id, sizeof S.p[i].id);
		S.np++;
	}
	if (i < S.np) {
		SharePeer *p = &S.p[i];
		if (name && name[0])
			util_strlcpy(p->name, name, sizeof p->name);
		p->ip = ip, p->port = port ? port : 80, p->online = true;
		S.seen[i] = util_ms();
		S.rev++;
	}
	unlock();
}

static void udp_send(u32 ip, const char *msg)
{
	if (S.sock < 0)
		return;
	struct sockaddr_in a = {0};
	a.sin_family = AF_INET;
	a.sin_port = htons(SHARE_PORT);
	a.sin_addr.s_addr = ip;
	sendto(S.sock, msg, strlen(msg), 0, (struct sockaddr *)&a, sizeof a);
}

static void hello_msg(char *out, size_t n, char kind)
{
	state_lock();
	char nm[48];
	util_strlcpy(nm, G.console, sizeof nm);
	int port = G.port;
	state_unlock();
	cJSON *j = cJSON_CreateObject();
	cJSON_AddStringToObject(j, "id", S.id);
	cJSON_AddStringToObject(j, "name", nm);
	cJSON_AddNumberToObject(j, "port", port);
	char *s = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	snprintf(out, n, "C3DS%c%s", kind, s ? s : "{}");
	free(s);
}

static void udp_read(void)
{
	char b[512];
	struct sockaddr_in from;
	socklen_t fl = sizeof from;
	int len = recvfrom(S.sock, b, sizeof b - 1, 0, (struct sockaddr *)&from, &fl);
	if (len < 5 || memcmp(b, "C3DS", 4))
		return;
	b[len] = 0;
	cJSON *j = cJSON_Parse(b + 5);
	const cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id"), *nm = cJSON_GetObjectItemCaseSensitive(j, "name"),
	            *po = cJSON_GetObjectItemCaseSensitive(j, "port");
	if (cJSON_IsString(id) && strcmp(id->valuestring, S.id)) {
		peer_seen(id->valuestring, cJSON_IsString(nm) ? nm->valuestring : "", from.sin_addr.s_addr, cJSON_IsNumber(po) ? po->valueint : 80);
		if (b[4] == '?') { // nos buscan: contestamos a quien preguntó
			char m[256];
			hello_msg(m, sizeof m, '!');
			udp_send(from.sin_addr.s_addr, m);
		}
	}
	cJSON_Delete(j);
}

static void open_sock(void)
{
	if (S.sock >= 0 || !util_ip())
		return;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		return;
	int one = 1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	struct sockaddr_in a = {0};
	a.sin_family = AF_INET;
	a.sin_port = htons(SHARE_PORT);
	a.sin_addr.s_addr = INADDR_ANY;
	if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) {
		closesocket(s);
		util_log("compartir: no se pudo abrir el puerto %d (%d)", SHARE_PORT, errno);
		return;
	}
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	S.sock = s;
}

typedef struct {
	char *p;
	size_t n, max;
} Mem;
static size_t mem_cb(char *d, size_t s, size_t m, void *u)
{
	Mem *b = u;
	size_t k = s * m;
	if (b->n + k + 1 > b->max)
		return 0;
	char *np = realloc(b->p, b->n + k + 1);
	if (!np)
		return 0;
	b->p = np;
	memcpy(b->p + b->n, d, k);
	b->n += k;
	b->p[b->n] = 0;
	return k;
}

// petición a otra consola: /api/share/<what>?<query>; la respuesta (JSON o lo que sea) en out
static int peer_http(const SharePeer *p, int method, const char *what, const char *query, Mem *out, long *code)
{
	char url[700];
	struct in_addr ia = {p->ip};
	snprintf(url, sizeof url, "http://%s:%d/api/share/%s%s%s", inet_ntoa(ia), p->port ? p->port : 80, what, query && query[0] ? "?" : "", query ? query : "");
	const char *H[] = {"Content-Type: application/json", NULL};
	*code = 0;
	bool post = method == HTTPC_METHOD_POST; // (con un cuerpo mínimo: sin cuerpo, el servicio HTTP del sistema no manda el POST)
	return dl_request(method, url, post ? H : H + 1, post ? "{}" : NULL, post ? 2 : 0, mem_cb, out, code);
}

static void pct(const char *in, char *out, size_t n)
{
	size_t o = 0;
	for (const u8 *s = (const u8 *)in; *s && o + 4 < n; s++) {
		if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr("-_.~", *s))
			out[o++] = (char)*s;
		else
			o += snprintf(out + o, n - o, "%%%02X", *s);
	}
	out[o] = 0;
}

/* ---------------------------------------------------------------- trabajos */

static void do_discover(void)
{
	open_sock();
	if (S.sock < 0)
		return;
	char m[256];
	hello_msg(m, sizeof m, '?');
	udp_send(0xFFFFFFFF, m); // a toda la red
	u32 me = util_ip();
	udp_send((me & 0x00FFFFFF) | 0xFF000000, m); // (y a la de /24, por si la difusión general no sale)
	lock();
	u32 ips[SHARE_PEERS];
	int n = 0;
	for (int i = 0; i < S.np; i++)
		if (S.p[i].ip)
			ips[n++] = S.p[i].ip;
	unlock();
	for (int i = 0; i < n; i++) // las ya conocidas, directamente
		udp_send(ips[i], m);
}

static void do_pair(int peer)
{
	SharePeer p;
	char mine[33];
	rand_hex(mine, 32); // con el que entrará ella aquí
	lock();
	bool ok = peer >= 0 && peer < S.np;
	if (ok)
		p = S.p[peer];
	char code[8];
	util_strlcpy(code, S.pair_code, sizeof code);
	unlock();
	if (!ok)
		return;
	state_lock();
	char nm[48], q[400], enm[150];
	util_strlcpy(nm, G.console, sizeof nm);
	int port = G.port;
	state_unlock();
	pct(nm, enm, sizeof enm);
	snprintf(q, sizeof q, "from=%s&name=%s&code=%s&tok=%s&port=%d", S.id, enm, code, mine, port);
	Mem m = {NULL, 0, 4096};
	long hc;
	int st = 4;
	if (peer_http(&p, HTTPC_METHOD_POST, "pair", q, &m, &hc) == DLF_OK && hc == 200 && m.p) {
		cJSON *j = cJSON_Parse(m.p);
		const cJSON *r = cJSON_GetObjectItemCaseSensitive(j, "rid");
		int rid = cJSON_IsNumber(r) ? r->valueint : -1;
		cJSON_Delete(j);
		for (int k = 0; rid >= 0 && k < 120 && !S.pair_cancel && !S.quit; k++) { // hasta 2 minutos a que la acepten
			svcSleepThread(1000000000ll);
			char q2[64];
			snprintf(q2, sizeof q2, "rid=%d", rid);
			free(m.p), m.p = NULL, m.n = 0;
			if (peer_http(&p, HTTPC_METHOD_GET, "pair_st", q2, &m, &hc) != DLF_OK || hc != 200 || !m.p)
				continue;
			cJSON *s = cJSON_Parse(m.p);
			const cJSON *ss = cJSON_GetObjectItemCaseSensitive(s, "st"), *tk = cJSON_GetObjectItemCaseSensitive(s, "tok");
			int v = cJSON_IsNumber(ss) ? ss->valueint : -1;
			if (v == 1 && cJSON_IsString(tk)) {
				lock();
				if (peer < S.np && !strcmp(S.p[peer].id, p.id)) {
					util_strlcpy(S.p[peer].tok_out, tk->valuestring, sizeof S.p[peer].tok_out);
					util_strlcpy(S.p[peer].tok_in, mine, sizeof S.p[peer].tok_in);
					S.p[peer].paired = true;
				}
				unlock();
				st = 2;
			} else if (v == 2 || v < 0)
				st = 3;
			cJSON_Delete(s);
			if (v != 0)
				break;
		}
		if (S.pair_cancel)
			st = 0;
	}
	free(m.p);
	lock();
	S.pair_st = st;
	S.rev++;
	unlock();
	if (st == 2)
		save();
}

static void do_catalog(int peer)
{
	SharePeer p;
	lock();
	bool ok = peer >= 0 && peer < S.np && S.p[peer].paired;
	if (ok)
		p = S.p[peer];
	unlock();
	ShareItem *out = ok ? malloc(sizeof(ShareItem) * SHARE_ITEMS) : NULL;
	int n = 0;
	char q[64];
	snprintf(q, sizeof q, "t=%s", p.tok_out);
	Mem m = {NULL, 0, 256 * 1024};
	long hc;
	ok = out && peer_http(&p, HTTPC_METHOD_GET, "catalog", q, &m, &hc) == DLF_OK && hc == 200 && m.p;
	if (ok) {
		cJSON *j = cJSON_Parse(m.p), *e;
		cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "items"))
		{
			if (n >= SHARE_ITEMS)
				break;
			ShareItem *it = &out[n];
			memset(it, 0, sizeof *it);
			const cJSON *i = cJSON_GetObjectItemCaseSensitive(e, "i"), *nm = cJSON_GetObjectItemCaseSensitive(e, "n"), *au = cJSON_GetObjectItemCaseSensitive(e, "a"),
			            *k = cJSON_GetObjectItemCaseSensitive(e, "k"), *sz = cJSON_GetObjectItemCaseSensitive(e, "s"), *ic = cJSON_GetObjectItemCaseSensitive(e, "ic");
			if (!cJSON_IsNumber(i) || !cJSON_IsString(nm))
				continue;
			it->id = i->valueint;
			util_strlcpy(it->name, nm->valuestring, sizeof it->name);
			if (cJSON_IsString(au))
				util_strlcpy(it->author, au->valuestring, sizeof it->author);
			it->kind = cJSON_IsNumber(k) ? k->valueint : SK_3DSX;
			it->size = cJSON_IsNumber(sz) ? (u64)sz->valuedouble : 0;
			it->has_icon = cJSON_IsTrue(ic);
			const cJSON *tt = cJSON_GetObjectItemCaseSensitive(e, "t"), *tv = cJSON_GetObjectItemCaseSensitive(e, "v");
			if (it->kind == SK_TITLE && cJSON_IsString(tt) && cJSON_IsNumber(tv)) // (las versiones de antes no lo mandan)
				it->tid = strtoull(tt->valuestring, NULL, 16), it->ver = (u16)tv->valueint;
			n++;
		}
		cJSON_Delete(j);
		// los iconos, uno a uno
		for (int k = 0; k < n && !S.quit; k++) {
			if (!out[k].has_icon)
				continue;
			char q2[96];
			snprintf(q2, sizeof q2, "t=%s&i=%d", p.tok_out, out[k].id);
			Mem im = {NULL, 0, 48 * 48 * 2 + 16};
			if (peer_http(&p, HTTPC_METHOD_GET, "icon", q2, &im, &hc) == DLF_OK && hc == 200 && im.n == 48 * 48 * 2)
				memcpy(out[k].icon, im.p, 48 * 48 * 2);
			else
				out[k].has_icon = false;
			free(im.p);
		}
	}
	free(m.p);
	lock();
	if (S.cat_peer == peer) {
		free(S.cat);
		S.cat = ok ? out : NULL, S.ncat = ok ? n : 0, out = NULL;
		S.cat_loading = false, S.cat_failed = !ok;
		S.rev++;
	}
	unlock();
	free(out);
}

static void set_item_st(int peer, int item, int st)
{
	lock();
	if (S.cat_peer == peer)
		for (int k = 0; k < S.ncat; k++)
			if (S.cat[k].id == item)
				S.cat[k].st = st;
	S.rev++;
	unlock();
}

static void do_req(int peer, int item)
{
	SharePeer p;
	ShareItem it = {0};
	lock();
	bool ok = peer >= 0 && peer < S.np && S.p[peer].paired;
	if (ok)
		p = S.p[peer];
	for (int k = 0; k < S.ncat; k++)
		if (S.cat[k].id == item)
			it = S.cat[k];
	unlock();
	if (!ok)
		return;
	set_item_st(peer, item, SHR_WAIT);
	bool cia = it.kind == SK_CIA || it.kind == SK_TITLE;
	u32 hid = hist_add(p.id, false, SH_APP, it.name[0] ? it.name : "app", 1, 0, it.size, HS_RUN, DL_DIR);
	char q[96];
	snprintf(q, sizeof q, "t=%s&i=%d", p.tok_out, item);
	Mem m = {NULL, 0, 4096};
	long hc;
	int rid = -1;
	if (peer_http(&p, HTTPC_METHOD_POST, "req", q, &m, &hc) == DLF_OK && hc == 200 && m.p) {
		cJSON *j = cJSON_Parse(m.p);
		const cJSON *r = cJSON_GetObjectItemCaseSensitive(j, "rid");
		rid = cJSON_IsNumber(r) ? r->valueint : -1;
		cJSON_Delete(j);
	}
	int v = rid >= 0 ? 0 : -1, waited = 0;
	// hasta 3 minutos a que lo acepten y, aceptado, hasta 20 a que la otra consola arme el instalador
	for (int k = 0; (v == 0 || v == 3) && k < 180 + 1200 && !S.quit; k++) {
		char q2[96];
		snprintf(q2, sizeof q2, "t=%s&rid=%d", p.tok_out, rid);
		free(m.p), m.p = NULL, m.n = 0;
		if (peer_http(&p, HTTPC_METHOD_GET, "req_st", q2, &m, &hc) == DLF_OK && hc == 200 && m.p) {
			cJSON *s = cJSON_Parse(m.p);
			const cJSON *ss = cJSON_GetObjectItemCaseSensitive(s, "st");
			v = cJSON_IsNumber(ss) ? ss->valueint : -1;
			cJSON_Delete(s);
		}
		if (v == 0 && ++waited > 180)
			v = 2;
		if (v == 3)
			set_item_st(peer, item, SHR_PREP);
		if (v == 0 || v == 3)
			svcSleepThread(1000000000ll);
	}
	free(m.p);
	if (v != 1) {
		set_item_st(peer, item, v == 2 ? SHR_REFUSED : SHR_FAIL);
		hist_set(hid, v == 2 ? HS_REFUSED : HS_FAIL, NULL);
		return;
	}
	// aceptado: se baja como cualquier descarga, a /Downloads (un CIA, además, a instalar)
	char url[400];
	struct in_addr ia = {p.ip};
	snprintf(url, sizeof url, "http://%s:%d/api/share/file?t=%s&rid=%d", inet_ntoa(ia), p.port ? p.port : 80, p.tok_out, rid);
	char fname[80];
	snprintf(fname, sizeof fname, "%s.%s", it.name[0] ? it.name : "app", cia ? "cia" : "3dsx");
	for (char *c = fname; *c; c++)
		if (strchr("\\/:*?\"<>|", *c))
			*c = '_';
	const char *dir = DL_DIR;
	fsx_mkdirs(dir);
	u32 did = 0;
	if (dl_add(url, dir, "", cia ? DLA_INSTALL : DLA_NONE, p.name, &did) == 0) {
		dl_set_name(did, fname);
		lock();
		if (S.cat_peer == peer)
			for (int k = 0; k < S.ncat; k++)
				if (S.cat[k].id == item)
					S.cat[k].did = did;
		int t = 0; // (para seguirla aunque se cierre su lista: la que más tiempo lleve acabada deja su sitio)
		while (t < 16 && TR[t].did && TR[t].st != SHR_DONE && TR[t].st < SHR_REFUSED)
			t++;
		if (t == 16)
			t = 0;
		TR[t].did = did, TR[t].hid = hid, TR[t].tid = it.tid, TR[t].ver = it.ver, TR[t].st = SHR_DOWNLOADING, TR[t].cia = cia;
		unlock();
		set_item_st(peer, item, SHR_DOWNLOADING);
	} else {
		set_item_st(peer, item, SHR_FAIL);
		hist_set(hid, HS_FAIL, NULL);
	}
}

// lo pedido que se está bajando: se sigue su descarga y, al llegar, su instalación (para decir cómo acabó)
static bool installed_ok(u64 tid, u16 ver)
{
	if (R_FAILED(amInit()))
		return true; // (sin poder mirarlo, no se da por fallida)
	AM_TitleEntry e;
	memset(&e, 0, sizeof e);
	Result r = AM_GetTitleInfo(MEDIATYPE_SD, 1, &tid, &e);
	amExit();
	bool ok = R_SUCCEEDED(r) && e.titleID == tid && e.version == ver;
	util_log("compartir: comprobada %016llX v%u tras instalarla: %08lX, v%u -> %s", (unsigned long long)tid, ver, (unsigned long)r, e.version,
	         ok ? "bien" : "no");
	return ok;
}

static bool tr_live(int st) { return st == SHR_DOWNLOADING || st == SHR_ASK || st == SHR_INSTALLING; }

static void track_received(void)
{
	u32 ids[16];
	int st[16], n = 0;
	u64 tids[16];
	u16 vers[16];
	bool cias[16];
	lock();
	for (int k = 0; k < 16; k++)
		if (TR[k].did && tr_live(TR[k].st))
			ids[n] = TR[k].did, tids[n] = TR[k].tid, vers[n] = TR[k].ver, cias[n] = TR[k].cia, st[n++] = TR[k].st;
	unlock();
	if (!n)
		return;
	DlItem *dl = malloc(sizeof(DlItem) * 16);
	InsReq *iq = malloc(sizeof(InsReq) * MAX_INS);
	if (!dl || !iq) {
		free(dl), free(iq);
		return;
	}
	int nd = dl_list(dl, 16), ni = ins_snapshot(iq, MAX_INS);
	for (int i = 0; i < n; i++) {
		int ns = st[i];
		bool found = false;
		for (int d = 0; d < nd; d++) {
			if (dl[d].id != ids[i])
				continue;
			found = true;
			if (dl[d].st == DL_FAIL)
				ns = SHR_FAIL;
			else if (dl[d].st == DL_CANCELED)
				ns = SHR_CANCELED;
			else if (dl[d].st == DL_DONE && dl[d].installed)
				ns = SHR_DONE;
			else if (dl[d].st == DL_DONE && !cias[i]) // (un .3dsx: guardado y ya está)
				ns = SHR_DONE;
			else if (dl[d].st == DL_DONE && dl[d].path[0])
				for (int q = ni - 1; q >= 0; q--) { // (la más reciente con ese archivo)
					if (strcmp(iq[q].path, dl[d].path))
						continue;
					ns = iq[q].st == INS_PENDING ? SHR_ASK : iq[q].st == INS_QUEUED || iq[q].st == INS_RUNNING ? SHR_INSTALLING
					   : iq[q].st == INS_DONE ? SHR_DONE : iq[q].st == INS_FAILED ? SHR_INSTFAIL : iq[q].st == INS_KEPT ? SHR_KEPT : SHR_CANCELED;
					break;
				}
		}
		if (!found) // (quitada de la lista de descargas)
			ns = SHR_CANCELED;
		// instalada, según el instalador: se comprueba en la consola que la app esté y con la versión que se envió
		if (ns == SHR_DONE && tids[i] && !installed_ok(tids[i], vers[i]))
			ns = SHR_NOTFOUND;
		if (ns != st[i]) {
			u32 hid = 0;
			lock();
			for (int k = 0; k < S.ncat; k++)
				if (S.cat[k].did == ids[i])
					S.cat[k].st = ns;
			for (int k = 0; k < 16; k++)
				if (TR[k].did == ids[i])
					TR[k].st = ns, hid = TR[k].hid;
			S.rev++;
			unlock();
			if (!tr_live(ns))
				hist_set(hid, ns == SHR_DONE || ns == SHR_KEPT ? HS_OK : ns == SHR_CANCELED ? HS_CANCELED : HS_FAIL, NULL);
		}
	}
	free(dl), free(iq);
}

static void push(int type, int peer, int item)
{
	lock();
	if (S.nj < 8)
		S.job[S.nj].type = type, S.job[S.nj].peer = peer, S.job[S.nj].item = item, S.nj++;
	unlock();
	LightEvent_Signal(&S.ev);
}

static void build_dir_clean(bool live);

static void thread_main(void *arg)
{
	(void)arg;
	u64 last_disc = 0;
	build_dir_clean(false); // (los que quedaran de la vez anterior)
	while (!S.quit) {
		open_sock();
		if (S.sock >= 0) {
			struct pollfd pf = {S.sock, POLLIN, 0};
			while (poll(&pf, 1, 0) > 0 && (pf.revents & POLLIN))
				udp_read();
		}
		lock();
		bool have = S.nj > 0;
		int type = 0, peer = 0, item = 0;
		if (have) {
			type = S.job[0].type, peer = S.job[0].peer, item = S.job[0].item;
			memmove(S.job, S.job + 1, sizeof S.job[0] * --S.nj);
		}
		// las que no se ven hace más de 1 minuto: sin conexión
		u64 now = util_ms();
		for (int i = 0; i < S.np; i++)
			if (S.p[i].online && now - S.seen[i] > 60000)
				S.p[i].online = false, S.rev++;
		unlock();
		if (have) {
			if (type == J_DISCOVER)
				do_discover(), last_disc = now;
			else if (type == J_PAIR)
				do_pair(peer);
			else if (type == J_CATALOG)
				do_catalog(peer);
			else if (type == J_REQ)
				do_req(peer, item);
			else if (type == J_MINE)
				refresh_mine(true);
			continue;
		}
		if (last_disc && now - last_disc > 20000) // mientras se usa, se vuelve a preguntar de vez en cuando
			do_discover(), last_disc = now;
		static u64 last_track;
		if (now - last_track > 1000)
			track_received(), last_track = now;
		LightEvent_WaitTimeout(&S.ev, 150 * 1000000ll);
	}
}

/* ---------------------------------------------------------------- armar el instalador de una app instalada */

static struct {
	Thread thr;
	LightEvent ev;
	int q[8], nq;
	volatile u64 done, total;
	volatile bool cancel;
	bool busy;
	char name[64], who[48], err[160];
	u64 err_t;
} B;

static Req *find_req(int rid);

typedef struct {
	char name[SH_REQS][64];
	int n;
} Keep;

static bool rm_cb(const FsxEntry *e, void *u)
{
	const Keep *k = u;
	if (e->dir)
		return true;
	for (int i = 0; k && i < k->n; i++)
		if (!strcmp(e->name, k->name[i]))
			return true;
	char p[300];
	snprintf(p, sizeof p, "sdmc:" SH_BUILD_DIR "/%s", e->name);
	remove(p);
	return true;
}

/* borra los instaladores armados que ya no hacen falta. Antes solo se guardaba el último, y si dos consolas pedían
 * apps a la vez, armar el segundo borraba el primero mientras la otra aún lo bajaba. Ahora se guarda cada uno mientras
 * su petición siga viva (aceptada, de menos de 2 horas); con live false, al arrancar, se borran todos */
static void build_dir_clean(bool live)
{
	static Keep k;
	k.n = 0;
	if (live) {
		lock();
		u64 now = util_ms();
		for (int i = 0; i < S.nrq; i++) {
			const Req *r = &S.rq[i];
			const char *pre = SH_BUILD_DIR "/";
			if (r->kind == SP_SEND && r->st == 1 && now - r->t < SH_BUILD_KEEP && !strncmp(r->path, pre, strlen(pre)) && k.n < SH_REQS)
				util_strlcpy(k.name[k.n++], r->path + strlen(pre), sizeof k.name[0]);
		}
		unlock();
	}
	fsx_mkdirs(SH_BUILD_DIR);
	fsx_list(SH_BUILD_DIR, false, rm_cb, &k);
}

static void build_thread(void *arg)
{
	(void)arg;
	while (!S.quit) {
		LightEvent_WaitTimeout(&B.ev, 500 * 1000000ll);
		for (;;) {
			int rid = -1;
			u64 tid = 0;
			lock();
			if (B.nq) {
				rid = B.q[0];
				memmove(B.q, B.q + 1, sizeof B.q[0] * --B.nq);
				Req *r = find_req(rid);
				if (r && r->st == 3) {
					tid = r->tid;
					util_strlcpy(B.name, r->name, sizeof B.name);
					util_strlcpy(B.who, r->peer >= 0 && r->peer < S.np ? S.p[r->peer].name : "3DS", sizeof B.who);
					B.busy = true, B.done = 0, B.total = 1, B.cancel = false;
					S.rev++;
				}
			}
			unlock();
			if (rid < 0 || S.quit)
				break;
			if (!tid)
				continue;
			// lo que ya no hace falta se borra; lo que otra consola aún puede estar bajando, no
			build_dir_clean(true);
			char path[128], err[160];
			snprintf(path, sizeof path, SH_BUILD_DIR "/%016llX_%d.cia", (unsigned long long)tid, rid); // (uno por petición)
			int r = cb_build(tid, path, &B.done, &B.total, &B.cancel, err, sizeof err);
			lock();
			Req *q = find_req(rid);
			u32 hid = 0;
			if (q && q->st == 3) {
				q->st = r == 0 ? 1 : 4;
				if (r == 0)
					util_strlcpy(q->path, path, sizeof q->path);
				hid = q->hid;
			}
			if (r) {
				snprintf(B.err, sizeof B.err, "%s: %s", B.name, err);
				B.err_t = util_ms();
			}
			B.busy = false;
			S.rev++;
			unlock();
			hist_set(hid, r == 0 ? HS_OK : HS_FAIL, NULL); // (armado: enviado a quien lo pidió)
		}
	}
}

// (con el cerrojo tomado) aceptada una app instalada: a armar su CIA
static void build_queue(Req *r)
{
	r->st = 3;
	if (B.nq < 8)
		B.q[B.nq++] = r->rid;
	else
		r->st = 4;
	if (!B.thr) {
		LightEvent_Init(&B.ev, RESET_ONESHOT);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		B.thr = threadCreate(build_thread, NULL, 64 * 1024, prio + 2, -2, false); // (por detrás de la interfaz y de la red)
		if (!B.thr)
			r->st = 4, B.nq = 0;
	}
	LightEvent_Signal(&B.ev);
}

int share_build_state(char *name, size_t nn, char *who, size_t wn, u64 *done, u64 *total)
{
	lock();
	int st = B.busy ? 1 : B.err[0] && util_ms() - B.err_t < 12000 ? -1 : 0;
	if (st == 1) {
		util_strlcpy(name, B.name, nn);
		util_strlcpy(who, B.who, wn);
		*done = B.done, *total = B.total;
	} else if (st == -1)
		util_strlcpy(name, B.err, nn);
	unlock();
	return st;
}

/* ---------------------------------------------------------------- uso */

void share_init(void)
{
	if (S.thr)
		return;
	LightLock_Init(&S.lock);
	LightEvent_Init(&S.ev, RESET_ONESHOT);
	load();
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	S.thr = threadCreate(thread_main, NULL, 32 * 1024, prio + 1, -2, false);
}

static void join(Thread *t, LightEvent *ev)
{
	if (!*t)
		return;
	LightEvent_Signal(ev);
	threadJoin(*t, 5000000000ull);
	threadFree(*t);
	*t = NULL;
}

void share_exit(void)
{
	S.quit = true;
	B.cancel = true;
	O.cancel = true;
	RV.cancel = true;
	join(&O.thr, &O.ev);
	join(&RV.thr, &RV.ev);
	if (B.thr) {
		LightEvent_Signal(&B.ev);
		threadJoin(B.thr, 5000000000ull);
		threadFree(B.thr);
		B.thr = NULL;
	}
	if (S.thr) {
		LightEvent_Signal(&S.ev);
		threadJoin(S.thr, 3000000000ull);
		threadFree(S.thr);
		S.thr = NULL;
	}
	if (S.sock >= 0)
		closesocket(S.sock), S.sock = -1;
}

const char *share_my_name(void)
{
	return G.console;
}

void share_discover(void)
{
	push(J_DISCOVER, 0, 0);
}

bool share_add_ip(const char *ip)
{
	struct in_addr a;
	if (!inet_aton(ip, &a))
		return false;
	open_sock();
	char m[256];
	hello_msg(m, sizeof m, '?');
	udp_send(a.s_addr, m); // (contesta con su id y su nombre, y entra en la lista)
	return true;
}

int share_peers(SharePeer *out, int max)
{
	lock();
	int n = S.np < max ? S.np : max;
	memcpy(out, S.p, n * sizeof *out);
	unlock();
	return n;
}

u32 share_rev(void)
{
	return S.rev;
}

bool share_pair(int peer, char *code, size_t cn)
{
	lock();
	bool ok = peer >= 0 && peer < S.np && S.pair_st != 1;
	if (ok) {
		snprintf(S.pair_code, sizeof S.pair_code, "%04u", (unsigned)(svcGetSystemTick() % 10000));
		util_strlcpy(code, S.pair_code, cn);
		S.pair_peer = peer, S.pair_st = 1, S.pair_cancel = false;
		S.rev++;
	}
	unlock();
	if (ok)
		push(J_PAIR, peer, 0);
	return ok;
}

int share_pair_state(int *peer, char *code, size_t cn)
{
	lock();
	int st = S.pair_st;
	if (peer)
		*peer = S.pair_peer;
	if (code)
		util_strlcpy(code, S.pair_code, cn);
	unlock();
	return st;
}

void share_pair_cancel(void)
{
	S.pair_cancel = true;
	lock();
	if (S.pair_st != 1)
		S.pair_st = 0;
	unlock();
}

void share_set_trusted(int peer, bool on)
{
	lock();
	if (peer >= 0 && peer < S.np)
		S.p[peer].trusted = on;
	S.rev++;
	unlock();
	save();
}

void share_unpair(int peer)
{
	lock();
	if (peer >= 0 && peer < S.np) {
		S.p[peer].paired = S.p[peer].trusted = false;
		S.p[peer].tok_in[0] = S.p[peer].tok_out[0] = 0;
	}
	S.rev++;
	unlock();
	save();
}

void share_open_catalog(int peer)
{
	lock();
	S.cat_peer = peer;
	free(S.cat);
	S.cat = NULL, S.ncat = 0, S.cat_loading = true, S.cat_failed = false;
	S.rev++;
	unlock();
	push(J_CATALOG, peer, 0);
}

int share_catalog(ShareItem *out, int max, int *peer, bool *loading, bool *failed)
{
	lock();
	int n = S.ncat < max ? S.ncat : max;
	if (n)
		memcpy(out, S.cat, n * sizeof *out);
	*peer = S.cat_peer, *loading = S.cat_loading, *failed = S.cat_failed;
	unlock();
	return n;
}

void share_request(int peer, int item)
{
	push(J_REQ, peer, item);
}

int share_mine(ShareItem *out, int max)
{
	lock();
	bool stale = !S.mine || util_ms() - S.mine_at > 30000;
	unlock();
	if (stale) // (se vuelve a leer en el hilo de Compartir: aquí, lo último leído)
		push(J_MINE, 0, 0);
	lock();
	int n = S.nmine < max ? S.nmine : max;
	if (n)
		memcpy(out, S.mine, n * sizeof *out);
	unlock();
	return n;
}

void share_hide(const char *path, bool hide)
{
	lock();
	int i = 0;
	while (i < S.nhide && strcmp(S.hide[i], path))
		i++;
	if (hide && i == S.nhide && S.nhide < SH_HIDE)
		util_strlcpy(S.hide[S.nhide++], path, sizeof S.hide[0]);
	else if (!hide && i < S.nhide)
		memmove(S.hide[i], S.hide[i + 1], (S.nhide - i - 1) * sizeof S.hide[0]), S.nhide--;
	for (int k = 0; k < S.nmine; k++)
		if (!strcmp(S.mine[k].path, path))
			S.mine[k].hidden = hide;
	S.rev++;
	unlock();
	save();
}

bool share_prompt(SharePrompt *out)
{
	bool got = false;
	lock();
	for (int i = 0; i < S.nrq && !got; i++) {
		Req *r = &S.rq[i];
		if (r->st || r->asked || util_ms() - r->t > 110000)
			continue;
		r->asked = true;
		memset(out, 0, sizeof *out);
		out->rid = r->rid, out->kind = r->kind, out->size = r->size;
		util_strlcpy(out->who, r->kind == SP_PAIR ? r->pname : r->peer >= 0 && r->peer < S.np ? S.p[r->peer].name : "3DS", sizeof out->who);
		util_strlcpy(out->code, r->code, sizeof out->code);
		util_strlcpy(out->item, r->name, sizeof out->item);
		out->count = r->count;
		got = true;
	}
	unlock();
	return got;
}

int share_pending(SharePrompt *out, int max)
{
	int n = 0;
	lock();
	for (int i = 0; i < S.nrq && n < max; i++) {
		Req *r = &S.rq[i];
		if (r->st || util_ms() - r->t > 110000)
			continue;
		SharePrompt *o = &out[n++];
		memset(o, 0, sizeof *o);
		o->rid = r->rid, o->kind = r->kind, o->size = r->size, o->count = r->count;
		util_strlcpy(o->who, r->kind == SP_PAIR ? r->pname : r->peer >= 0 && r->peer < S.np ? S.p[r->peer].name : "3DS", sizeof o->who);
		util_strlcpy(o->item, r->name, sizeof o->item);
	}
	unlock();
	return n;
}

void share_answer(int rid, bool yes)
{
	bool saved = false;
	// lo que queda en el historial (se apunta sin el cerrojo de Compartir)
	struct { bool on, out; int kind, count, dirs, st; char pid[17], name[64]; u64 size; const char *path; } hz = {0};
	lock();
	for (int i = 0; i < S.nrq; i++) {
		Req *r = &S.rq[i];
		if (r->rid != rid || r->st)
			continue;
		r->st = yes ? 1 : 2;
		if (yes && r->kind == SP_SEND && r->tid)
			build_queue(r);
		if (yes && r->kind == SP_FILES)
			recv_queue(r);
		if (r->kind != SP_PAIR) {
			hz.on = true, hz.out = r->kind == SP_SEND, hz.kind = r->kind == SP_SEND ? SH_APP : SH_FILES;
			hz.count = r->kind == SP_FILES ? r->count : 1, hz.dirs = r->dirs, hz.size = r->size;
			hz.st = !yes ? HS_REFUSED : r->kind == SP_FILES || r->st == 3 ? HS_RUN : HS_OK;
			hz.path = r->kind == SP_FILES ? SHARE_RECV_DIR : NULL;
			util_strlcpy(hz.pid, peer_id(r->peer), sizeof hz.pid);
			util_strlcpy(hz.name, r->name, sizeof hz.name);
		}
		if (yes && r->kind == SP_PAIR) { // vinculada: entra en la lista con los dos tokens
			rand_hex(r->tok_mine, 32);
			int k = 0;
			while (k < S.np && strcmp(S.p[k].id, r->pid))
				k++;
			if (k == S.np && S.np < SHARE_PEERS)
				memset(&S.p[k], 0, sizeof S.p[k]), S.np++;
			if (k < S.np) {
				SharePeer *p = &S.p[k];
				util_strlcpy(p->id, r->pid, sizeof p->id);
				util_strlcpy(p->name, r->pname, sizeof p->name);
				p->ip = r->ip, p->port = r->port, p->paired = true, p->online = true;
				util_strlcpy(p->tok_out, r->tok_theirs, sizeof p->tok_out);
				util_strlcpy(p->tok_in, r->tok_mine, sizeof p->tok_in);
				S.seen[k] = util_ms();
				saved = true;
			}
		}
	}
	S.rev++;
	unlock();
	if (saved)
		save();
	if (hz.on) {
		u32 hid = hist_add(hz.pid, hz.out, hz.kind, hz.name, hz.count, hz.dirs, hz.size, hz.st, hz.path);
		lock();
		Req *r = find_req(rid);
		if (r)
			r->hid = hid;
		int fst = r ? r->fst : SF_FAIL;
		bool build_failed = r && r->st == 4, built = r && r->st == 1 && hz.kind == SH_APP;
		unlock();
		if (built && hz.st == HS_RUN)
			hist_set(hid, HS_OK, NULL);
		if (hz.kind == SH_FILES && hz.st == HS_RUN && fst >= SF_DONE) // (ya acabó mientras se apuntaba)
			hist_set(hid, fst == SF_DONE ? HS_OK : fst == SF_CANCELED ? HS_CANCELED : HS_FAIL, NULL);
		if (build_failed)
			hist_set(hid, HS_FAIL, NULL);
	}
}

/* ---------------------------------------------------------------- servidor */

static Req *new_req(void)
{
	if (S.nrq == SH_REQS) { // la más vieja sale (salvo unos archivos que se están recibiendo)
		int k = 0;
		while (k < S.nrq - 1 && S.rq[k].kind == SP_FILES && S.rq[k].st == 1 && (S.rq[k].fst == SF_RUN || S.rq[k].fst == SF_WAIT))
			k++;
		memmove(S.rq + k, S.rq + k + 1, sizeof S.rq[0] * (S.nrq - k - 1));
		S.nrq--;
	}
	Req *r = &S.rq[S.nrq++];
	memset(r, 0, sizeof *r);
	r->rid = ++S.next_rid;
	r->t = util_ms();
	return r;
}

void share_srv_hello(char *out, size_t n)
{
	hello_msg(out, n, '!');
}

int share_srv_pair(const char *from, const char *name, const char *code, const char *tok, u32 ip, int port)
{
	if (strlen(from) != 16 || strlen(tok) != 32 || strlen(code) != 4)
		return -1;
	lock();
	Req *r = new_req();
	r->kind = SP_PAIR;
	util_strlcpy(r->pid, from, sizeof r->pid);
	util_strlcpy(r->pname, name[0] ? name : "3DS", sizeof r->pname);
	util_strlcpy(r->code, code, sizeof r->code);
	util_strlcpy(r->tok_theirs, tok, sizeof r->tok_theirs);
	r->ip = ip, r->port = port ? port : 80;
	int rid = r->rid;
	S.rev++;
	unlock();
	return rid;
}

static Req *find_req(int rid)
{
	for (int i = 0; i < S.nrq; i++)
		if (S.rq[i].rid == rid)
			return &S.rq[i];
	return NULL;
}

int share_srv_pair_st(int rid, char *tok, size_t tn)
{
	lock();
	Req *r = find_req(rid);
	int st = !r || r->kind != SP_PAIR ? -1 : r->st == 0 && util_ms() - r->t > 120000 ? 2 : r->st;
	if (st == 1)
		util_strlcpy(tok, r->tok_mine, tn);
	unlock();
	return st;
}

int share_srv_auth(const char *tok, u32 ip)
{
	if (!tok || strlen(tok) != 32)
		return -1;
	lock();
	int k = -1;
	for (int i = 0; i < S.np && k < 0; i++)
		if (S.p[i].paired && !strcmp(S.p[i].tok_in, tok))
			k = i;
	if (k >= 0 && ip) { // (su IP de ahora, por si cambió)
		S.p[k].ip = ip, S.p[k].online = true;
		S.seen[k] = util_ms();
	}
	unlock();
	return k;
}

char *share_srv_catalog(int peer)
{
	(void)peer;
	refresh_mine(false);
	cJSON *j = cJSON_CreateObject(), *a = cJSON_CreateArray();
	lock();
	for (int i = 0; i < S.nmine; i++) {
		const ShareItem *it = &S.mine[i];
		if (it->hidden)
			continue;
		cJSON *e = cJSON_CreateObject();
		cJSON_AddNumberToObject(e, "i", it->id);
		cJSON_AddStringToObject(e, "n", it->name);
		cJSON_AddStringToObject(e, "a", it->author);
		cJSON_AddNumberToObject(e, "k", it->kind);
		cJSON_AddNumberToObject(e, "s", (double)it->size);
		cJSON_AddBoolToObject(e, "ic", it->has_icon);
		if (it->tid) { // (la app y su versión, para que la otra consola compruebe la instalación)
			char tx[17];
			snprintf(tx, sizeof tx, "%016llX", (unsigned long long)it->tid);
			cJSON_AddStringToObject(e, "t", tx);
			cJSON_AddNumberToObject(e, "v", it->ver);
		}
		cJSON_AddItemToArray(a, e);
	}
	unlock();
	cJSON_AddItemToObject(j, "items", a);
	char *s = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	return s;
}

static ShareItem *mine_item(int item)
{
	for (int i = 0; i < S.nmine; i++)
		if (S.mine[i].id == item && !S.mine[i].hidden)
			return &S.mine[i];
	return NULL;
}

bool share_srv_icon(int peer, int item, u16 *px)
{
	(void)peer;
	lock();
	ShareItem *it = mine_item(item);
	bool ok = it && it->has_icon;
	if (ok)
		memcpy(px, it->icon, sizeof it->icon);
	unlock();
	return ok;
}

int share_srv_req(int peer, int item)
{
	lock();
	ShareItem *it = mine_item(item);
	int rid = -1;
	if (it && peer >= 0 && peer < S.np) {
		Req *r = new_req();
		r->kind = SP_SEND, r->peer = peer;
		util_strlcpy(r->path, it->path, sizeof r->path);
		util_strlcpy(r->name, it->name, sizeof r->name);
		r->size = it->size;
		r->tid = it->kind == SK_TITLE ? strtoull(it->path + 2, NULL, 16) : 0;
		bool trusted = S.p[peer].trusted;
		if (trusted) { // de confianza: sin preguntar
			r->st = 1, r->asked = true;
			if (r->tid)
				build_queue(r);
		}
		rid = r->rid;
		S.rev++;
		if (trusted) { // (en el historial: se envía)
			char pid[17], nm[64];
			u64 sz = r->size;
			bool building = r->st == 3;
			util_strlcpy(pid, S.p[peer].id, sizeof pid);
			util_strlcpy(nm, r->name, sizeof nm);
			unlock();
			u32 hid = hist_add(pid, true, SH_APP, nm, 1, 0, sz, building ? HS_RUN : HS_OK, NULL);
			lock();
			Req *q = find_req(rid);
			if (q) {
				q->hid = hid;
				if (q->st == 4)
					hist_set(hid, HS_FAIL, NULL);
				else if (q->st == 1 && building)
					hist_set(hid, HS_OK, NULL);
			}
		}
	}
	unlock();
	return rid;
}

int share_srv_req_st(int peer, int rid)
{
	lock();
	Req *r = find_req(rid);
	int st = !r || r->kind != SP_SEND || r->peer != peer ? -1 : r->st == 0 && util_ms() - r->t > 180000 ? 2 : r->st;
	unlock();
	return st;
}

bool share_srv_file(int peer, int rid, char *path, size_t n, char *who, size_t wn)
{
	lock();
	Req *r = find_req(rid);
	bool ok = r && r->kind == SP_SEND && r->peer == peer && r->st == 1 && r->path[0] != '@';
	if (ok) {
		util_strlcpy(path, r->path, n);
		util_strlcpy(who, peer < S.np ? S.p[peer].name : "3DS", wn);
	}
	unlock();
	if (!ok)
		return false;
	// justo antes de enviar, otra vez: que siga siendo homebrew
	if (!strncmp(path, SH_BUILD_DIR "/", sizeof SH_BUILD_DIR)) // (el CIA armado de una app instalada)
		return cb_is_homebrew(strtoull(path + sizeof SH_BUILD_DIR, NULL, 16));
	const char *x = strrchr(path, '.');
	return x && (!strcasecmp(x, ".3dsx") || (!strcasecmp(x, ".cia") && share_cia_homebrew(path)));
}

/* ---------------------------------------------------------------- historial */

#define SH_HIST_FILE APP_DIR "/compartir_historial.json"

static struct {
	LightLock lock;
	bool ok, loaded;
	ShareHist e[SHARE_HIST];
	int n;
	u32 next;
} H;

static void hist_lock(void)
{
	if (!H.ok)
		LightLock_Init(&H.lock), H.ok = true;
	LightLock_Lock(&H.lock);
}
static void hist_unlock(void) { LightLock_Unlock(&H.lock); }

// (con el cerrojo del historial)
static void hist_load(void)
{
	if (H.loaded)
		return;
	H.loaded = true;
	FILE *f = fopen(SH_HIST_FILE, "rb");
	if (!f)
		return;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *b = sz > 0 && sz < 512 * 1024 ? malloc(sz + 1) : NULL;
	size_t n = b ? fread(b, 1, sz, f) : 0;
	fclose(f);
	if (!b)
		return;
	b[n] = 0;
	cJSON *j = cJSON_Parse(b), *e;
	free(b);
	cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "h"))
	{
		if (H.n >= SHARE_HIST)
			break;
		ShareHist *h = &H.e[H.n];
		memset(h, 0, sizeof *h);
		const cJSON *p = cJSON_GetObjectItemCaseSensitive(e, "p"), *nm = cJSON_GetObjectItemCaseSensitive(e, "n");
		if (!cJSON_IsString(p) || !cJSON_IsString(nm))
			continue;
		util_strlcpy(h->peer, p->valuestring, sizeof h->peer);
		util_strlcpy(h->name, nm->valuestring, sizeof h->name);
		const cJSON *o = cJSON_GetObjectItemCaseSensitive(e, "o"), *k = cJSON_GetObjectItemCaseSensitive(e, "k"), *c = cJSON_GetObjectItemCaseSensitive(e, "c"),
		            *d = cJSON_GetObjectItemCaseSensitive(e, "d"), *s = cJSON_GetObjectItemCaseSensitive(e, "s"), *st = cJSON_GetObjectItemCaseSensitive(e, "st"),
		            *w = cJSON_GetObjectItemCaseSensitive(e, "w"), *pa = cJSON_GetObjectItemCaseSensitive(e, "pa");
		h->out = cJSON_IsTrue(o);
		h->kind = cJSON_IsNumber(k) ? k->valueint : SH_APP;
		h->count = cJSON_IsNumber(c) ? c->valueint : 1;
		h->dirs = cJSON_IsNumber(d) ? d->valueint : 0;
		h->size = cJSON_IsNumber(s) ? (u64)s->valuedouble : 0;
		h->st = cJSON_IsNumber(st) ? st->valueint : HS_OK;
		if (h->st == HS_RUN) // (se cerró la app a medias)
			h->st = HS_FAIL;
		h->when = cJSON_IsNumber(w) ? (u64)w->valuedouble : 0;
		if (cJSON_IsString(pa))
			util_strlcpy(h->path, pa->valuestring, sizeof h->path);
		h->id = ++H.next;
		H.n++;
	}
	cJSON_Delete(j);
}

// (con el cerrojo del historial)
static void hist_save(void)
{
	cJSON *j = cJSON_CreateObject(), *a = cJSON_CreateArray();
	for (int i = 0; i < H.n; i++) {
		const ShareHist *h = &H.e[i];
		cJSON *e = cJSON_CreateObject();
		cJSON_AddStringToObject(e, "p", h->peer);
		cJSON_AddStringToObject(e, "n", h->name);
		cJSON_AddBoolToObject(e, "o", h->out);
		cJSON_AddNumberToObject(e, "k", h->kind);
		cJSON_AddNumberToObject(e, "c", h->count);
		cJSON_AddNumberToObject(e, "d", h->dirs);
		cJSON_AddNumberToObject(e, "s", (double)h->size);
		cJSON_AddNumberToObject(e, "st", h->st);
		cJSON_AddNumberToObject(e, "w", (double)h->when);
		cJSON_AddStringToObject(e, "pa", h->path);
		cJSON_AddItemToArray(a, e);
	}
	cJSON_AddItemToObject(j, "h", a);
	char *s = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	if (!s)
		return;
	FILE *f = fopen(SH_HIST_FILE ".tmp", "wb");
	if (f) {
		bool ok = fwrite(s, 1, strlen(s), f) == strlen(s);
		ok = fclose(f) == 0 && ok;
		if (ok) {
			remove(SH_HIST_FILE);
			rename(SH_HIST_FILE ".tmp", SH_HIST_FILE);
		}
	}
	free(s);
}

static u32 hist_add(const char *peer, bool out, int kind, const char *name, int count, int dirs, u64 size, int st, const char *path)
{
	hist_lock();
	hist_load();
	if (H.n == SHARE_HIST) // lo más viejo sale
		memmove(H.e, H.e + 1, sizeof H.e[0] * --H.n);
	ShareHist *h = &H.e[H.n++];
	memset(h, 0, sizeof *h);
	h->id = ++H.next;
	util_strlcpy(h->peer, peer, sizeof h->peer);
	h->out = out, h->kind = kind, h->count = count, h->dirs = dirs, h->size = size, h->st = st;
	util_strlcpy(h->name, name, sizeof h->name);
	if (path)
		util_strlcpy(h->path, path, sizeof h->path);
	h->when = (u64)time(NULL);
	u32 id = h->id;
	hist_save();
	hist_unlock();
	S.rev++;
	return id;
}

static void hist_set(u32 id, int st, const char *path)
{
	if (!id)
		return;
	hist_lock();
	for (int i = 0; i < H.n; i++)
		if (H.e[i].id == id) {
			H.e[i].st = st;
			if (path)
				util_strlcpy(H.e[i].path, path, sizeof H.e[i].path);
			hist_save();
			break;
		}
	hist_unlock();
	S.rev++;
}

int share_history(const char *peer, ShareHist *out, int max)
{
	hist_lock();
	hist_load();
	int n = 0;
	for (int i = 0; i < H.n && n < max; i++)
		if (!peer || !strcmp(H.e[i].peer, peer))
			out[n++] = H.e[i];
	hist_unlock();
	return n;
}

bool share_hist_last(const char *peer, ShareHist *out)
{
	hist_lock();
	hist_load();
	bool got = false;
	for (int i = H.n - 1; i >= 0 && !got; i--)
		if (!strcmp(H.e[i].peer, peer))
			*out = H.e[i], got = true;
	hist_unlock();
	return got;
}

void share_hist_del(u32 id)
{
	hist_lock();
	for (int i = 0; i < H.n; i++)
		if (H.e[i].id == id) {
			memmove(H.e + i, H.e + i + 1, sizeof H.e[0] * (H.n - i - 1));
			H.n--;
			hist_save();
			break;
		}
	hist_unlock();
	S.rev++;
}

void share_hist_clear(const char *peer)
{
	hist_lock();
	hist_load();
	int k = 0;
	for (int i = 0; i < H.n; i++)
		if (strcmp(H.e[i].peer, peer))
			H.e[k++] = H.e[i];
	H.n = k;
	hist_save();
	hist_unlock();
	S.rev++;
}


/* ---------------------------------------------------------------- enviar archivos */


static bool send_walk(const char *abs, const char *rel);

typedef struct {
	char abs[300], rel[256];
	bool ok;
} Walk;

static bool walk_cb(const FsxEntry *e, void *u)
{
	Walk *w = u;
	char a[300], r[256];
	if (snprintf(a, sizeof a, "%s/%s", w->abs, e->name) >= (int)sizeof a || snprintf(r, sizeof r, "%s/%s", w->rel, e->name) >= (int)sizeof r)
		return w->ok = false; // (una ruta demasiado larga)
	if (e->dir) {
		if (!send_walk(a, r))
			return w->ok = false;
	} else {
		if (O.nf >= SF_MAX)
			return w->ok = false;
		SendF *f = &O.f[O.nf++];
		util_strlcpy(f->abs, a, sizeof f->abs);
		util_strlcpy(f->rel, r, sizeof f->rel);
		f->size = e->size;
		O.x.total += e->size;
	}
	return !O.cancel;
}

// una carpeta y lo que tiene dentro (sus archivos, a la lista)
static bool send_walk(const char *abs, const char *rel)
{
	Walk w;
	util_strlcpy(w.abs, abs, sizeof w.abs);
	util_strlcpy(w.rel, rel, sizeof w.rel);
	w.ok = true;
	if (fsx_list(abs, false, walk_cb, &w) < 0)
		return false;
	return w.ok && !O.cancel;
}

static void send_set(int st)
{
	lock();
	O.x.st = st;
	S.rev++;
	unlock();
}

static void send_run(void)
{
	SharePeer p;
	lock();
	int peer = O.x.peer;
	bool ok = peer >= 0 && peer < S.np && S.p[peer].paired;
	if (ok)
		p = S.p[peer];
	char **sel = O.sel;
	int nsel = O.nsel;
	O.sel = NULL, O.nsel = 0;
	unlock();
	O.nf = 0, O.x.total = 0;
	int dirs = 0;
	bool walk = ok;
	for (int i = 0; i < nsel && walk; i++) {
		const char *b = strrchr(sel[i], '/');
		b = b ? b + 1 : sel[i];
		bool d = false;
		u64 sz = 0;
		if (fsx_stat(sel[i], &d, &sz) != 0)
			continue;
		if (d)
			walk = send_walk(sel[i], b), dirs++;
		else if (O.nf < SF_MAX) {
			SendF *f = &O.f[O.nf++];
			util_strlcpy(f->abs, sel[i], sizeof f->abs);
			util_strlcpy(f->rel, b, sizeof f->rel);
			f->size = sz;
			O.x.total += sz;
		} else
			walk = false;
	}
	char where[160] = "/"; // (para abrirlo luego en Archivos: la carpeta de lo elegido)
	if (nsel) {
		util_strlcpy(where, sel[0], sizeof where);
		char *s = strrchr(where, '/');
		if (s && s != where)
			*s = 0;
		else
			strcpy(where, "/");
	}
	for (int i = 0; i < nsel; i++)
		free(sel[i]);
	free(sel);
	lock();
	O.x.files = O.nf;
	S.rev++;
	unlock();
	O.hid = hist_add(p.id, true, SH_FILES, O.x.first, O.x.count, dirs, O.x.total, HS_RUN, where);
	if (!ok || !walk || !O.nf || O.cancel) {
		send_set(O.cancel ? SF_CANCELED : SF_FAIL);
		hist_set(O.hid, O.cancel ? HS_CANCELED : HS_FAIL, NULL);
		return;
	}
	// a la otra: lo que se le ofrece (la lista se la baja ella, con el número del lote)
	rand_hex(O.oid, 16);
	char efirst[200], q[400];
	pct(O.x.first, efirst, sizeof efirst);
	snprintf(q, sizeof q, "t=%s&oid=%s&c=%d&d=%d&f=%d&s=%llu&n=%s", p.tok_out, O.oid, O.x.count, dirs, O.nf, (unsigned long long)O.x.total, efirst);
	Mem m = {NULL, 0, 4096};
	long hc;
	int rid = -1;
	send_set(SF_WAIT);
	if (peer_http(&p, HTTPC_METHOD_POST, "offer", q, &m, &hc) == DLF_OK && hc == 200 && m.p) {
		cJSON *j = cJSON_Parse(m.p);
		const cJSON *r = cJSON_GetObjectItemCaseSensitive(j, "rid");
		rid = cJSON_IsNumber(r) ? r->valueint : -1;
		cJSON_Delete(j);
	}
	int st = rid >= 0 ? SF_WAIT : SF_FAIL, fails = 0;
	// lo que dice ella: esperando a que lo acepte y, luego, lo que lleva bajado
	while ((st == SF_WAIT || st == SF_RUN) && !S.quit) {
		svcSleepThread(1000000000ll);
		char q2[96];
		if (O.cancel) {
			snprintf(q2, sizeof q2, "t=%s&rid=%d", p.tok_out, rid);
			free(m.p), m.p = NULL, m.n = 0;
			peer_http(&p, HTTPC_METHOD_POST, "offer_cancel", q2, &m, &hc);
			st = SF_CANCELED;
			break;
		}
		snprintf(q2, sizeof q2, "t=%s&rid=%d", p.tok_out, rid);
		free(m.p), m.p = NULL, m.n = 0;
		if (peer_http(&p, HTTPC_METHOD_GET, "offer_st", q2, &m, &hc) != DLF_OK || hc != 200 || !m.p) {
			if (++fails > 30) // (medio minuto sin contestar)
				st = SF_FAIL;
			continue;
		}
		fails = 0;
		cJSON *j = cJSON_Parse(m.p);
		const cJSON *ss = cJSON_GetObjectItemCaseSensitive(j, "st"), *dd = cJSON_GetObjectItemCaseSensitive(j, "d"),
		            *cc = cJSON_GetObjectItemCaseSensitive(j, "c");
		int v = cJSON_IsNumber(ss) ? ss->valueint : SF_FAIL;
		lock();
		if (cJSON_IsNumber(dd))
			O.x.done = (u64)dd->valuedouble;
		if (cJSON_IsString(cc))
			util_strlcpy(O.x.name, cc->valuestring, sizeof O.x.name);
		if (v != O.x.st)
			O.x.st = v;
		S.rev++;
		unlock();
		cJSON_Delete(j);
		st = v;
	}
	free(m.p);
	send_set(st);
	hist_set(O.hid, st == SF_DONE ? HS_OK : st == SF_REFUSED ? HS_REFUSED : st == SF_CANCELED ? HS_CANCELED : HS_FAIL, NULL);
}

static void send_thread(void *arg)
{
	(void)arg;
	while (!S.quit) {
		LightEvent_WaitTimeout(&O.ev, 500 * 1000000ll);
		lock();
		bool go = O.x.st == SF_PREP;
		unlock();
		if (go && !S.quit)
			send_run();
	}
}

bool share_send_files(int peer, const char *const *paths, int n)
{
	if (n <= 0)
		return false;
	lock();
	bool busy = O.x.st == SF_PREP || O.x.st == SF_WAIT || O.x.st == SF_RUN;
	bool ok = !busy && peer >= 0 && peer < S.np && S.p[peer].paired;
	if (ok) {
		if (!O.f)
			O.f = malloc(sizeof(SendF) * SF_MAX);
		O.sel = calloc(n, sizeof *O.sel);
		if (!O.f || !O.sel)
			ok = false;
	}
	if (ok) {
		for (int i = 0; i < n; i++)
			O.sel[i] = strdup(paths[i]);
		O.nsel = n;
		u32 rev = O.x.rev + 1;
		memset(&O.x, 0, sizeof O.x);
		O.x.rev = rev, O.x.st = SF_PREP, O.x.peer = peer, O.x.count = n;
		util_strlcpy(O.x.who, S.p[peer].name, sizeof O.x.who);
		const char *b = strrchr(paths[0], '/');
		util_strlcpy(O.x.first, b ? b + 1 : paths[0], sizeof O.x.first);
		O.cancel = false;
		S.rev++;
	}
	unlock();
	if (!ok)
		return false;
	if (!O.thr) {
		LightEvent_Init(&O.ev, RESET_ONESHOT);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		O.thr = threadCreate(send_thread, NULL, 32 * 1024, prio + 1, -2, false);
		if (!O.thr) {
			send_set(SF_FAIL);
			return false;
		}
	}
	LightEvent_Signal(&O.ev);
	return true;
}

void share_send_state(ShareXfer *out)
{
	lock();
	*out = O.x;
	unlock();
}

void share_send_cancel(void)
{
	O.cancel = true;
}

void share_send_clear(void)
{
	lock();
	if (O.x.st >= SF_DONE)
		O.x.st = SF_NONE, S.rev++;
	unlock();
}

/* ---------------------------------------------------------------- recibir archivos */


// (con el cerrojo) el pedido que se está bajando
static Req *rv_req(void)
{
	Req *r = RV.rid >= 0 ? find_req(RV.rid) : NULL;
	return r && r->kind == SP_FILES ? r : NULL;
}

static size_t rv_wr(char *d, size_t s, size_t m, void *u)
{
	(void)u;
	size_t k = s * m;
	if (RV.cancel || !RV.fp || fwrite(d, 1, k, RV.fp) != k)
		return 0;
	lock();
	RV.x.done += k;
	Req *r = rv_req();
	if (r)
		r->fdone = RV.x.done;
	unlock();
	return k;
}

// una parte de la ruta que llega de la otra consola: un nombre de verdad (sin «..» ni caracteres que FAT no admite)
static bool rel_ok(const char *rel)
{
	if (!rel[0] || rel[0] == '/' || strlen(rel) > 200)
		return false;
	char part[256];
	for (const char *p = rel; *p;) {
		size_t l = strcspn(p, "/");
		if (!l || l >= sizeof part)
			return false;
		memcpy(part, p, l), part[l] = 0;
		if (!strcmp(part, ".") || !strcmp(part, "..") || !fsx_name_ok(part))
			return false;
		p += l;
		if (*p == '/')
			p++;
	}
	return true;
}

// el nombre con el que se guarda lo de arriba de lo recibido: si ya hay uno igual, «nombre (2)»
static void rv_unique(const char *top, char *out, size_t n)
{
	char p[300];
	snprintf(p, sizeof p, SHARE_RECV_DIR "/%s", top);
	bool d;
	u64 sz;
	if (fsx_stat(p, &d, &sz) != 0) {
		util_strlcpy(out, top, n);
		return;
	}
	const char *dot = strrchr(top, '.');
	int base = dot && dot != top ? (int)(dot - top) : (int)strlen(top);
	for (int k = 2; k < 1000; k++) {
		snprintf(out, n, "%.*s (%d)%s", base, top, k, top + base);
		snprintf(p, sizeof p, SHARE_RECV_DIR "/%s", out);
		if (fsx_stat(p, &d, &sz) != 0)
			return;
	}
}

static void rv_run(int rid)
{
	SharePeer p;
	char oid[17];
	lock();
	Req *r = find_req(rid);
	bool ok = r && r->kind == SP_FILES && r->st == 1 && r->peer >= 0 && r->peer < S.np && S.p[r->peer].paired;
	u32 hid = 0;
	if (ok) {
		p = S.p[r->peer];
		util_strlcpy(oid, r->oid, sizeof oid);
		u32 rev = RV.x.rev + 1;
		memset(&RV.x, 0, sizeof RV.x);
		RV.x.rev = rev, RV.x.st = SF_RUN, RV.x.peer = r->peer, RV.x.count = r->count, RV.x.files = r->files, RV.x.total = r->size;
		util_strlcpy(RV.x.who, p.name, sizeof RV.x.who);
		util_strlcpy(RV.x.first, r->name, sizeof RV.x.first);
		util_strlcpy(RV.x.dir, SHARE_RECV_DIR, sizeof RV.x.dir);
		r->fst = SF_RUN;
		RV.rid = rid, RV.cancel = r->fcancel;
		hid = r->hid;
		S.rev++;
	}
	unlock();
	if (!ok)
		return;
	int st = SF_FAIL;
	// la lista de lo que manda
	Mem m = {NULL, 0, 1024 * 1024};
	long hc;
	char q[96];
	snprintf(q, sizeof q, "t=%s&oid=%s", p.tok_out, oid);
	cJSON *j = NULL;
	if (peer_http(&p, HTTPC_METHOD_GET, "olist", q, &m, &hc) == DLF_OK && hc == 200 && m.p)
		j = cJSON_Parse(m.p);
	free(m.p);
	const cJSON *fl = cJSON_GetObjectItemCaseSensitive(j, "f"), *e;
	int nf = cJSON_GetArraySize(fl);
	u64 need = 0;
	bool good = j && nf > 0;
	cJSON_ArrayForEach(e, fl)
	{
		const cJSON *rp = cJSON_GetObjectItemCaseSensitive(e, "p"), *sz = cJSON_GetObjectItemCaseSensitive(e, "s");
		if (!cJSON_IsString(rp) || !cJSON_IsNumber(sz) || !rel_ok(rp->valuestring) || sz->valuedouble >= (double)DL_MAX_FILE)
			good = false;
		else
			need += (u64)sz->valuedouble;
	}
	u64 fr = 0, tot = 0;
	if (good && fsx_space(&fr, &tot) && need + 1024 * 1024 > fr)
		st = SF_NOSPACE, good = false;
	lock();
	RV.x.files = nf, RV.x.total = need;
	unlock();
	// cada uno, a /Downloads (con sus carpetas); lo de arriba, con otro nombre si ya hay uno igual
	char (*tops)[2][128] = good ? calloc(nf, sizeof *tops) : NULL;
	int ntop = 0;
	if (good && !tops)
		good = false;
	fsx_mkdirs(SHARE_RECV_DIR);
	int i = 0;
	struct in_addr ia = {p.ip};
	dl_set_thread_stop(&RV.cancel, &S.quit);
	cJSON_ArrayForEach(e, fl)
	{
		if (!good || RV.cancel || S.quit)
			break;
		const char *rel = cJSON_GetObjectItemCaseSensitive(e, "p")->valuestring;
		size_t tl = strcspn(rel, "/");
		char top[128], utop[128];
		snprintf(top, sizeof top, "%.*s", (int)(tl < sizeof top ? tl : sizeof top - 1), rel);
		int t = 0;
		while (t < ntop && strcmp(tops[t][0], top))
			t++;
		if (t == ntop) {
			rv_unique(top, utop, sizeof utop);
			util_strlcpy(tops[t][0], top, sizeof tops[t][0]);
			util_strlcpy(tops[t][1], utop, sizeof tops[t][1]);
			ntop++;
		}
		char dst[300];
		snprintf(dst, sizeof dst, SHARE_RECV_DIR "/%s%s", tops[t][1], rel + tl);
		char dir[300];
		util_strlcpy(dir, dst, sizeof dir);
		char *sl = strrchr(dir, '/');
		if (sl)
			*sl = 0;
		fsx_mkdirs(dir);
		const char *b = strrchr(rel, '/');
		lock();
		RV.x.cur = i;
		util_strlcpy(RV.x.name, b ? b + 1 : rel, sizeof RV.x.name);
		Req *rq = rv_req();
		if (rq)
			util_strlcpy(rq->fcur, RV.x.name, sizeof rq->fcur);
		S.rev++;
		unlock();
		char sp[310], url[400];
		snprintf(sp, sizeof sp, "sdmc:%s", dst);
		RV.fp = fopen(sp, "wb");
		if (!RV.fp) {
			good = false;
			break;
		}
		snprintf(url, sizeof url, "http://%s:%d/api/share/ofile?t=%s&oid=%s&i=%d", inet_ntoa(ia), p.port ? p.port : 80, p.tok_out, oid, i);
		u64 before = RV.x.done;
		int res = dl_fetch(url, NULL, rv_wr, NULL, NULL, &hc);
		bool fok = fclose(RV.fp) == 0;
		RV.fp = NULL;
		u64 want = (u64)cJSON_GetObjectItemCaseSensitive(e, "s")->valuedouble;
		if (res != DLF_OK || hc != 200 || !fok || RV.x.done - before != want) {
			remove(sp); // (a medias no sirve)
			good = false;
			break;
		}
		i++;
	}
	dl_set_thread_stop(NULL, NULL);
	if (good && i == nf)
		st = SF_DONE;
	else if (RV.cancel)
		st = SF_CANCELED;
	// dónde quedó: lo de arriba si es uno solo; si no, la carpeta de lo recibido
	char where[160];
	if (ntop == 1 && tops) {
		snprintf(where, sizeof where, SHARE_RECV_DIR "/%s", tops[0][1]);
	} else
		util_strlcpy(where, SHARE_RECV_DIR, sizeof where);
	free(tops);
	cJSON_Delete(j);
	if (st == SF_DONE) { // en la actividad de Compartir, como lo recibido del móvil o del PC (con dónde quedó)
		const char *b = strrchr(where, '/');
		state_lock();
		event_add(EV_UPLOAD, ntop == 1 && b ? b + 1 : RV.x.first, p.name, RV.x.total);
		event_set_path(where);
		state_unlock();
	}
	lock();
	RV.x.st = st;
	Req *rq = find_req(rid);
	if (rq)
		rq->fst = st;
	RV.rid = -1, RV.cancel = false;
	S.rev++;
	unlock();
	hist_set(hid, st == SF_DONE ? HS_OK : st == SF_CANCELED ? HS_CANCELED : HS_FAIL, where);
}

static void recv_thread(void *arg)
{
	(void)arg;
	while (!S.quit) {
		LightEvent_WaitTimeout(&RV.ev, 500 * 1000000ll);
		for (;;) {
			lock();
			int rid = -1;
			if (RV.nq) {
				rid = RV.q[0];
				memmove(RV.q, RV.q + 1, sizeof RV.q[0] * --RV.nq);
			}
			unlock();
			if (rid < 0 || S.quit)
				break;
			rv_run(rid);
		}
	}
}

// (con el cerrojo tomado) aceptados unos archivos: a bajarlos
static void recv_queue(Req *r)
{
	r->fst = SF_WAIT;
	if (RV.nq < 8)
		RV.q[RV.nq++] = r->rid;
	else
		r->fst = SF_FAIL;
	if (!RV.thr) {
		LightEvent_Init(&RV.ev, RESET_ONESHOT);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		RV.thr = threadCreate(recv_thread, NULL, 32 * 1024, prio + 1, -2, false);
		if (!RV.thr)
			r->fst = SF_FAIL, RV.nq = 0;
	}
	LightEvent_Signal(&RV.ev);
}

void share_recv_state(ShareXfer *out)
{
	lock();
	*out = RV.x;
	unlock();
}

void share_recv_cancel(void)
{
	lock();
	if (RV.rid >= 0)
		RV.cancel = true;
	unlock();
}

/* ---------------------------------------------------------------- servidor: archivos */

int share_srv_offer(int peer, const char *oid, int count, int dirs, int files, u64 size, const char *first)
{
	if (strlen(oid) != 16 || count <= 0 || files <= 0)
		return -1;
	lock();
	int rid = -1;
	if (peer >= 0 && peer < S.np) {
		Req *r = new_req();
		r->kind = SP_FILES, r->peer = peer;
		util_strlcpy(r->oid, oid, sizeof r->oid);
		util_strlcpy(r->name, first && first[0] ? first : "?", sizeof r->name);
		r->count = count, r->files = files, r->size = size, r->fst = SF_WAIT;
		r->dirs = dirs < 0 ? 0 : dirs;
		rid = r->rid;
		S.rev++;
	}
	unlock();
	return rid;
}

int share_srv_offer_st(int peer, int rid, u64 *done, char *cur, size_t cn)
{
	lock();
	Req *r = find_req(rid);
	int st = SF_FAIL;
	*done = 0, cur[0] = 0;
	if (r && r->kind == SP_FILES && r->peer == peer) {
		if (r->st == 0)
			st = util_ms() - r->t > 180000 ? SF_REFUSED : SF_WAIT;
		else if (r->st == 2)
			st = SF_REFUSED;
		else
			st = r->fst == SF_WAIT ? SF_RUN : r->fst;
		*done = r->fdone;
		util_strlcpy(cur, r->fcur, cn);
	}
	unlock();
	return st;
}

void share_srv_offer_cancel(int peer, int rid)
{
	lock();
	Req *r = find_req(rid);
	if (r && r->kind == SP_FILES && r->peer == peer) {
		r->fcancel = true;
		if (RV.rid == rid)
			RV.cancel = true;
		if (r->st == 0) // (aún sin contestar: el aviso ya no hace falta)
			r->st = 2, r->asked = true, r->fst = SF_CANCELED;
		S.rev++;
	}
	unlock();
}

char *share_srv_olist(int peer, const char *oid)
{
	lock();
	bool ok = O.x.peer == peer && (O.x.st == SF_WAIT || O.x.st == SF_RUN) && !strcmp(O.oid, oid) && O.f;
	char *s = NULL;
	if (ok) {
		cJSON *j = cJSON_CreateObject(), *a = cJSON_CreateArray();
		for (int i = 0; i < O.nf; i++) {
			cJSON *e = cJSON_CreateObject();
			cJSON_AddStringToObject(e, "p", O.f[i].rel);
			cJSON_AddNumberToObject(e, "s", (double)O.f[i].size);
			cJSON_AddItemToArray(a, e);
		}
		cJSON_AddItemToObject(j, "f", a);
		s = cJSON_PrintUnformatted(j);
		cJSON_Delete(j);
	}
	unlock();
	return s;
}

bool share_srv_ofile(int peer, const char *oid, int i, char *path, size_t n, char *who, size_t wn)
{
	lock();
	bool ok = O.x.peer == peer && (O.x.st == SF_WAIT || O.x.st == SF_RUN) && !strcmp(O.oid, oid) && O.f && i >= 0 && i < O.nf && !O.cancel;
	if (ok) {
		util_strlcpy(path, O.f[i].abs, n);
		util_strlcpy(who, O.x.who, wn);
	}
	unlock();
	return ok;
}
