/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "hist.h"
#include "dl.h"
#include "cJSON.h"
#include "digest.h"
#include "fsx.h"
#include "install.h"
#include "ops.h"
#include "state.h"
#include "util.h"
#include "zipjob.h"

#include <ctype.h>
#include <curl/curl.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <sys/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#ifdef TEST_CA_SD /* solo en compilaciones de prueba (make TEST_CA=1): raíces de la SD, para probar tras un proxy */
#define CA_BUNDLE "sdmc:/3ds/i3DS/test_ca.pem"
#else
#define CA_BUNDLE "romfs:/certs/cacert.pem"
#endif
#define UA "i3DS/" APP_VERSION " (Nintendo 3DS)"
/* el navegador se presenta como un navegador (y elige móvil o escritorio) y quiere saber a dónde
 * acabó la petición tras las redirecciones: por hilo, para no mezclarse con las descargas */
static __thread const char *t_ua;
static __thread char t_final[1024];
static __thread char t_ctype[128]; /* el Content-Type de la última respuesta (con su charset) */

void dl_set_thread_ua(const char *ua)
{
	t_ua = ua;
}

/* cookies del navegador (por hilo): qué mandar a una dirección y qué guardar de una respuesta */
static __thread size_t (*t_ck_get)(const char *url, char *out, size_t n);
static __thread void (*t_ck_set)(const char *url, const char *set_cookie);

void dl_set_thread_cookies(size_t (*get)(const char *, char *, size_t), void (*set)(const char *, const char *))
{
	t_ck_get = get, t_ck_set = set;
}

/* cortar las peticiones de este hilo en cuanto alguno de estos se ponga a true (el navegador deja la página): se mira
 * cada segundo, también esperando a un servidor que no contesta (antes, hasta 30 s por trozo con la red atascada) */
static __thread volatile bool *t_stop1, *t_stop2;
void dl_set_thread_stop(volatile bool *a, volatile bool *b)
{
	t_stop1 = a, t_stop2 = b;
}
static bool t_stopped(void) { return (t_stop1 && *t_stop1) || (t_stop2 && *t_stop2); }
// httpc: una sola espera de hasta «secs» segundos. No se puede esperar a sorbos: en la consola, después de una espera
// que se agota, la siguiente devuelve 0xD8A0A03C (estado no válido) y la petición se pierde. Con la conexión segura, la
// respuesta tarda a menudo más de un segundo (en el emulador no: por eso allí funcionaba)
static Result hc_status(httpcContext *ctx, u32 *code, int secs)
{
	return t_stopped() ? HTTPC_RESULTCODE_TIMEDOUT : httpcGetResponseStatusCodeTimeout(ctx, code, (u64)secs * 1000000000ull);
}
static Result hc_recv(httpcContext *ctx, u8 *buf, u32 n, int secs)
{
	return t_stopped() ? HTTPC_RESULTCODE_TIMEDOUT : httpcReceiveDataTimeout(ctx, buf, n, (u64)secs * 1000000000ull);
}

static __thread bool t_noresolve; /* la última petición con libcurl: el nombre del servidor no existe (DNS) */
static __thread bool t_noverify;  /* las peticiones de este hilo, sin comprobar el certificado (contenido público) */
void dl_set_thread_noverify(bool on) { t_noverify = on; }
bool dl_last_noresolve(void)
{
	return t_noresolve;
}

const char *dl_last_url(void)
{
	return t_final;
}
const char *dl_last_ctype(void)
{
	return t_ctype;
}
#define HC_BUF (256 * 1024)

static struct {
	LightLock lock;
	LightEvent ev;
	Thread thr;
	volatile bool quit;
	DlItem it[DL_MAX];
	int n;
	u32 next, rev;
	volatile u32 cur;           /* la que se está bajando */
	volatile bool pause, cancel; /* para la actual */
	bool ready;
} D;

/* strcasestr no está en newlib */
static const char *ci_find(const char *h, const char *n)
{
	size_t l = strlen(n);
	for (; *h; h++)
		if (!strncasecmp(h, n, l))
			return h;
	return NULL;
}

static void lock(void) { LightLock_Lock(&D.lock); }
static void unlock(void) { LightLock_Unlock(&D.lock); }

static DlItem *find(u32 id)
{
	for (int i = 0; i < D.n; i++)
		if (D.it[i].id == id)
			return &D.it[i];
	return NULL;
}

static void part_path(u32 id, const char *dir, char *out, size_t n)
{
	snprintf(out, n, "%s%s.c3d_dl%08lx.part", dir, strcmp(dir, "/") ? "/" : "", (unsigned long)id);
}

bool dl_url_ok(const char *url)
{
	size_t l = strlen(url);
	if (l < 10 || l >= sizeof D.it[0].url)
		return false;
	if (strncasecmp(url, "http://", 7) && strncasecmp(url, "https://", 8))
		return false;
	for (const char *p = url; *p; p++)
		if ((unsigned char)*p <= ' ')
			return false;
	return true;
}

static void host_of(const char *url, char *out, size_t n)
{
	const char *p = strstr(url, "://");
	p = p ? p + 3 : url;
	size_t k = strcspn(p, "/:?#");
	snprintf(out, n, "%.*s", (int)(k < n - 1 ? k : n - 1), p);
}

/* lo último de la ruta de un enlace, sin ?… ni #…, con los %xx traducidos y limpio para FAT */
static void name_from_url(const char *url, char *out, size_t n)
{
	const char *p = strstr(url, "://");
	p = p ? p + 3 : url;
	const char *path = strchr(p, '/');
	char tmp[512] = "";
	if (path) {
		size_t k = strcspn(path, "?#");
		const char *s = path + k;
		while (s > path && s[-1] == '/')
			s--;
		const char *b = s;
		while (b > path && b[-1] != '/')
			b--;
		snprintf(tmp, sizeof tmp, "%.*s", (int)(s - b), b);
		util_url_decode(tmp);
	}
	size_t o = 0;
	for (const char *q = tmp; *q && o + 1 < n; q++)
		out[o++] = (unsigned char)*q < 32 || strchr("\\/:*?\"<>|", *q) ? '_' : *q;
	out[o] = 0;
	while (o && (out[o - 1] == '.' || out[o - 1] == ' '))
		out[--o] = 0;
}

int dl_add(const char *url, const char *dir, const char *hash, int after, const char *device, u32 *id)
{
	if (!D.ready || !dl_url_ok(url) || !fsx_path_ok(dir))
		return -1;
	char h[80] = "";
	size_t hn = 0;
	for (const char *p = hash ? hash : ""; *p && hn < 64; p++)
		if (isxdigit((unsigned char)*p))
			h[hn++] = (char)tolower((unsigned char)*p);
	h[hn] = 0;
	if (hn && hn != 32 && hn != 64)
		return -2;
	lock();
	if (D.n == DL_MAX) { // llena: se van las terminadas más viejas
		for (int i = 0; i < D.n && D.n == DL_MAX; i++)
			if (D.it[i].st == DL_DONE || D.it[i].st == DL_CANCELED) {
				memmove(&D.it[i], &D.it[i + 1], (D.n - i - 1) * sizeof D.it[0]);
				D.n--;
				i--;
			}
	}
	if (D.n == DL_MAX) {
		unlock();
		return -3;
	}
	DlItem *it = &D.it[D.n++];
	memset(it, 0, sizeof *it);
	it->id = ++D.next;
	it->st = DL_QUEUED;
	it->hash_ok = -1;
	it->after = after;
	util_strlcpy(it->url, url, sizeof it->url);
	util_strlcpy(it->dir, dir, sizeof it->dir);
	util_strlcpy(it->hash, h, sizeof it->hash);
	util_strlcpy(it->device, device ? device : "", sizeof it->device);
	host_of(url, it->host, sizeof it->host);
	name_from_url(url, it->name, sizeof it->name);
	if (id)
		*id = it->id;
	D.rev++;
	unlock();
	LightEvent_Signal(&D.ev);
	return 0;
}

int dl_list(DlItem *out, int max)
{
	lock();
	int n = D.n < max ? D.n : max;
	memcpy(out, D.it, n * sizeof *out);
	unlock();
	return n;
}

void dl_set_name(u32 id, const char *name)
{
	lock();
	DlItem *it = find(id);
	if (it && name[0]) {
		util_strlcpy(it->name, name, sizeof it->name);
		it->fixed_name = true;
		D.rev++;
	}
	unlock();
}

u32 dl_rev(void)
{
	return D.rev;
}

int dl_active(void)
{
	int k = 0;
	lock();
	for (int i = 0; i < D.n; i++)
		k += D.it[i].st == DL_QUEUED || D.it[i].st == DL_RUN;
	unlock();
	return k;
}

int dl_running(void)
{
	int k = 0;
	lock();
	for (int i = 0; i < D.n; i++)
		k += D.it[i].st == DL_RUN;
	unlock();
	return k;
}

void dl_cancel_current(void)
{
	lock();
	if (D.cur)
		D.cancel = true;
	unlock();
}

int dl_op(u32 id, int op)
{
	lock();
	DlItem *it = find(id);
	int r = it ? 0 : -1;
	if (it) {
		char part[700];
		part_path(it->id, it->dir, part, sizeof part);
		switch (op) {
		case DL_PAUSE:
			if (it->installing) // AM no puede seguir donde se quedó
				r = -3;
			else if (it->st == DL_RUN && D.cur == id)
				D.pause = true;
			else if (it->st == DL_QUEUED)
				it->st = DL_PAUSED, it->retry_at = 0;
			break;
		case DL_INSECURE: // solo tras un error de certificado, y solo esta descarga
			if (it->st == DL_FAIL && !strcmp(it->err, "tls")) {
				it->insecure = true;
				it->st = DL_QUEUED;
				it->err[0] = 0;
			}
			break;
		case DL_RESUME:
			if (it->st == DL_PAUSED || it->st == DL_FAIL || (it->st == DL_QUEUED && it->retry_at)) {
				it->st = DL_QUEUED;
				it->err[0] = 0;
				it->tries = 0, it->retry_at = 0; // (pedida a mano: ya, y con sus reintentos de nuevo)
			}
			break;
		case DL_CANCEL:
			if (it->st == DL_RUN && D.cur == id)
				D.cancel = true;
			else if (it->st == DL_QUEUED || it->st == DL_PAUSED || it->st == DL_FAIL) {
				it->st = DL_CANCELED;
				char sp[720];
				snprintf(sp, sizeof sp, "sdmc:%s", part);
				remove(sp);
			}
			break;
		case DL_REMOVE:
			if (it->st == DL_RUN)
				r = -2;
			else {
				if (it->st != DL_DONE) {
					char sp[720];
					snprintf(sp, sizeof sp, "sdmc:%s", part);
					remove(sp);
				}
				int i = (int)(it - D.it);
				memmove(&D.it[i], &D.it[i + 1], (D.n - i - 1) * sizeof D.it[0]);
				D.n--;
			}
			break;
		}
		D.rev++;
	}
	unlock();
	LightEvent_Signal(&D.ev);
	return r;
}

/* ---------------------------------------------------------------- GitHub */

typedef struct {
	char *p;
	size_t n, max;
} Mem;

static size_t mem_cb(char *d, size_t s, size_t m, void *u)
{
	Mem *b = u;
	size_t k = s * m;
	if (b->n + k > b->max)
		return 0;
	char *np = realloc(b->p, b->n + k + 1);
	if (!np)
		return 0;
	memcpy(np + b->n, d, k);
	b->p = np, b->n += k, b->p[b->n] = 0;
	return k;
}

/* ---------------------------------------------------------------- httpc
 * Se descarga con el servicio HTTP del sistema (httpc), como FBI: el TLS lo hace el propio
 * sistema y va mucho más rápido que libcurl+mbedTLS en la CPU de la app. Las descargas no
 * comprueban el certificado (como FBI); lo demás, con las raíces del propio sistema. Si httpc no
 * consigue conectar (p. ej. un certificado que no sabe comprobar), se prueba con libcurl, que
 * lleva todas las raíces de Mozilla.
 * No se le añaden raíces propias (httpcCreateRootCertChain): en la consola eso agota el servicio
 * y, desde entonces, todas sus peticiones fallan al momento con 0xD8A0A03C (en el emulador esas
 * funciones no hacen nada, por eso allí no se notaba). */
static bool hc_ready;

static bool sslc_on, hc_inited;
static void hc_init(void)
{
	hc_ready = hc_inited = R_SUCCEEDED(httpcInit(0));
	// Mbed TLS (libcurl) saca los números aleatorios de cada conexión de ssl:C sin mirar si responde: sin una sesión
	// abierta, las claves salían de lo que hubiera en memoria (como hace 3dsDL, se abre al empezar)
	sslc_on = R_SUCCEEDED(sslcInit(0));
	util_log("dl: httpc %s, ssl:C %s", hc_ready ? "listo" : "no disponible", sslc_on ? "listo" : "no disponible");
}

// httpc con «estado no válido» (0xD8A0A0xx): en algunas consolas falla así en todas las peticiones, al momento. Desde
// entonces, todo con libcurl directamente
static void hc_broken(Result r)
{
	if (hc_ready && ((u32)r & 0xFFFFFF00) == 0xD8A0A000) {
		hc_ready = false;
		util_log("dl: httpc no funciona en esta consola (0x%08lX): desde ahora, todo con libcurl", (unsigned long)r);
	}
}

enum { HC_OK, HC_NOCONN, HC_HTTP, HC_NET, HC_ABORT, HC_WRITE };

/* abre la petición (siguiendo redirecciones) y la deja lista para leer el cuerpo */
static int hc_open(httpcContext *ctx, char *url, size_t un, bool verify, u64 range_from, const char *accept, u32 *code)
{
	for (int redir = 0; redir < 10; redir++) {
		Result r = httpcOpenContext(ctx, HTTPC_METHOD_GET, url, 0);
		if (R_FAILED(r)) {
			util_log("dl: httpc abrir 0x%08lX", (unsigned long)r);
			return HC_NOCONN;
		}
		httpcSetSSLOpt(ctx, verify ? SSLCOPT_Default : SSLCOPT_DisableVerify);
		httpcSetKeepAlive(ctx, HTTPC_KEEPALIVE_ENABLED);
		httpcAddRequestHeaderField(ctx, "User-Agent", t_ua ? t_ua : UA);
		if (t_ua) // el navegador: el idioma, como cualquier navegador
			httpcAddRequestHeaderField(ctx, "Accept-Language", "es-ES,es;q=0.9,en;q=0.7");
		if (t_ua && !range_from) // y comprimido: HTML, CSS y JavaScript bajan unas 4 veces menos (lo
			httpcAddRequestHeaderField(ctx, "Accept-Encoding", "gzip"); // descomprime fetch_net, en el navegador)
		if (t_ck_get) {
			char ck[2048];
			if (t_ck_get(url, ck, sizeof ck))
				httpcAddRequestHeaderField(ctx, "Cookie", ck);
		}
		if (accept)
			httpcAddRequestHeaderField(ctx, "Accept", accept);
		if (range_from) {
			char rg[40];
			snprintf(rg, sizeof rg, "bytes=%llu-", (unsigned long long)range_from);
			httpcAddRequestHeaderField(ctx, "Range", rg);
		}
		r = httpcBeginRequest(ctx);
		if (R_SUCCEEDED(r))
			r = hc_status(ctx, code, 30);
		if (R_FAILED(r)) {
			util_log("dl: httpc %s -> 0x%08lX", url, (unsigned long)r);
			httpcCloseContext(ctx);
			hc_broken(r);
			return HC_NOCONN;
		}
		if (t_ck_set) { // httpc da la primera Set-Cookie (la de sesión, casi siempre)
			char sc[1024] = "";
			if (R_SUCCEEDED(httpcGetResponseHeader(ctx, "Set-Cookie", sc, sizeof sc)) && sc[0])
				t_ck_set(url, sc);
		}
		if (*code >= 300 && *code < 400 && *code != 304) {
			char loc[1024] = "";
			httpcGetResponseHeader(ctx, "Location", loc, sizeof loc);
			httpcCloseContext(ctx);
			if (!loc[0])
				return HC_HTTP;
			if (loc[0] == '/') { // relativa: mismo esquema y servidor
				const char *p = strstr(url, "://");
				size_t hl = p ? (size_t)(strchr(p + 3, '/') ? strchr(p + 3, '/') - url : (ptrdiff_t)strlen(url)) : 0;
				char nu[1024];
				snprintf(nu, sizeof nu, "%.*s%s", (int)hl, url, loc);
				util_strlcpy(url, nu, un);
			} else
				util_strlcpy(url, loc, un);
			continue;
		}
		return HC_OK;
	}
	return HC_HTTP;
}

/* para otros módulos (el actualizador): una petición GET con httpc, comprobando el certificado */
int dl_fetch(const char *url0, const char *accept, size_t (*wr)(char *, size_t, size_t, void *), void (*tot)(void *, u64), void *u, long *code_out)
{
	if (!hc_ready)
		return DLF_NOCONN;
	char url[1024];
	util_strlcpy(url, url0, sizeof url);
	httpcContext ctx;
	u32 code = 0;
	int e = hc_open(&ctx, url, sizeof url, !t_noverify, 0, accept, &code);
	if (e != HC_OK)
		return e == HC_NOCONN ? DLF_NOCONN : DLF_FAIL;
	util_strlcpy(t_final, url, sizeof t_final);
	t_ctype[0] = 0;
	httpcGetResponseHeader(&ctx, "Content-Type", t_ctype, sizeof t_ctype);
	*code_out = code;
	if (code >= 400) {
		httpcCloseContext(&ctx);
		return DLF_OK;
	}
	u8 *buf = malloc(64 * 1024);
	Result r = -1;
	u32 dl = 0, total = 0, before;
	int out = buf ? DLF_OK : DLF_FAIL;
	while (buf) {
		before = dl;
		r = hc_recv(&ctx, buf, 64 * 1024, 30);
		httpcGetDownloadSizeState(&ctx, &dl, &total);
		if (tot && total)
			tot(u, total);
		if (dl > before && wr((char *)buf, 1, dl - before, u) != dl - before) {
			out = DLF_FAIL;
			break;
		}
		if (r != (Result)HTTPC_RESULTCODE_DOWNLOADPENDING) {
			if (R_FAILED(r))
				out = DLF_FAIL;
			break;
		}
	}
	free(buf);
	httpcCloseContext(&ctx);
	return out;
}

/* petición general con httpc (para la nube): método, cabeceras «Nombre: valor» (lista acabada en
 * NULL), cuerpo opcional y respuesta por wr. Comprueba el certificado. Sigue redirecciones solo en GET */
static int dl_request_curl(int method, const char *url, const char *const *headers, const void *body, size_t blen,
                           size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out);
static void common_opts(CURL *c, char *eb);
static size_t curl_hdr_cb(char *d, size_t sz, size_t nm, void *u);
static CURLSH *SH;

/* servidores con los que httpc no conecta (TLS moderno: Microsoft, por ejemplo): directos a libcurl */
static char NOHC[16][96];
static int NOHC_I;
static LightLock NOHC_L;
static bool NOHC_OK;

static void nohc_key(const char *url, char *h, size_t n)
{
	const char *p = strstr(url, "://");
	p = p ? p + 3 : url;
	size_t l = strcspn(p, "/?#");
	snprintf(h, n, "%.*s", (int)(l < n - 1 ? l : n - 1), p);
}

static bool nohc_has(const char *url)
{
	if (!NOHC_OK)
		return false;
	char h[96];
	nohc_key(url, h, sizeof h);
	bool r = false;
	LightLock_Lock(&NOHC_L);
	for (int i = 0; i < 16 && !r; i++)
		r = NOHC[i][0] && !strcmp(NOHC[i], h);
	LightLock_Unlock(&NOHC_L);
	return r;
}

static void nohc_add(const char *url)
{
	if (!NOHC_OK || nohc_has(url))
		return;
	LightLock_Lock(&NOHC_L);
	nohc_key(url, NOHC[NOHC_I], sizeof NOHC[0]);
	NOHC_I = (NOHC_I + 1) % 16;
	LightLock_Unlock(&NOHC_L);
}

static int dl_request_hc(int method, const char *url0, const char *const *headers, const void *body, size_t blen,
                         size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out);

/* petición general (la nube, los formularios del navegador): con httpc y, si no conecta (su TLS es
 * antiguo y muchos servidores ya no lo aceptan), con libcurl */
int dl_request(int method, const char *url0, const char *const *headers, const void *body, size_t blen,
               size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out)
{
	int r = DLF_NOCONN;
	bool skip = nohc_has(url0) || method == DL_METHOD_PATCH;
	if (!skip && hc_ready)
		r = dl_request_hc(method, url0, headers, body, blen, wr, u, code_out);
	if (r != DLF_NOCONN)
		return r;
	if (!skip)
		util_log("http: httpc no conecta con %.80s: libcurl", url0);
	r = dl_request_curl(method, url0, headers, body, blen, wr, u, code_out);
	if (r == DLF_OK && !skip)
		nohc_add(url0);
	return r;
}

static size_t sink_cb(char *d, size_t s, size_t m, void *u)
{
	(void)d, (void)u;
	return s * m;
}

static int dl_request_curl(int method, const char *url, const char *const *headers, const void *body, size_t blen,
                           size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out)
{
	CURL *c = curl_easy_init();
	if (!c)
		return DLF_FAIL;
	char eb[CURL_ERROR_SIZE] = "";
	struct curl_slist *h = NULL;
	for (int i = 0; headers && headers[i]; i++)
		h = curl_slist_append(h, headers[i]);
	h = curl_slist_append(h, "Expect:"); // sin «100-continue»: algunos servidores no lo contestan
	common_opts(c, eb);
	if (t_ua)
		curl_easy_setopt(c, CURLOPT_USERAGENT, t_ua);
	if (SH)
		curl_easy_setopt(c, CURLOPT_SHARE, SH);
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, method == HTTPC_METHOD_GET ? 1L : 0L);
	if (method == HTTPC_METHOD_POST || method == HTTPC_METHOD_PUT || method == DL_METHOD_PATCH) {
		curl_easy_setopt(c, CURLOPT_POST, 1L);
		curl_easy_setopt(c, CURLOPT_POSTFIELDS, body ? body : "");
		curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)(body ? blen : 0));
	}
	if (method == HTTPC_METHOD_PUT)
		curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "PUT");
	else if (method == DL_METHOD_PATCH)
		curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "PATCH");
	else if (method == HTTPC_METHOD_DELETE)
		curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "DELETE");
	else if (method == HTTPC_METHOD_HEAD)
		curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
	char ck[2048];
	if (t_ck_get && t_ck_get(url, ck, sizeof ck))
		curl_easy_setopt(c, CURLOPT_COOKIE, ck);
	curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, curl_hdr_cb);
	curl_easy_setopt(c, CURLOPT_HEADERDATA, (void *)url);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, wr ? wr : sink_cb);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, u);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 120L);
	CURLcode r = curl_easy_perform(c);
	long code = 0;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	char *ct = NULL;
	curl_easy_getinfo(c, CURLINFO_CONTENT_TYPE, &ct);
	util_strlcpy(t_ctype, ct ? ct : "", sizeof t_ctype);
	curl_easy_cleanup(c);
	curl_slist_free_all(h);
	util_log("http: curl %.80s -> %d, HTTP %ld %s", url, (int)r, code, eb);
	*code_out = code;
	return r == CURLE_OK ? DLF_OK : (r == CURLE_COULDNT_RESOLVE_HOST || r == CURLE_COULDNT_CONNECT) ? DLF_NOCONN : DLF_FAIL;
}

static int dl_request_hc(int method, const char *url0, const char *const *headers, const void *body, size_t blen,
                         size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out)
{
	char url[2048];
	util_strlcpy(url, url0, sizeof url);
	httpcContext ctx;
	u32 code = 0;
	Result r;
	for (int redir = 0;; redir++) {
		if (R_FAILED(httpcOpenContext(&ctx, (HTTPC_RequestMethod)method, url, 0)))
			return DLF_NOCONN;
		httpcSetSSLOpt(&ctx, SSLCOPT_Default);
		httpcSetKeepAlive(&ctx, HTTPC_KEEPALIVE_ENABLED);
		httpcAddRequestHeaderField(&ctx, "User-Agent", t_ua ? t_ua : UA);
		if (t_ck_get) {
			char ck[2048];
			if (t_ck_get(url, ck, sizeof ck))
				httpcAddRequestHeaderField(&ctx, "Cookie", ck);
		}
		for (int i = 0; headers && headers[i]; i++) {
			char name[64];
			const char *c = strchr(headers[i], ':');
			if (!c || c - headers[i] >= (int)sizeof name)
				continue;
			snprintf(name, sizeof name, "%.*s", (int)(c - headers[i]), headers[i]);
			const char *v = c + 1;
			while (*v == ' ')
				v++;
			httpcAddRequestHeaderField(&ctx, name, v);
		}
		if (body && blen)
			httpcAddPostDataRaw(&ctx, (const u32 *)body, blen);
		r = httpcBeginRequest(&ctx);
		if (R_SUCCEEDED(r))
			r = httpcGetResponseStatusCodeTimeout(&ctx, &code, 60ull * 1000000000ull);
		if (R_FAILED(r)) {
			util_log("http: %s -> 0x%08lX", url, (unsigned long)r);
			hc_broken(r);
			httpcCloseContext(&ctx);
			return DLF_NOCONN;
		}
		if (t_ck_set) {
			char sc[1024] = "";
			if (R_SUCCEEDED(httpcGetResponseHeader(&ctx, "Set-Cookie", sc, sizeof sc)) && sc[0])
				t_ck_set(url, sc);
		}
		if (method == HTTPC_METHOD_GET && code >= 300 && code < 400 && code != 304 && redir < 8) {
			char loc[2048] = "";
			httpcGetResponseHeader(&ctx, "Location", loc, sizeof loc);
			httpcCloseContext(&ctx);
			if (!loc[0])
				return DLF_FAIL;
			util_strlcpy(url, loc, sizeof url);
			continue;
		}
		break;
	}
	*code_out = code;
	t_ctype[0] = 0; // (el tipo de la respuesta: para quien lo pida, como el fetch de las páginas)
	httpcGetResponseHeader(&ctx, "Content-Type", t_ctype, sizeof t_ctype);
	u8 *buf = malloc(64 * 1024);
	u32 dl = 0, total = 0, before;
	int out = buf ? DLF_OK : DLF_FAIL;
	while (buf) {
		before = dl;
		r = httpcReceiveDataTimeout(&ctx, buf, 64 * 1024, 60ull * 1000000000ull);
		httpcGetDownloadSizeState(&ctx, &dl, &total);
		if (dl > before && wr && wr((char *)buf, 1, dl - before, u) != dl - before) {
			out = DLF_FAIL;
			break;
		}
		if (r != (Result)HTTPC_RESULTCODE_DOWNLOADPENDING) {
			if (R_FAILED(r))
				out = DLF_FAIL;
			break;
		}
	}
	free(buf);
	httpcCloseContext(&ctx);
	return out;
}

/* una respuesta pequeña entera en memoria (la API de GitHub) */
static int hc_get_mem(const char *url0, const char *accept, Mem *m, long *code_out)
{
	if (!hc_ready)
		return HC_NOCONN;
	char url[1024];
	util_strlcpy(url, url0, sizeof url);
	httpcContext ctx;
	u32 code = 0;
	int e = hc_open(&ctx, url, sizeof url, true, 0, accept, &code);
	if (e != HC_OK)
		return e;
	*code_out = code;
	u8 *buf = malloc(64 * 1024);
	Result r;
	u32 dl = 0, tot = 0, before;
	do {
		before = dl;
		r = buf ? httpcReceiveDataTimeout(&ctx, buf, 64 * 1024, 30ull * 1000000000ull) : -1;
		httpcGetDownloadSizeState(&ctx, &dl, &tot);
		if (buf && dl > before && mem_cb((char *)buf, 1, dl - before, m) != dl - before) {
			r = -1;
			break;
		}
	} while (r == (Result)HTTPC_RESULTCODE_DOWNLOADPENDING && !D.quit && !D.cancel);
	free(buf);
	httpcCloseContext(&ctx);
	return R_FAILED(r) && r != (Result)HTTPC_RESULTCODE_DOWNLOADPENDING ? HC_NET : HC_OK;
}


static int quit_cb(void *u, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
	(void)u, (void)a, (void)b, (void)c, (void)d;
	return D.quit || D.cancel || t_stopped();
}
static int stop_cb(void *u, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
	(void)u, (void)a, (void)b, (void)c, (void)d;
	return D.quit || t_stopped();
}

/* más búfer de recepción en el socket: con el de serie, la consola pide los datos a sorbos */
static int sockopt_cb(void *u, curl_socket_t fd, curlsocktype purpose)
{
	(void)purpose;
	if (!u) // solo las descargas grandes: el búfer de soc:U (1 MB) es para todos los sockets (y el servidor, el
		return CURL_SOCKOPT_OK; // mDNS y el navegador tienen los suyos)
	// 48 KB, como 3dsDL: con 256 KB no quedaba sitio en el búfer de soc:U y la conexión no llegaba a recibir nada (en la
	// consola, «SSL connection timeout» a los 60 s en todas las descargas; en el emulador no pasaba)
	// (64 KB no: con 65536, uno más que la ventana de TCP sin escalado, la consola bajó a 85 KB/s en total)
	int rcv = 48 * 1024, snd = 48 * 1024;
	setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof rcv);
	setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &snd, sizeof snd);
	return CURL_SOCKOPT_OK;
}

/* conexiones y sesiones TLS compartidas entre peticiones (y hilos) del navegador: la segunda
 * petición al mismo servidor reutiliza la conexión o al menos la sesión TLS, sin volver a hacer el
 * saludo entero (en la CPU de la 3DS, segundos por petición) */
static CURLSH *SH;
static LightLock SH_LOCK[CURL_LOCK_DATA_LAST];
static void sh_lock(CURL *h, curl_lock_data d, curl_lock_access a, void *u)
{
	(void)h, (void)a, (void)u;
	LightLock_Lock(&SH_LOCK[d]);
}
static void sh_unlock(CURL *h, curl_lock_data d, void *u)
{
	(void)h, (void)u;
	LightLock_Unlock(&SH_LOCK[d]);
}
static void sh_init(void)
{
	for (int i = 0; i < CURL_LOCK_DATA_LAST; i++)
		LightLock_Init(&SH_LOCK[i]);
	SH = curl_share_init();
	if (!SH)
		return;
	curl_share_setopt(SH, CURLSHOPT_LOCKFUNC, sh_lock);
	curl_share_setopt(SH, CURLSHOPT_UNLOCKFUNC, sh_unlock);
	curl_share_setopt(SH, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
	curl_share_setopt(SH, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
	curl_share_setopt(SH, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
}

/* el cifrado de TLS, en la CPU de la 3DS: sin instrucciones de AES, ChaCha20-Poly1305 descifra bastante más rápido que
 * AES-GCM, y en una descarga por HTTPS es la CPU la que pone el límite. Se ofrece primero (si el mbedTLS lo trae) y
 * detrás van las de siempre, en su orden: el servidor que no la tenga elige otra como antes */
static int FAST_SUITES[96];
static void suites_init(void)
{
	static const int pref[] = {MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256};
	int n = 0;
	for (size_t i = 0; i < sizeof pref / sizeof *pref; i++)
		if (mbedtls_ssl_ciphersuite_from_id(pref[i]))
			FAST_SUITES[n++] = pref[i];
	if (!n) { // (sin ChaCha en este mbedTLS: se deja todo como viene)
		FAST_SUITES[0] = 0;
		return;
	}
	const int *def = mbedtls_ssl_list_ciphersuites();
	for (int i = 0; def && def[i] && n < (int)(sizeof FAST_SUITES / sizeof *FAST_SUITES) - 1; i++)
		if (def[i] != pref[0] && def[i] != pref[1])
			FAST_SUITES[n++] = def[i];
	FAST_SUITES[n] = 0;
	util_log("dl: TLS con ChaCha20-Poly1305 primero (%d cifrados)", n);
}
static CURLcode ssl_ctx_cb(CURL *c, void *conf, void *u)
{
	(void)c, (void)u;
	if (FAST_SUITES[0])
		mbedtls_ssl_conf_ciphersuites((mbedtls_ssl_config *)conf, FAST_SUITES);
	return CURLE_OK;
}

static void common_opts(CURL *c, char *eb)
{
	(void)ssl_ctx_cb; // (los cifrados, en el orden de mbedTLS, como 3dsDL: forzar ChaCha20 primero no ayudaba)
	curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
	curl_easy_setopt(c, CURLOPT_USERAGENT, UA);
	curl_easy_setopt(c, CURLOPT_ERRORBUFFER, eb);
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L);
	curl_easy_setopt(c, CURLOPT_CAINFO, CA_BUNDLE); /* raíces de Mozilla, siempre verificado */
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
	if (t_noverify) // (lo pidió este hilo: contenido público)
		curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L), curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 60L); // (en Old 3DS, el TLS de algunos servidores tarda)
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 64L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 128L * 1024); // (como 3dsDL)
	curl_easy_setopt(c, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); // (cada segundo, aunque no llegue nada: se corta si se dejó)
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, stop_cb);
}

static size_t curl_hdr_cb(char *d, size_t sz, size_t nm, void *u)
{
	size_t n = sz * nm;
	if (t_ck_set && n > 11 && !strncasecmp(d, "Set-Cookie:", 11)) {
		char v[1024];
		size_t l = n - 11 < sizeof v - 1 ? n - 11 : sizeof v - 1;
		memcpy(v, d + 11, l);
		v[l] = 0;
		v[strcspn(v, "\r\n")] = 0;
		t_ck_set((const char *)u, v[0] == ' ' ? v + 1 : v);
	}
	return n;
}

/* como dl_fetch, pero con libcurl (TLS moderno de mbedTLS): para lo que httpc no logra */
int dl_fetch_curl(const char *url, const char *accept, size_t (*wr)(char *, size_t, size_t, void *), void *u, long *code_out)
{
	CURL *c = curl_easy_init();
	if (!c)
		return DLF_FAIL;
	char eb[CURL_ERROR_SIZE] = "", acc[160];
	snprintf(acc, sizeof acc, "Accept: %s", accept ? accept : "*/*");
	struct curl_slist *h = curl_slist_append(NULL, acc);
	if (t_ua)
		h = curl_slist_append(h, "Accept-Language: es-ES,es;q=0.9,en;q=0.7");
	common_opts(c, eb);
	if (t_ua)
		curl_easy_setopt(c, CURLOPT_USERAGENT, t_ua);
	if (SH)
		curl_easy_setopt(c, CURLOPT_SHARE, SH);
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, ""); // gzip/deflate: baja menos y libcurl lo descomprime
	char ck[2048];
	if (t_ck_get && t_ck_get(url, ck, sizeof ck))
		curl_easy_setopt(c, CURLOPT_COOKIE, ck);
	curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, curl_hdr_cb);
	curl_easy_setopt(c, CURLOPT_HEADERDATA, (void *)url);
	curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, wr);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, u);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, quit_cb);
	CURLcode r = curl_easy_perform(c);
	long code = 0;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	char *eff = NULL;
	curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &eff);
	if (eff)
		util_strlcpy(t_final, eff, sizeof t_final);
	char *ct = NULL;
	curl_easy_getinfo(c, CURLINFO_CONTENT_TYPE, &ct);
	util_strlcpy(t_ctype, ct ? ct : "", sizeof t_ctype);
	curl_easy_cleanup(c);
	curl_slist_free_all(h);
	util_log("dl: curl %.80s -> %d, HTTP %ld %s", url, (int)r, code, eb);
	*code_out = code;
	t_noresolve = r == CURLE_COULDNT_RESOLVE_HOST;
	return r == CURLE_OK ? DLF_OK : (r == CURLE_COULDNT_RESOLVE_HOST || r == CURLE_COULDNT_CONNECT) ? DLF_NOCONN : DLF_FAIL;
}

static const char *curl_err(CURLcode r, long code)
{
	if (r == CURLE_COULDNT_RESOLVE_HOST || r == CURLE_COULDNT_CONNECT || r == CURLE_OPERATION_TIMEDOUT)
		return "offline";
	if (r == CURLE_PEER_FAILED_VERIFICATION || r == CURLE_SSL_CONNECT_ERROR || r == CURLE_SSL_CACERT_BADFILE)
		return "tls";
	if (r != CURLE_OK)
		return "net";
	if (code == 404 || code == 410)
		return "not_found";
	if (code == 403 || code == 429)
		return "denied";
	if (code >= 400)
		return "http";
	return NULL;
}

/* github.com/dueño/repo[/releases[/latest|/tag/x]] → el .cia de esa release
 * (los enlaces directos, /releases/download/…, se bajan tal cual) */
static const char *github_resolve(DlItem *it, char *url, size_t un, char *name, size_t nn)
{
	const char *p = NULL;
	if (!strncasecmp(it->url, "https://github.com/", 19))
		p = it->url + 19;
	else if (!strncasecmp(it->url, "http://github.com/", 18))
		p = it->url + 18;
	if (!p || strstr(p, "/releases/download/") || strstr(p, "/raw/") || strstr(p, "/archive/") || strstr(p, "/blob/"))
		return NULL;
	char owner[100], repo[100], rest[300] = "";
	if (sscanf(p, "%99[^/]/%99[^/?#]%299s", owner, repo, rest) < 2)
		return NULL;
	size_t rl = strlen(repo);
	if (rl > 4 && !strcmp(repo + rl - 4, ".git"))
		repo[rl - 4] = 0;
	char api[400];
	const char *tag = strstr(rest, "/releases/tag/");
	if (tag) {
		char t[120];
		snprintf(t, sizeof t, "%s", tag + 14);
		t[strcspn(t, "/?#")] = 0;
		snprintf(api, sizeof api, "https://api.github.com/repos/%s/%s/releases/tags/%s", owner, repo, t);
	} else if (!rest[0] || rest[0] == '?' || rest[0] == '#' || !strncmp(rest, "/releases", 9))
		snprintf(api, sizeof api, "https://api.github.com/repos/%s/%s/releases/latest", owner, repo);
	else
		return NULL; // otra página de GitHub: se baja tal cual
	Mem m = {NULL, 0, 512 * 1024};
	long code = 0;
	int hr = hc_get_mem(api, "application/vnd.github+json", &m, &code);
	util_log("dl: github %s -> httpc %d, HTTP %ld", api, hr, code);
	const char *e = hr == HC_OK ? curl_err(CURLE_OK, code) : hr == HC_NOCONN ? "?" : "net";
	if (e && strcmp(e, "?")) {
		free(m.p);
		return e;
	}
	if (e) { // httpc no conectó: con libcurl
	free(m.p);
	m.p = NULL, m.n = 0;
	CURL *c = curl_easy_init();
	if (!c)
		return "net";
	char eb[CURL_ERROR_SIZE] = "";
	struct curl_slist *h = curl_slist_append(NULL, "Accept: application/vnd.github+json");
	common_opts(c, eb);
	curl_easy_setopt(c, CURLOPT_URL, api);
	curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mem_cb);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, quit_cb);
	CURLcode r = curl_easy_perform(c);
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	curl_easy_cleanup(c);
	curl_slist_free_all(h);
	util_log("dl: github %s -> curl %d, HTTP %ld %s", api, (int)r, code, eb);
	e = curl_err(r, code);
	if (e) {
		free(m.p);
		return e;
	}
	}
	cJSON *j = cJSON_Parse(m.p ? m.p : "");
	free(m.p);
	const cJSON *a, *assets = cJSON_GetObjectItemCaseSensitive(j, "assets");
	bool found = false;
	cJSON_ArrayForEach(a, assets)
	{
		const cJSON *n = cJSON_GetObjectItemCaseSensitive(a, "name"), *u = cJSON_GetObjectItemCaseSensitive(a, "browser_download_url");
		if (!cJSON_IsString(n) || !cJSON_IsString(u))
			continue;
		size_t l = strlen(n->valuestring);
		if (l > 4 && !strcasecmp(n->valuestring + l - 4, ".cia")) {
			util_strlcpy(url, u->valuestring, un);
			util_strlcpy(name, n->valuestring, nn);
			found = true;
			break;
		}
	}
	cJSON_Delete(j);
	return found ? NULL : "no_cia";
}

/* ---------------------------------------------------------------- bajar */

typedef struct {
	DlItem *snap;      /* copia de trabajo (fuera del cerrojo) */
	char part[700];
	FILE *f;
	u64 base;          /* lo que ya había (al reanudar) */
	long status;
	bool ranged;       /* el servidor respondió 206 */
	bool accept_ranges;
	char cd_name[256]; /* de Content-Disposition */
	int xid;
	u64 t_last, d_last, speed;
	u64 t_log, d_log;  /* el registro: cada 5 s, lo que llegó (para ver los parones) */
	bool no_space;
	bool too_big;      /* 4 GB o más: no cabe en un archivo de la SD (FAT32) */
	/* instalar mientras baja: primero se juntan los primeros KB para saber qué CIA es */
	int smode;         /* SM_* */
	bool autoins;      /* CIA pedido desde la consola, bajado en varias conexiones a la SD: se instala solo y se borra */
	u8 *hb;
	size_t hn;
	InsStream *is;
	char serr[24];
	u64 sdone;         /* lo que ya recibió AM */
	bool blocked;      /* un título del sistema: ni se instala ni se guarda */
	u64 t0;            /* cuándo empezó (para la velocidad media del registro) */
	int conns;         /* conexiones a la vez (1, o más si se partió) */
	u8 *wb;            /* con una conexión, lo que llega se junta aquí y va a la SD (o a AM) en bloques de 256 KB, como 3dsDL */
	size_t wn;
	u64 wpos;          /* en qué punto del archivo va wb[0] */
	struct SdW *sw;    /* con una conexión a la SD: el hilo que escribe, para que la red no espere a la tarjeta */
} Job;

/* en el registro (net.log), cada 5 s: cuánto llegó en ese rato, para ver si la velocidad va a tirones */
static void dl_log_rate(Job *j, u64 now, u64 done, int conns)
{
	if (!j->t_log) {
		j->t_log = now, j->d_log = done;
		return;
	}
	if (now - j->t_log < 5000)
		return;
	u64 dd = done > j->d_log ? done - j->d_log : 0;
	util_log("dl: %llu KB en %llu ms (%llu KB/s), mostrado %llu KB/s, %d conexiones, %llu de %llu KB", (unsigned long long)(dd / 1024),
	         (unsigned long long)(now - j->t_log), (unsigned long long)(dd * 1000 / (now - j->t_log) / 1024),
	         (unsigned long long)(j->speed / 1024), conns, (unsigned long long)(done / 1024),
	         (unsigned long long)(j->snap ? j->snap->total / 1024 : 0));
	j->t_log = now, j->d_log = done;
}

enum { SM_FILE, SM_PROBE, SM_STREAM };
#define SM_HEAD_MAX (128 * 1024)

static void cd_filename(const char *v, char *out, size_t n)
{
	const char *p = ci_find(v, "filename*=");
	char tmp[400] = "";
	if (p) {
		p += 10;
		const char *q = strstr(p, "''");
		p = q ? q + 2 : p;
		snprintf(tmp, sizeof tmp, "%.*s", (int)strcspn(p, ";\r\n"), p);
		util_url_decode(tmp);
	} else if ((p = ci_find(v, "filename="))) {
		p += 9;
		if (*p == '"') {
			p++;
			snprintf(tmp, sizeof tmp, "%.*s", (int)strcspn(p, "\"\r\n"), p);
		} else
			snprintf(tmp, sizeof tmp, "%.*s", (int)strcspn(p, ";\r\n"), p);
	}
	const char *b = strrchr(tmp, '/');
	b = b ? b + 1 : tmp;
	const char *b2 = strrchr(b, '\\');
	b = b2 ? b2 + 1 : b;
	size_t o = 0;
	for (; *b && o + 1 < n; b++)
		out[o++] = (unsigned char)*b < 32 || strchr("\\/:*?\"<>|", *b) ? '_' : *b;
	out[o] = 0;
	while (o && (out[o - 1] == '.' || out[o - 1] == ' '))
		out[--o] = 0;
}

static size_t head_cb(char *d, size_t s, size_t m, void *u)
{
	Job *j = u;
	size_t k = s * m;
	char line[512];
	snprintf(line, sizeof line, "%.*s", (int)(k < sizeof line - 1 ? k : sizeof line - 1), d);
	if (!strncasecmp(line, "HTTP/", 5)) { // empieza otra respuesta (redirección): se olvida lo anterior
		const char *sp = strchr(line, ' ');
		j->status = sp ? strtol(sp + 1, NULL, 10) : 0;
		j->accept_ranges = false;
		j->cd_name[0] = 0;
	} else if (!strncasecmp(line, "Content-Disposition:", 20))
		cd_filename(line + 20, j->cd_name, sizeof j->cd_name);
	else if (!strncasecmp(line, "Accept-Ranges:", 14) && ci_find(line + 14, "bytes"))
		j->accept_ranges = true;
	else if (!strncasecmp(line, "Content-Range:", 14))
		j->accept_ranges = true;
	return k;
}

static size_t file_write(Job *j, const char *d, size_t k);
static size_t job_store(Job *j, const char *d, size_t k);
static void dl_mark(u32 id, bool installing);

static size_t body_cb(char *d, size_t s, size_t m, void *u)
{
	Job *j = u;
	size_t k = s * m;
	if (j->smode == SM_STREAM)
		return job_store(j, d, k);
	if (j->smode == SM_PROBE) {
		u8 *nb = realloc(j->hb, j->hn + k);
		if (!nb)
			return 0;
		memcpy(nb + j->hn, d, k);
		j->hb = nb, j->hn += k;
		int need = ins_stream_need(j->hb, j->hn);
		if (need >= 0 && need <= SM_HEAD_MAX && (size_t)need > j->hn)
			return k; // aún no se sabe: se sigue juntando
		if (need >= 0 && need <= SM_HEAD_MAX)
			j->is = ins_stream_begin(j->hb, j->hn, j->serr, sizeof j->serr);
		if (j->is) {
			j->smode = SM_STREAM;
			dl_mark(j->snap->id, true);
			bool ok = ins_stream_write(j->is, j->hb, j->hn, j->serr, sizeof j->serr);
			j->sdone = j->hn;
			free(j->hb), j->hb = NULL, j->hn = 0;
			return ok ? k : 0;
		}
		if (!strcmp(j->serr, "system_title")) {
			j->blocked = true;
			return 0;
		}
		// no es un CIA o ahora no se puede (otra instalación, i3DS…): se guarda y se ofrece al terminar
		j->smode = SM_FILE;
		if (j->snap->total > DL_MAX_FILE) { // (y no cabe en un archivo de la SD)
			j->too_big = true;
			return 0;
		}
		size_t hn = j->hn;
		u8 *hb = j->hb;
		j->hb = NULL, j->hn = 0;
		size_t w = file_write(j, (const char *)hb, hn);
		free(hb);
		return w == hn ? k : 0;
	}
	return file_write(j, d, k);
}

/* el motor de 3dsDL (download_engine.cpp: store y flush), igual: lo que llega se junta en un búfer propio de 256 KB y,
 * cuando se llena, va de una vez a su sitio del archivo (fseeko y fwrite, sin el búfer de stdio) o a AM */
#define DL_FILE_BUF (256 * 1024) /* (FileBufferSize de 3dsDL) */

/* con una conexión, a la SD: la red no espera a la tarjeta. Lo que llega se junta en bloques de 256 KB (como 3dsDL) y
 * cada bloque lleno pasa a una cola de SDW_N que escribe otro hilo; solo si la cola se llena (la SD va más lenta que la
 * red durante más de un par de segundos) la conexión espera. Antes, cada parón de la SD (de 0,7 a casi 3 s en un CIA
 * de 3 GB) paraba también la descarga. Al empezar, el hilo reserva el archivo entero, para que no se trocee */
#define SDW_N 8
typedef struct SdW {
	Thread th;
	LightLock lk;
	CondVar cv;
	u8 *buf[SDW_N];
	size_t n[SDW_N];
	u64 off[SDW_N];
	int head, cnt;    /* los bloques en cola: de head, cnt seguidos (el de head, mientras se escribe, sigue contando) */
	bool quit, err;
	FILE *f;
	u64 total, end;   /* el tamaño a reservar; hasta dónde se ha escrito de verdad */
} SdW;

static void sdw_thread(void *a)
{
	SdW *w = a;
	if (w->total) {
		u64 t0 = util_ms();
		ftruncate(fileno(w->f), (off_t)w->total);
		u64 ms = util_ms() - t0;
		if (ms >= 200)
			util_log("dl: reservar %llu KB en la SD tardó %llu ms (mientras ya bajaba)", (unsigned long long)(w->total >> 10), (unsigned long long)ms);
	}
	LightLock_Lock(&w->lk);
	for (;;) {
		while (!w->cnt && !w->quit)
			CondVar_Wait(&w->cv, &w->lk);
		if (!w->cnt)
			break;
		int h = w->head;
		LightLock_Unlock(&w->lk);
		u64 t0 = util_ms();
		bool ok = !w->err && fseeko(w->f, (off_t)w->off[h], SEEK_SET) == 0 && fwrite(w->buf[h], 1, w->n[h], w->f) == w->n[h];
		u64 ms = util_ms() - t0;
		if (ms >= 500)
			util_log("dl: escribir en la SD tardó %llu ms (la descarga sigue)", (unsigned long long)ms);
		LightLock_Lock(&w->lk);
		if (!ok)
			w->err = true;
		else if (w->off[h] + w->n[h] > w->end)
			w->end = w->off[h] + w->n[h];
		w->head = (h + 1) % SDW_N, w->cnt--;
		CondVar_Broadcast(&w->cv);
	}
	LightLock_Unlock(&w->lk);
}

static s32 sdw_prio(void); /* (la del hilo de la SD de varias conexiones) */

/* el hilo y sus bloques; NULL si no hay memoria (entonces se escribe como antes, en la misma conexión) */
static SdW *sdw_start(FILE *f, u64 total, u64 from)
{
	SdW *w = calloc(1, sizeof *w);
	if (!w)
		return NULL;
	for (int i = 0; i < SDW_N; i++)
		if (!(w->buf[i] = malloc(DL_FILE_BUF))) {
			for (int k = 0; k < i; k++)
				free(w->buf[k]);
			free(w);
			return NULL;
		}
	LightLock_Init(&w->lk);
	CondVar_Init(&w->cv);
	w->f = f, w->total = total, w->end = from; // (al reanudar, lo de antes ya estaba)
	w->th = threadCreate(sdw_thread, w, 16 * 1024, sdw_prio(), -2, false);
	if (!w->th) {
		for (int i = 0; i < SDW_N; i++)
			free(w->buf[i]);
		free(w);
		return NULL;
	}
	return w;
}

/* lo que queda, a la SD; el archivo, recortado a lo escrito (si se cortó a medias, para reanudar desde ahí) */
static bool sdw_stop(SdW *w)
{
	LightLock_Lock(&w->lk);
	w->quit = true;
	CondVar_Broadcast(&w->cv);
	LightLock_Unlock(&w->lk);
	threadJoin(w->th, U64_MAX);
	threadFree(w->th);
	bool ok = !w->err;
	if (w->total && w->end < w->total)
		ftruncate(fileno(w->f), (off_t)w->end);
	for (int i = 0; i < SDW_N; i++)
		free(w->buf[i]);
	free(w);
	return ok;
}

static bool job_flush(Job *j)
{
	if (!j->wn)
		return true;
	if (j->sw) { // a la cola del hilo de la SD; se sigue llenando el bloque siguiente en cuanto esté libre
		SdW *w = j->sw;
		size_t n = j->wn;
		j->wn = 0;
		LightLock_Lock(&w->lk);
		int t = (w->head + w->cnt) % SDW_N;
		w->n[t] = n, w->off[t] = j->wpos, w->cnt++;
		CondVar_Broadcast(&w->cv);
		while (w->cnt == SDW_N && !w->err) // (la cola llena: la SD va por detrás; se espera a que libere uno)
			CondVar_Wait(&w->cv, &w->lk);
		bool ok = !w->err;
		j->wb = w->buf[(w->head + w->cnt) % SDW_N];
		LightLock_Unlock(&w->lk);
		j->wpos += n;
		return ok;
	}
	size_t n = j->wn;
	j->wn = 0;
	if (j->smode == SM_STREAM) {
		if (!ins_stream_write(j->is, j->wb, n, j->serr, sizeof j->serr))
			return false;
		j->sdone += n;
		return true;
	}
	if (!j->f)
		return false;
	u64 t0 = util_ms();
	size_t w = fseeko(j->f, (off_t)j->wpos, SEEK_SET) == 0 ? fwrite(j->wb, 1, n, j->f) : 0;
	if (util_ms() - t0 >= 500) // (en el registro: escribir en la SD tardó)
		util_log("dl: escribir en la SD tardó %llu ms", (unsigned long long)(util_ms() - t0));
	if (w != n)
		return false;
	j->wpos += n;
	return true;
}

static size_t job_store(Job *j, const char *d, size_t k)
{
	if (!j->wb && !(j->wb = malloc(DL_FILE_BUF)))
		return 0;
	size_t left = k;
	while (left) {
		size_t c = DL_FILE_BUF - j->wn < left ? DL_FILE_BUF - j->wn : left;
		memcpy(j->wb + j->wn, d, c);
		j->wn += c, d += c, left -= c;
		if (j->wn == DL_FILE_BUF && !job_flush(j))
			return 0;
	}
	return k;
}

static size_t file_write(Job *j, const char *d, size_t k)
{
	if (!j->f) { // primeros datos: 206 sigue donde se quedó; 200 empieza de cero
		char sp[720];
		snprintf(sp, sizeof sp, "sdmc:%s", j->part);
		j->ranged = j->status == 206 && j->base > 0;
		if (!j->ranged)
			j->base = 0;
		j->f = fopen(sp, j->ranged ? "r+b" : "w+b");
		if (!j->f)
			return 0;
		setvbuf(j->f, NULL, _IONBF, 0); // (como 3dsDL: ya se escribe en bloques de 256 KB, el de stdio solo añadiría una copia)
		j->wpos = j->base;
		u64 tot = j->snap->total > j->base && j->snap->total <= DL_MAX_FILE ? j->snap->total : 0;
		if (!j->wn && (j->sw = sdw_start(j->f, tot, j->base))) { // (a la SD en otro hilo; el búfer, el primero de su cola)
			free(j->wb);
			j->wb = j->sw->buf[0];
		}
	}
	return job_store(j, d, k);
}

static int prog_cb(void *u, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un)
{
	(void)ut, (void)un;
	Job *j = u;
	if (j->status >= 200 && j->status < 300 && dt > 0) {
		u64 total = (j->status == 206 ? j->base : 0) + (u64)dt;
		if (j->snap->total != total) {
			j->snap->total = total;
			state_lock();
			Xfer *x = xfer_get(j->xid);
			if (x)
				x->total = total;
			state_unlock();
			u64 fr = 0, tot = 0, have = (j->status == 206 ? j->base : 0) + (u64)dn;
			if (total > DL_MAX_FILE && j->smode == SM_FILE) { // como 3dsDL: se avisa enseguida, no al llegar a los 4 GB
				j->too_big = true;
				return 1;
			}
			if (fsx_space(&fr, &tot) && fr < total - have + 512 * 1024) {
				j->no_space = true;
				return 1;
			}
		}
	}
	u64 done = (j->ranged || (j->status == 206) ? j->base : 0) + (u64)dn;
	u64 now = util_ms();
	if (now - j->t_last >= 500) {
		u64 dd = done > j->d_last ? done - j->d_last : 0;
		u64 sp = dd * 1000 / (now - j->t_last ? now - j->t_last : 1);
		j->speed = j->speed ? (j->speed * 3 + sp) / 4 : sp;
		j->t_last = now, j->d_last = done;
		dl_log_rate(j, now, done, 1);
		lock();
		DlItem *it = find(j->snap->id);
		if (it) {
			it->done = done, it->total = j->snap->total, it->speed = j->speed, it->conns = 1;
			D.rev++;
		}
		unlock();
		state_lock();
		xfer_progress(j->xid, done);
		state_unlock();
	}
	return D.quit || D.pause || D.cancel;
}

static void dl_mark(u32 id, bool installing)
{
	lock();
	DlItem *it = find(id);
	if (it) {
		it->installing = installing;
		D.rev++;
	}
	unlock();
}

/* comprueba el MD5 o SHA-256 del archivo; 1 coincide, 0 no */
static int check_hash(const char *path, const char *want)
{
	char sp[720];
	snprintf(sp, sizeof sp, "sdmc:%s", path);
	FILE *f = fopen(sp, "rb");
	u8 *b = malloc(64 * 1024);
	if (!f || !b) {
		if (f)
			fclose(f);
		free(b);
		return 0;
	}
	bool md5 = strlen(want) == 32;
	Md5 m;
	Sha256 s;
	md5_init(&m);
	sha256_init(&s);
	size_t n;
	while ((n = fread(b, 1, 64 * 1024, f)) > 0 && !D.quit)
		md5 ? md5_update(&m, b, n) : sha256_update(&s, b, n);
	fclose(f);
	free(b);
	u8 d[32];
	char hex[65];
	if (md5) {
		md5_final(&m, d);
		digest_hex(d, 16, hex);
	} else {
		sha256_final(&s, d);
		digest_hex(d, 32, hex);
	}
	return !strcmp(hex, want);
}

static void set_state(u32 id, int st, const char *err, const DlItem *snap)
{
	lock();
	DlItem *it = find(id);
	if (it) {
		it->st = st;
		util_strlcpy(it->err, err ? err : "", sizeof it->err);
		if (snap) {
			it->done = snap->done, it->total = snap->total, it->speed = 0, it->conns = 0, it->resumable = snap->resumable;
			util_strlcpy(it->name, snap->name, sizeof it->name);
			util_strlcpy(it->path, snap->path, sizeof it->path);
			it->hash_ok = snap->hash_ok;
			it->after_done = snap->after_done;
		}
	}
	D.rev++;
	unlock();
}

/* final de una descarga que se instalaba mientras bajaba (o de un título del sistema, que se corta) */
static void stream_done(DlItem *s, Job *j, CURLcode r, long code, const char *gname, const char *url)
{
	bool ok = !j->blocked && r == CURLE_OK && (!code || (code >= 200 && code < 300)) && !D.cancel && !D.quit && !j->no_space;
	const char *ie = j->is ? ins_stream_end(j->is, ok) : NULL;
	j->is = NULL;
	s->resumable = false;
	s->installing = false;
	s->done = j->sdone;
	util_log("dl: %s -> instalando al bajar: %s (%llu bytes)", url, j->blocked ? "sistema" : ok ? (ie ? ie : "ok") : "cortado",
	         (unsigned long long)j->sdone);
	int xs = XS_FAILED;
	if (j->blocked)
		set_state(s->id, DL_FAIL, "system_title", s);
	else if (D.cancel) {
		set_state(s->id, DL_CANCELED, NULL, s);
		xs = XS_CANCELED;
	} else if (!ok)
		set_state(s->id, DL_FAIL, j->no_space ? "no_space" : j->serr[0] ? j->serr : (curl_err(r == CURLE_HTTP_RETURNED_ERROR ? CURLE_OK : r, code) ?: "net"), s);
	else if (ie)
		set_state(s->id, DL_FAIL, ie, s);
	else {
		char nm[256];
		util_strlcpy(nm, s->fixed_name ? s->name : gname[0] ? gname : j->cd_name[0] ? j->cd_name : s->name[0] ? s->name : "descarga", sizeof nm);
		if (!s->fixed_name && !j->cd_name[0] && !gname[0] && !s->name[0])
			name_from_url(url, nm, sizeof nm);
		util_strlcpy(s->name, nm, sizeof s->name);
		s->total = j->sdone;
		s->installed = true;
		s->after_done = true;
		s->path[0] = 0;
		xs = XS_DONE;
		state_lock();
		event_add(EV_FETCH, nm, s->host, j->sdone);
		event_add(EV_INSTALL, nm, s->device[0] ? s->device : s->host, j->sdone);
		state_unlock();
		if (!s->fixed_name) // (los enlaces de la Nube caducan: no se guardan)
			hist_add(s->url, nm, s->host, j->sdone, true);
		set_state(s->id, DL_DONE, NULL, s);
	}
	lock();
	DlItem *it = find(s->id);
	if (it) {
		it->installing = false;
		it->installed = s->installed;
	}
	unlock();
	state_lock();
	xfer_progress(j->xid, j->sdone);
	xfer_end(j->xid, xs);
	state_unlock();
}

/* ---------------------------------------------------------------- bajar en varias conexiones
 * Como 3dsDL: un archivo grande de un servidor que acepta rangos se baja en PAR_N trozos a la vez, cada uno con su
 * conexión (la CPU de la 3DS hace el TLS de una a la vez, pero mientras una espera a la red otra descifra). Cada
 * trozo junta 256 KB y los escribe en su sitio del archivo, que se reserva entero al principio. No vale para instalar
 * mientras baja (AM necesita los datos en orden). Si algo no cuadra, se baja como siempre, con una sola conexión */
#define PAR_N 4           /* Old 3DS */
#define PAR_N_NEW 6       /* New 3DS: 6, todas en un solo hilo (en el tercer núcleo). Antes de sockwait.c, 6 en dos hilos
                             no pasaban de 550 KB/s, pero era por el poll que bloqueaba soc:U, no por las conexiones */
#define PAR_MAX 6
#define PAR_MIN (4u << 20)     /* desde 4 MB */
#define PAR_BUF (256 * 1024)
#define PAR_STEAL (2u << 20)   /* una conexión que acaba antes ayuda con lo que le queda a la más atrasada, si son 2 MB o más */

/* En la New 3DS, lo que frena una descarga por HTTPS es descifrar: un solo núcleo lo hace todo. Ahí las conexiones se
 * reparten entre dos hilos: el de las descargas (núcleo 2) y otro en el núcleo de la app, por detrás de la interfaz
 * (que casi todo el fotograma espera a la pantalla y le deja la CPU libre) */
static bool PAR_N3DS;
static s32 PAR_PRIO = 0x30; /* la de la interfaz */
static s32 sdw_prio(void) { return PAR_PRIO - 2; }

/* En el núcleo de la app (Old 3DS, o si no se pudo el 2), el hilo de las descargas va por delante de la interfaz, y
 * mientras conecta (el TLS es casi todo cálculo) la dejaba sin CPU casi un segundo: al empezar una descarga o al mirar un
 * enlace de GitHub. Mientras conecta va por detrás; con los datos ya llegando, otra vez por delante */
static bool D_core0;

static void dl_lowprio(bool low)
{
	if (D_core0)
		svcSetThreadPriority(CUR_THREAD_HANDLE, low ? PAR_PRIO + 1 : PAR_PRIO - 1);
}


typedef struct ParConn {
	CURL *c;
	u64 at, end;   /* lo que falta: [at, end] (at: lo próximo que llega) */
	u64 got;       /* lo que ha traído en total (para el progreso) */
	u64 bstart;    /* dónde va lo que hay en buf */
	u8 *buf;       /* el que se está llenando: uno de los dos de bufs */
	u8 *bufs[2];   /* mientras uno se escribe en la SD (en el hilo que escribe), el otro sigue recibiendo */
	volatile bool pend[2]; /* ese búfer está en la cola o escribiéndose */
	size_t bn;
	int tries;
	int w;         /* el hilo que la lleva */
	bool done, bad, live;
	bool orphan;   /* no pudo seguir (p. ej. no conectó): lo suyo lo termina la próxima que acabe */
	struct ParCtx *p;
} ParConn;

typedef struct ParCtx {
	FILE *f;
	volatile bool io_err, stop;
	CiaPeek *pk;   /* un CIA: su icono y su nombre, en cuanto pasan */
	LightLock lk;  /* at, end, got, done y live de todas (otro hilo puede quedarse con el final de una) */
	LightLock io;  /* el archivo y el vistazo al CIA */
	ParConn *k;
	int nk;
	const char *url;
	CURLSH *psh;
	volatile CURLcode res;
	/* la escritura en la SD va en su propio hilo: las conexiones no esperan a la tarjeta (ni unas a otras por ella) */
	LightLock wlk;
	CondVar wcv;
	struct { u8 *buf; u64 off; size_t n; struct ParConn *k; int bi; } wq[2 * PAR_MAX];
	int wh, wn;
	bool wbusy, wquit;
	Thread wth;
	u64 w_ms, w_bytes; /* lo que tardó la SD y cuánto escribió (para el registro) */
	/* la velocidad, sumando todas las conexiones: cada medio segundo, desde el hilo que pase por ahí */
	u64 ui_t, smp_t[8], smp_d[8];
	int smp_n;
	bool tls_logged;
	bool lowp; // con la prioridad bajada mientras se conectan (ver dl_lowprio)
	volatile bool rsv; /* ya se reservó el archivo: hasta entonces, nada de util_log desde las conexiones (escribe en la
	                    * SD y se queda esperando detrás de la reserva, con todas las conexiones paradas) */
	Job *j;
	u64 total;
} ParCtx;

static void par_fail(ParCtx *p, CURLcode r)
{
	LightLock_Lock(&p->lk);
	if (p->res == CURLE_OK)
		p->res = r;
	LightLock_Unlock(&p->lk);
}

static bool par_write_now(ParConn *k)
{
	ParCtx *p = k->p;
	u64 t0 = util_ms();
	LightLock_Lock(&p->io);
	u64 t1 = util_ms();
	bool ok = fseeko(p->f, (off_t)k->bstart, SEEK_SET) == 0 && fwrite(k->buf, 1, k->bn, p->f) == k->bn;
	LightLock_Unlock(&p->io);
	u64 t2 = util_ms();
	if (t2 - t0 >= 500) // (en el registro: escribir en la SD tardó; con la espera por el cerrojo aparte)
		util_log("dl: escribir %u KB en %llu MB tardó %llu ms (%llu esperando a otra conexión)", (unsigned)(k->bn / 1024),
		         (unsigned long long)(k->bstart >> 20), (unsigned long long)(t2 - t1), (unsigned long long)(t1 - t0));
	if (!ok) {
		p->io_err = true;
		return false;
	}
	k->bstart += k->bn, k->bn = 0;
	return true;
}

static void par_trunc(ParCtx *p)
{
	u64 t0 = util_ms();
	LightLock_Lock(&p->io);
	ftruncate(fileno(p->f), (off_t)p->total);
	LightLock_Unlock(&p->io);
	p->rsv = true;
	u64 ms = util_ms() - t0;
	if (ms >= 200)
		util_log("dl: reservar %llu KB en la SD tardó %llu ms (mientras ya bajaba)", (unsigned long long)(p->total >> 10), (unsigned long long)ms);
}

static void par_writer(void *a)
{
	ParCtx *p = a;
	/* el archivo entero, de una vez (para que no se trocee en la SD): aquí y no antes de empezar, porque con uno grande
	 * la tarjeta tarda segundos en reservarlo (721 MB: ~3 s) y las conexiones esperaban; ahora ya están bajando */
	par_trunc(p);
	LightLock_Lock(&p->wlk);
	for (;;) {
		while (!p->wn && !p->wquit)
			CondVar_Wait(&p->wcv, &p->wlk);
		if (!p->wn)
			break;
		int h = p->wh;
		u8 *buf = p->wq[h].buf;
		u64 off = p->wq[h].off;
		size_t n = p->wq[h].n;
		ParConn *k = p->wq[h].k;
		int bi = p->wq[h].bi;
		p->wh = (h + 1) % (2 * PAR_MAX), p->wn--, p->wbusy = true;
		LightLock_Unlock(&p->wlk);
		u64 t0 = util_ms();
		LightLock_Lock(&p->io);
		bool ok = !p->io_err && fseeko(p->f, (off_t)off, SEEK_SET) == 0 && fwrite(buf, 1, n, p->f) == n;
		LightLock_Unlock(&p->io);
		u64 t1 = util_ms();
		if (t1 - t0 >= 500)
			util_log("dl: escribir %u KB en %llu MB tardó %llu ms", (unsigned)(n / 1024), (unsigned long long)(off >> 20), (unsigned long long)(t1 - t0));
		LightLock_Lock(&p->wlk);
		if (!ok)
			p->io_err = true;
		k->pend[bi] = false;
		p->wbusy = false;
		p->w_ms += t1 - t0, p->w_bytes += n;
		CondVar_Broadcast(&p->wcv);
	}
	LightLock_Unlock(&p->wlk);
}

/* lo que hay en el búfer, a la cola de la SD; se sigue con el otro búfer en cuanto esté libre */
static bool par_flush(ParConn *k)
{
	if (!k->bn)
		return true;
	ParCtx *p = k->p;
	if (!p->wth || !k->bufs[1])
		return par_write_now(k);
	LightLock_Lock(&p->wlk);
	int bi = k->buf == k->bufs[0] ? 0 : 1, o = bi ^ 1;
	int t = (p->wh + p->wn) % (2 * PAR_MAX);
	p->wq[t].buf = k->buf, p->wq[t].off = k->bstart, p->wq[t].n = k->bn, p->wq[t].k = k, p->wq[t].bi = bi;
	p->wn++;
	k->pend[bi] = true;
	CondVar_Broadcast(&p->wcv);
	while (k->pend[o] && !p->io_err) // (los dos llenos: espera a que la SD termine el otro)
		CondVar_Wait(&p->wcv, &p->wlk);
	bool ok = !p->io_err;
	LightLock_Unlock(&p->wlk);
	k->buf = k->bufs[o];
	k->bstart += k->bn, k->bn = 0;
	return ok;
}

/* hasta que la SD haya escrito todo lo que hay en la cola */
static void par_drain(ParCtx *p)
{
	if (!p->wth)
		return;
	LightLock_Lock(&p->wlk);
	while (p->wn || p->wbusy)
		CondVar_Wait(&p->wcv, &p->wlk);
	LightLock_Unlock(&p->wlk);
}

/* la velocidad que se ve: lo que llegó en los últimos 3 s, entre todas las conexiones, medido cada medio segundo */
static LightLock RATE_LK = 1;
static void par_rate(ParCtx *p, u64 now, u64 done)
{
	Job *j = p->j;
	LightLock_Lock(&RATE_LK);
	int n = p->smp_n < 7 ? p->smp_n : 7;
	for (int i = n; i > 0; i--)
		p->smp_t[i] = p->smp_t[i - 1], p->smp_d[i] = p->smp_d[i - 1];
	p->smp_t[0] = now, p->smp_d[0] = done;
	if (p->smp_n < 8)
		p->smp_n++;
	int o = p->smp_n - 1 < 6 ? p->smp_n - 1 : 6; // (la de hace ~3 s, o la más vieja que haya)
	if (o > 0 && now > p->smp_t[o])
		j->speed = (done - p->smp_d[o]) * 1000 / (now - p->smp_t[o]);
	if (p->rsv && j->t_log && now - j->t_log >= 5000) {
		LightLock_Lock(&p->wlk);
		u64 wm = p->w_ms, wb = p->w_bytes;
		p->w_ms = p->w_bytes = 0;
		LightLock_Unlock(&p->wlk);
		util_log("dl: la SD tardó %llu ms en escribir %llu KB de esos %llu ms", (unsigned long long)wm, (unsigned long long)(wb / 1024),
		         (unsigned long long)(now - j->t_log));
	}
	if (p->rsv)
		dl_log_rate(j, now, done, p->nk);
	LightLock_Unlock(&RATE_LK);
	lock();
	DlItem *it = find(j->snap->id);
	if (it) {
		it->done = done, it->total = p->total, it->speed = j->speed, it->conns = (u8)p->nk;
		D.rev++;
	}
	unlock();
	state_lock();
	xfer_progress(j->xid, done);
	Xfer *x = xfer_get(j->xid);
	if (x) // (la misma cifra en todas partes)
		x->speed = j->speed;
	state_unlock();
}

static size_t par_body(char *d, size_t sz, size_t nm, void *u)
{
	ParConn *k = u;
	ParCtx *p = k->p;
	size_t all = sz * nm, n = all;
	long code = 0;
	curl_easy_getinfo(k->c, CURLINFO_RESPONSE_CODE, &code);
	if (code != 206) { // (el servidor no respetó el rango: este trozo no vale)
		k->bad = true;
		return 0;
	}
	LightLock_Lock(&p->lk); // (lo que llega se aparta ya: otra conexión solo puede quedarse con lo que venga detrás)
	if (k->at > k->end) // (más de lo pedido, o el final se lo quedó otra: lo de sobra, fuera)
		n = 0;
	else if (k->at + n > k->end + 1)
		n = (size_t)(k->end + 1 - k->at);
	u64 at = k->at;
	k->at += n, k->got += n;
	u64 now = util_ms(), done = 0;
	bool rate = p->j && now - p->ui_t >= 500;
	if (rate) {
		p->ui_t = now;
		for (int i = 0; i < p->nk; i++)
			done += p->k[i].got;
	}
	bool tls = !p->tls_logged && p->rsv;
	if (tls)
		p->tls_logged = true;
	bool up = false;
	if (p->lowp && rate) { // todas ya bajando: otra vez por delante de la interfaz
		up = true;
		for (int i = 0; i < p->nk; i++)
			if (p->k[i].live && !p->k[i].got)
				up = false;
		if (up)
			p->lowp = false;
	}
	LightLock_Unlock(&p->lk);
	if (up)
		dl_lowprio(false);
	if (tls) { // (una vez por descarga: con qué cifrado va, que en la CPU de la 3DS no da igual)
		struct curl_tlssessioninfo *ti = NULL;
		if (curl_easy_getinfo(k->c, CURLINFO_TLS_SSL_PTR, &ti) == CURLE_OK && ti && ti->backend == CURLSSLBACKEND_MBEDTLS && ti->internals)
			util_log("dl: %s, %s", mbedtls_ssl_get_version(ti->internals), mbedtls_ssl_get_ciphersuite(ti->internals));
	}
	if (rate)
		par_rate(p, now, done);
	if (D.quit || D.pause || D.cancel) { // (sin esperar a que el hilo 0 salga de curl, que puede tardar segundos)
		p->stop = true;
		par_fail(p, CURLE_ABORTED_BY_CALLBACK);
		return 0;
	}
	if (p->pk && n) {
		LightLock_Lock(&p->io);
		ins_peek_feed(p->pk, at, d, n);
		LightLock_Unlock(&p->io);
	}
	for (size_t o = 0; o < n;) {
		size_t c = PAR_BUF - k->bn < n - o ? PAR_BUF - k->bn : n - o;
		memcpy(k->buf + k->bn, d + o, c);
		k->bn += c, o += c;
		if (k->bn == PAR_BUF && !par_flush(k))
			return 0;
	}
	// otra conexión se quedó con el final de este trozo: lo suyo ya está, se corta aquí (si no, bajaría lo mismo dos veces)
	return n < all ? 0 : all;
}

static size_t par_probe_hdr(char *d, size_t s, size_t m, void *u)
{
	Job *j = u;
	size_t k = s * m;
	char line[512];
	snprintf(line, sizeof line, "%.*s", (int)(k < sizeof line - 1 ? k : sizeof line - 1), d);
	if (!strncasecmp(line, "HTTP/", 5)) {
		const char *sp = strchr(line, ' ');
		j->status = sp ? strtol(sp + 1, NULL, 10) : 0;
		j->cd_name[0] = 0, j->snap->total = 0;
	} else if (!strncasecmp(line, "Content-Disposition:", 20))
		cd_filename(line + 20, j->cd_name, sizeof j->cd_name);
	else if (!strncasecmp(line, "Content-Range:", 14)) { // «bytes 0-0/12345»
		const char *sl = strchr(line, '/');
		if (sl && sl[1] != '*')
			j->snap->total = strtoull(sl + 1, NULL, 10);
	}
	return k;
}
static size_t par_sink(char *d, size_t s, size_t m, void *u)
{
	(void)d;
	return ((Job *)u)->status == 206 ? s * m : 0; // (si no respeta el rango mandaría el archivo entero: se corta ya)
}

static CURL *par_easy(ParConn *k, char *eb)
{
	CURL *c = curl_easy_init();
	if (!c)
		return NULL;
	common_opts(c, eb);
	if (k->p->psh) // (la sesión TLS de la primera: las demás se ahorran el saludo entero, que en la 3DS son segundos)
		curl_easy_setopt(c, CURLOPT_SHARE, k->p->psh);
	curl_easy_setopt(c, CURLOPT_SOCKOPTDATA, (void *)1);
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 1L);
	curl_easy_setopt(c, CURLOPT_URL, k->p->url);
	char rg[64];
	LightLock_Lock(&k->p->lk);
	snprintf(rg, sizeof rg, "%llu-%llu", (unsigned long long)k->at, (unsigned long long)k->end);
	k->bstart = k->at, k->bn = 0, k->bad = false;
	LightLock_Unlock(&k->p->lk);
	curl_easy_setopt(c, CURLOPT_RANGE, rg);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, par_body);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, k);
	k->c = c;
	return c;
}

/* un hilo: sus conexiones en su propio curl_multi. El 0 (el de las descargas) también lleva el progreso y mira si se
 * canceló; sigue hasta que acaba el otro */
typedef struct ParW {
	ParCtx *p;
	int w;
	CURLM *mh;
	Thread th;
	volatile bool alive;
	char eb[CURL_ERROR_SIZE];
	Job *j; /* solo el 0 */
	u64 total;
} ParW;

static ParW *PAR_OTHER; /* el hilo 1, si lo hay (para que el 0 sepa si sigue) */

static bool par_add(ParW *W, ParConn *kc)
{
	if (!par_easy(kc, W->eb))
		return false;
	if (curl_multi_add_handle(W->mh, kc->c) != CURLM_OK) {
		curl_easy_cleanup(kc->c);
		kc->c = NULL;
		return false;
	}
	return true;
}

static void par_work(ParW *W)
{
	ParCtx *p = W->p;
	ParConn *k = p->k;
	int running = 1;
	for (;;) {
		bool other = false;
		if (W->w == 0 && PAR_OTHER) {
			LightLock_Lock(&p->lk);
			other = PAR_OTHER->alive;
			LightLock_Unlock(&p->lk);
		}
		if (p->res != CURLE_OK || p->stop || (!running && !other))
			break;
		u64 tp0 = util_ms();
		if (curl_multi_perform(W->mh, &running) != CURLM_OK) {
			par_fail(p, CURLE_RECV_ERROR);
			break;
		}
		u64 tp1 = util_ms();
		if (tp1 - tp0 >= 700 && W->p->rsv) // (en el registro: un parón dentro de curl, p. ej. un saludo TLS o la SD)
			util_log("dl: hilo %d, %llu ms seguidos dentro de curl (%d conexiones vivas)", W->w, (unsigned long long)(tp1 - tp0), running);
		CURLMsg *msg;
		int left;
		while ((msg = curl_multi_info_read(W->mh, &left))) {
			if (msg->msg != CURLMSG_DONE)
				continue;
			ParConn *kc = NULL;
			for (int i = 0; i < p->nk; i++)
				if (k[i].w == W->w && k[i].c == msg->easy_handle) // (solo las suyas: las del otro hilo, ni mirarlas)
					kc = &k[i];
			if (!kc)
				continue;
			CURLcode cr = msg->data.result;
			curl_multi_remove_handle(W->mh, kc->c);
			curl_easy_cleanup(kc->c);
			kc->c = NULL;
			if (!par_flush(kc)) {
				par_fail(p, CURLE_WRITE_ERROR);
				break;
			}
			bool steal = false, fin;
			LightLock_Lock(&p->lk);
			kc->live = false;
			fin = kc->at > kc->end; // (lo suyo, entero; o cortado a propósito porque otra se quedó con el final)
			if (fin) {
				kc->done = true;
				// primero, lo de una que no pudo seguir (si la hay): se queda con ello entero
				for (int i = 0; i < p->nk && !steal; i++)
					if (k[i].orphan) {
						kc->at = k[i].at, kc->end = k[i].end, kc->tries = 0, kc->done = false, kc->live = true;
						k[i].orphan = false, k[i].done = true;
						steal = true;
					}
			}
			if (fin && !steal) {
				// ayuda a la que más le falte, sea de este hilo o del otro: se queda con la segunda mitad (alineada a 64 KB)
				ParConn *m = NULL;
				for (int i = 0; i < p->nk; i++)
					if (k[i].live && !k[i].done && k[i].end >= k[i].at && (!m || k[i].end - k[i].at > m->end - m->at))
						m = &k[i];
				if (m && m->end + 1 - m->at >= PAR_STEAL) {
					u64 mid = (m->at + (m->end + 1 - m->at) / 2 + 0xFFFF) & ~(u64)0xFFFF;
					if (mid > m->at && mid <= m->end) {
						kc->at = mid, kc->end = m->end, kc->tries = 0, kc->done = false, kc->live = true;
						m->end = mid - 1;
						steal = true;
					}
				}
			} else if (!kc->bad && kc->tries < 3)
				kc->live = true; // (otra vez, desde donde se quedó)
			else if (!kc->bad) { // no hay manera (p. ej. la consola no da para otra conexión): si otras siguen, lo suyo queda para ellas
				for (int i = 0; i < p->nk && !kc->orphan; i++)
					if (&k[i] != kc && k[i].live)
						kc->orphan = true;
				if (kc->orphan)
					util_log("dl: trozo %d (%llu-%llu) no pudo seguir (%s); lo termina otra conexión", (int)(kc - k),
					         (unsigned long long)kc->at, (unsigned long long)kc->end, curl_easy_strerror(cr));
			}
			LightLock_Unlock(&p->lk);
			if (kc->orphan)
				continue;
			if (fin && !steal)
				continue;
			if (!fin && !kc->live) {
				CURLcode e = kc->bad ? CURLE_RANGE_ERROR : cr != CURLE_OK ? cr : CURLE_PARTIAL_FILE;
				util_log("dl: trozo %d (%llu-%llu) falló: %s", (int)(kc - k), (unsigned long long)kc->at, (unsigned long long)kc->end,
				         curl_easy_strerror(e));
				par_fail(p, e);
				break;
			}
			if (!fin)
				kc->tries++;
			if (par_add(W, kc))
				running = 1;
			else {
				LightLock_Lock(&p->lk);
				kc->live = false;
				LightLock_Unlock(&p->lk);
				par_fail(p, CURLE_OUT_OF_MEMORY);
			}
		}
		if (p->io_err)
			par_fail(p, CURLE_WRITE_ERROR);
		if (W->w == 0) { // el progreso y la velocidad ya los lleva par_body (cada medio segundo, venga de la conexión que venga)
			if (D.quit || D.pause || D.cancel || t_stopped()) {
				p->stop = true;
				par_fail(p, CURLE_ABORTED_BY_CALLBACK);
				break;
			}
		}
		if (running)
			curl_multi_poll(W->mh, NULL, 0, 100, NULL);
		else
			svcSleepThread(50 * 1000000ll); // (las suyas ya acabaron: espera al otro hilo)
	}
	// lo que quede en marcha, fuera (aquí, en su hilo: cada curl_multi solo lo toca el suyo)
	for (int i = 0; i < p->nk; i++)
		if (k[i].w == W->w && k[i].c) {
			curl_multi_remove_handle(W->mh, k[i].c);
			if (p->res == CURLE_OK)
				par_flush(&k[i]);
			curl_easy_cleanup(k[i].c);
			k[i].c = NULL;
		}
}

static void par_thread(void *a)
{
	ParW *W = a;
	par_work(W);
	LightLock_Lock(&W->p->lk);
	W->alive = false;
	LightLock_Unlock(&W->p->lk);
}

static LightLock PSH_LOCK[CURL_LOCK_DATA_LAST];
static void psh_lock(CURL *h, curl_lock_data d, curl_lock_access a, void *u)
{
	(void)h, (void)a, (void)u;
	LightLock_Lock(&PSH_LOCK[d]);
}
static void psh_unlock(CURL *h, curl_lock_data d, void *u)
{
	(void)h, (void)u;
	LightLock_Unlock(&PSH_LOCK[d]);
}

static bool par_download_in(Job *j, const char *url0, CURLcode *r_out, long *code_out, char *eff, size_t en, char *eb, CURLSH *psh);

/* devuelve true si se encargó (r y code dicen cómo acabó); false: no se puede partir, se baja como siempre.
 * La conexión y la sesión TLS de la primera pregunta se quedan en psh: el primer trozo sigue por la misma conexión y
 * los demás reanudan la sesión en vez de negociarla desde cero */
static bool par_download(Job *j, const char *url0, CURLcode *r_out, long *code_out, char *eff, size_t en, char *eb)
{
	static bool locks;
	if (!locks) {
		for (int i = 0; i < CURL_LOCK_DATA_LAST; i++)
			LightLock_Init(&PSH_LOCK[i]);
		locks = true;
	}
	CURLSH *psh = curl_share_init();
	if (psh) {
		curl_share_setopt(psh, CURLSHOPT_LOCKFUNC, psh_lock); // (en la New 3DS la usan dos hilos)
		curl_share_setopt(psh, CURLSHOPT_UNLOCKFUNC, psh_unlock);
		curl_share_setopt(psh, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
		curl_share_setopt(psh, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
		curl_share_setopt(psh, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT); // (todas van en un solo hilo)
	}
	bool r = par_download_in(j, url0, r_out, code_out, eff, en, eb, psh);
	if (psh)
		curl_share_cleanup(psh);
	return r;
}

/* el icono de un CIA, al empezar: va tras el código (o al final, en su «meta»), y con varias conexiones llegaba casi al
 * acabar. Se piden aparte esos pocos KB (la cabecera, la de la NCCH, la del ExeFS y el SMDH) */
typedef struct {
	CiaPeek *pk;
	u64 at;
} PeekRd;

static size_t peek_wr(char *d, size_t s, size_t m, void *u)
{
	PeekRd *r = u;
	size_t n = s * m;
	ins_peek_feed(r->pk, r->at, d, n);
	r->at += n;
	return n;
}

static void par_peek_early(CiaPeek *pk, const char *url, u64 total, CURLSH *psh, char *eb)
{
	u64 at;
	u32 len;
	for (int i = 0; i < 5 && ins_peek_want(pk, &at, &len) && !D.quit && !D.cancel; i++) {
		if (!len || at + len > total)
			break;
		CURL *c = curl_easy_init();
		if (!c)
			break;
		char rg[48];
		snprintf(rg, sizeof rg, "%llu-%llu", (unsigned long long)at, (unsigned long long)(at + len - 1));
		PeekRd r = {pk, at};
		common_opts(c, eb);
		if (psh)
			curl_easy_setopt(c, CURLOPT_SHARE, psh);
		curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
		curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
		curl_easy_setopt(c, CURLOPT_URL, url);
		curl_easy_setopt(c, CURLOPT_RANGE, rg);
		curl_easy_setopt(c, CURLOPT_TIMEOUT, 10L);
		curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, peek_wr);
		curl_easy_setopt(c, CURLOPT_WRITEDATA, &r);
		CURLcode e = curl_easy_perform(c);
		long code = 0;
		curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
		curl_easy_cleanup(c);
		if (e != CURLE_OK || code != 206)
			break;
	}
}

static bool par_download_in(Job *j, const char *url0, CURLcode *r_out, long *code_out, char *eff, size_t en, char *eb, CURLSH *psh)
{
	// 1. ¿acepta rangos y cuánto ocupa? (un byte, siguiendo las redirecciones: la dirección final es la que se usa)
	CURL *c = curl_easy_init();
	if (!c)
		return false;
	common_opts(c, eb);
	if (psh)
		curl_easy_setopt(c, CURLOPT_SHARE, psh);
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
	curl_easy_setopt(c, CURLOPT_URL, url0);
	curl_easy_setopt(c, CURLOPT_RANGE, "0-0");
	curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, par_probe_hdr);
	curl_easy_setopt(c, CURLOPT_HEADERDATA, j);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, par_sink);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, j);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 1L);
	j->snap->total = 0, j->status = 0;
	CURLcode pr = curl_easy_perform(c);
	char url[2048] = "";
	char *ce = NULL;
	curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &ce);
	util_strlcpy(url, ce ? ce : url0, sizeof url);
	curl_easy_cleanup(c);
	u64 total = j->snap->total;
	if (j->smode == SM_PROBE) { // (pedido desde la consola: lo que puede ser un CIA se mira al acabar, por si se instala)
		char nm[256];
		util_strlcpy(nm, j->cd_name, sizeof nm);
		if (!nm[0])
			name_from_url(url, nm, sizeof nm);
		const char *dot = strrchr(nm, '.');
		if (!dot || !strcasecmp(dot, ".cia") || strlen(dot) > 6) {
			/* Como 3dsDL: primero se descarga, sea lo que sea (en varias conexiones si se puede), y al acabar, si es
			 * un CIA, la consola pregunta si instalarlo. Ya no se instala mientras baja: no se sabía aún si era una app */
			util_log("dl: «%s» puede ser un CIA: a la SD, y al acabar se pregunta", nm);
			j->autoins = true;
		}
	}
	if (pr != CURLE_OK || j->status != 206 || total < PAR_MIN) {
		util_log("dl: sin partir (%s): rango %ld, %llu bytes", pr == CURLE_OK ? "no acepta rangos o es pequeño" : curl_easy_strerror(pr), j->status,
		         (unsigned long long)total);
		j->status = 0, j->snap->total = 0;
		return false;
	}
	util_strlcpy(eff, url, en);
	j->smode = SM_FILE;
	if (total > DL_MAX_FILE) {
		j->too_big = true;
		*r_out = CURLE_WRITE_ERROR, *code_out = 206;
		return true;
	}
	u64 fr = 0, tot = 0;
	if (fsx_space(&fr, &tot) && fr < total + 512 * 1024) {
		j->no_space = true;
		*r_out = CURLE_WRITE_ERROR, *code_out = 206;
		return true;
	}
	// 2. el archivo, entero desde ya; y los trozos (alineados a 64 KB)
	char sp[720];
	snprintf(sp, sizeof sp, "sdmc:%s", j->part);
	ParConn k[PAR_MAX];
	memset(k, 0, sizeof k);
	ParCtx pc;
	memset(&pc, 0, sizeof pc);
	pc.f = fopen(sp, "wb");
	pc.pk = j->autoins ? ins_peek_new() : NULL;
	if (pc.pk)
		par_peek_early(pc.pk, url, total, psh, eb);
	LightLock_Init(&pc.lk);
	LightLock_Init(&pc.io);
	LightLock_Init(&pc.wlk);
	CondVar_Init(&pc.wcv);
	pc.k = k, pc.url = url, pc.psh = psh, pc.res = CURLE_OK, pc.j = j, pc.total = total, pc.lowp = D_core0;
	if (!pc.f) {
		ins_peek_free(pc.pk);
		*r_out = CURLE_WRITE_ERROR, *code_out = 206;
		return true;
	}
	setvbuf(pc.f, NULL, _IONBF, 0); // (ya se escribe en bloques de 256 KB)
	// (el tamaño se reserva en el hilo de la SD, ya con las conexiones bajando: par_writer)
	state_lock();
	Xfer *x = xfer_get(j->xid);
	if (x)
		x->total = total;
	state_unlock();
	int want = PAR_N3DS ? PAR_N_NEW : PAR_N, nw = 1; // (todas en el hilo de las descargas, como 3dsDL)
	ParW W[2];
	memset(W, 0, sizeof W);
	bool ok = true;
	for (int w = 0; w < nw; w++) {
		W[w].p = &pc, W[w].w = w, W[w].j = j, W[w].total = total, W[w].alive = true;
		if (!(W[w].mh = curl_multi_init()))
			ok = w > 0, nw = w; // (sin el segundo, todo en uno)
	}
	u64 piece = (total / want + 0xFFFF) & ~(u64)0xFFFF;
	int nk = 0;
	for (int i = 0; i < want && ok; i++) {
		u64 a = (u64)i * piece;
		if (a >= total)
			break;
		k[i].p = &pc, k[i].w = i % nw, k[i].at = a, k[i].end = (i == want - 1 || a + piece >= total ? total : a + piece) - 1;
		k[i].live = true;
		nk = pc.nk = i + 1;
		k[i].bufs[1] = malloc(PAR_BUF); // (sin el segundo, esa conexión escribe ella misma, como antes)
		if (!(k[i].buf = k[i].bufs[0] = malloc(PAR_BUF)) || !par_add(&W[k[i].w], &k[i]))
			k[i].live = false, ok = false;
	}
	j->conns = nk;
	if (!ok)
		pc.res = CURLE_OUT_OF_MEMORY;
	// 3. todos a la vez; el progreso es la suma; un trozo que se corta, se vuelve a pedir desde donde iba (3 veces)
	if (ok) // (antes de que el hilo de la SD empiece a reservar: luego el registro tendría que esperarle)
		util_log("dl: %d conexiones en %d hilo%s", nk, nw, nw > 1 ? "s" : "");
	if (ok) // (la SD, en su hilo: por delante de la interfaz, que casi todo el rato está esperando a la tarjeta)
		pc.wth = threadCreate(par_writer, &pc, 16 * 1024, PAR_PRIO - 2, -2, false);
	if (ok && !pc.wth)
		par_trunc(&pc); // (sin ese hilo, aquí mismo, como antes)
	PAR_OTHER = NULL;
	if (ok && nw == 2) {
		W[1].th = threadCreate(par_thread, &W[1], 64 * 1024, PAR_PRIO + 1, 0, false);
		if (W[1].th)
			PAR_OTHER = &W[1];
		else { // (no se pudo: sus conexiones pasan al hilo 0)
			for (int i = 0; i < nk; i++)
				if (k[i].w == 1 && k[i].c) {
					curl_multi_remove_handle(W[1].mh, k[i].c);
					k[i].w = 0;
					curl_multi_add_handle(W[0].mh, k[i].c);
				}
			W[1].alive = false;
		}
	}
	par_work(&W[0]);
	if (PAR_OTHER) {
		threadJoin(W[1].th, U64_MAX);
		threadFree(W[1].th);
		PAR_OTHER = NULL;
	}
	for (int i = 0; i < nk; i++) // (las que no llegaron a un hilo, por un fallo al empezar)
		if (k[i].c) {
			curl_multi_remove_handle(W[k[i].w].mh, k[i].c);
			curl_easy_cleanup(k[i].c);
			k[i].c = NULL;
		}
	for (int w = 0; w < 2; w++)
		if (W[w].mh)
			curl_multi_cleanup(W[w].mh);
	if (pc.wth) { // lo que quede en la cola, a la SD; y el hilo, fuera
		par_drain(&pc);
		LightLock_Lock(&pc.wlk);
		pc.wquit = true;
		CondVar_Broadcast(&pc.wcv);
		LightLock_Unlock(&pc.wlk);
		threadJoin(pc.wth, U64_MAX);
		threadFree(pc.wth);
		pc.wth = NULL;
	}
	for (int i = 0; i < nk; i++)
		free(k[i].bufs[0]), free(k[i].bufs[1]);
	CURLcode res = pc.res;
	if (pc.io_err && res == CURLE_OK)
		res = CURLE_WRITE_ERROR;
	bool all = res == CURLE_OK;
	for (int i = 0; i < nk && all; i++)
		all = k[i].done;
	if (res == CURLE_OK && !all)
		res = CURLE_PARTIAL_FILE;
	if (fclose(pc.f) != 0 && res == CURLE_OK)
		res = CURLE_WRITE_ERROR;
	ins_peek_free(pc.pk);
	if (res != CURLE_OK) // (partido no se puede seguir luego: al pausar o fallar, se empieza de nuevo)
		remove(sp);
	j->accept_ranges = false; // (que no se intente reanudar sobre un archivo reservado entero)
	j->status = 200, j->snap->total = total;
	*r_out = res, *code_out = res == CURLE_OK ? 206 : 0;
	return true;
}

/* con una conexión, el motor de descarga de 3dsDL tal cual (download_engine.cpp: configure y el bucle de download):
 * libcurl con curl_multi, que cada 100 ms como mucho mira lo que llegó, si se canceló y cuánto va, con sus mismas
 * opciones; lo que llega va a la SD en bloques de 256 KB (job_store). Solo cambia la interfaz */
static CURLcode dl_single(Job *j, const char *url, long *code_out, char *eff, size_t en, char *eb)
{
	CURL *c = curl_easy_init();
	if (!c)
		return CURLE_FAILED_INIT;
	common_opts(c, eb);
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
	curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
	curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 30L);  // (connectTimeoutSeconds de 3dsDL)
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);  // se rinde si en 60 s no llega ni un byte por segundo
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);  // (stallTimeoutSeconds)
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 1L);       // (3dsDL no usa la función de progreso: lo mira en el bucle)
	curl_easy_setopt(c, CURLOPT_SOCKOPTDATA, (void *)1); // socket de 48 KB, como 3dsDL (SocketBufferSize)
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);   // (las descargas, como en FBI: sin comprobar el certificado)
	curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
	curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, head_cb);
	curl_easy_setopt(c, CURLOPT_HEADERDATA, j);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, body_cb);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, j);
	if (j->base)
		curl_easy_setopt(c, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)j->base);
	CURLcode r = CURLE_FAILED_INIT;
	CURLM *m = curl_multi_init();
	if (m && curl_multi_add_handle(m, c) == CURLM_OK) {
		r = CURLE_OK;
		for (bool done = false; !done;) {
			int running = 0;
			curl_multi_perform(m, &running);
			CURLMsg *msg;
			int left;
			while ((msg = curl_multi_info_read(m, &left)))
				if (msg->msg == CURLMSG_DONE)
					r = msg->data.result, done = true;
			if (done)
				break;
			curl_off_t dt = -1, dn = 0;
			curl_easy_getinfo(c, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &dt);
			curl_easy_getinfo(c, CURLINFO_SIZE_DOWNLOAD_T, &dn);
			if (prog_cb(j, dt > 0 ? dt : 0, dn, 0, 0)) {
				r = CURLE_ABORTED_BY_CALLBACK;
				break;
			}
			if (!running)
				break;
			curl_multi_poll(m, NULL, 0, 100, NULL); // (PollMilliseconds)
		}
		curl_multi_remove_handle(m, c);
	}
	if (m)
		curl_multi_cleanup(m);
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, code_out);
	char *ce = NULL;
	curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &ce);
	if (ce)
		util_strlcpy(eff, ce, en);
	curl_easy_cleanup(c);
	return r;
}

static void run(DlItem *s)
{
	Job j = {0};
	j.snap = s;
	part_path(s->id, s->dir, j.part, sizeof j.part);
	char url[2048], gname[256] = "";
	util_strlcpy(url, s->url, sizeof url);
	dl_lowprio(true);
	const char *e = github_resolve(s, url, sizeof url, gname, sizeof gname);
	if (e) {
		set_state(s->id, DL_FAIL, e, NULL);
		return;
	}
	if (gname[0]) {
		util_strlcpy(s->name, gname, sizeof s->name);
		set_state(s->id, DL_RUN, NULL, s);
	}
	if (fsx_mkdirs(s->dir) < 0) {
		set_state(s->id, DL_FAIL, "io", NULL);
		return;
	}
	bool d;
	u64 have = 0;
	if (s->resumable && fsx_stat(j.part, &d, &have) == 0 && !d)
		j.base = have;
	// pedido desde la consola, sin suma que comprobar y desde el principio: un .cia se instala mientras baja
	if ((s->after & DLA_STREAM) && (s->after & DLA_INSTALL) && !s->hash[0] && !j.base)
		j.smode = SM_PROBE;
	if (s->after & DLA_STREAM) // (su nombre y su icono, si es un CIA, para la pantalla de descarga)
		ins_info_reset();
	state_lock();
	j.xid = xfer_begin(XF_FETCH, s->name[0] ? s->name : s->host, s->host, s->total);
	state_unlock();
	j.t_last = j.t0 = util_ms();
	j.d_last = j.base;
	j.conns = 1;
	char eb[CURL_ERROR_SIZE] = "";
	CURLcode r = CURLE_FAILED_INIT;
	long code = 0;
	char eff[1024] = "";
	// grande, desde el principio y para guardar (no para instalar mientras baja): en varias conexiones si se puede
	// (si ya falló una vez, el reintento va con una conexión, como 3dsDL: hay redes y consolas que no dan para varias)
	bool par = !j.base && !s->tries && (j.smode == SM_FILE || j.smode == SM_PROBE) && par_download(&j, url, &r, &code, eff, sizeof eff, eb);
	dl_lowprio(false);
	if (!par && j.smode == SM_PROBE) // (con una conexión, igual: a la SD, y al acabar se mira si es un CIA)
		j.smode = SM_FILE, j.autoins = true;
	const char *engine = "curl, en varias conexiones";
	if (!par) { // con una conexión: el motor de 3dsDL
		engine = "curl, como 3dsDL";
		j.status = 0, j.accept_ranges = false, j.cd_name[0] = 0;
		r = dl_single(&j, url, &code, eff, sizeof eff, eb);
	}
	if (!j.cd_name[0] && eff[0] && !gname[0]) // el nombre del enlace final (tras las redirecciones)
		name_from_url(eff, j.cd_name, sizeof j.cd_name);
	if (j.smode == SM_PROBE && j.hn) { // tan pequeño que no llegó a saberse qué era: a la SD
		j.smode = SM_FILE;
		if (file_write(&j, (const char *)j.hb, j.hn) != j.hn)
			r = CURLE_WRITE_ERROR;
	}
	free(j.hb);
	j.hb = NULL;
	if (!job_flush(&j) && r == CURLE_OK) // lo que quedaba en el búfer (como 3dsDL al cerrar la conexión)
		r = CURLE_WRITE_ERROR;
	if (j.sw) { // (los bloques son del hilo de la SD: se liberan con él)
		if (!sdw_stop(j.sw) && r == CURLE_OK)
			r = CURLE_WRITE_ERROR;
		j.sw = NULL;
	} else
		free(j.wb);
	j.wb = NULL;
	if (j.smode == SM_STREAM || j.blocked) {
		stream_done(s, &j, r, code, gname, url);
		return;
	}
	bool wrote_ok = true;
	if (j.f)
		wrote_ok = fclose(j.f) == 0;
	j.f = NULL;
	s->resumable = j.accept_ranges;
	u64 got = j.base;
	{
		bool dd;
		u64 sz;
		if (fsx_stat(j.part, &dd, &sz) == 0)
			got = sz;
	}
	s->done = got;
	u64 el = util_ms() - j.t0;
	util_log("dl: %s -> %s %d, HTTP %ld, %llu bytes en %llu.%llu s (%llu KB/s, %d conexiones) %s", url, engine, (int)r, code, (unsigned long long)got,
	         (unsigned long long)(el / 1000), (unsigned long long)(el / 100 % 10), (unsigned long long)((got - j.base) * 1000 / (el ? el : 1) / 1024),
	         j.conns, eb);
	char sp[720];
	snprintf(sp, sizeof sp, "sdmc:%s", j.part);
	int xs = XS_FAILED;
	if (D.cancel) {
		remove(sp);
		set_state(s->id, DL_CANCELED, NULL, s);
		xs = XS_CANCELED;
	} else if (D.pause) {
		set_state(s->id, DL_PAUSED, NULL, s);
		xs = XS_PAUSED;
	} else if (j.no_space || j.too_big) {
		remove(sp);
		set_state(s->id, DL_FAIL, j.too_big ? "too_big" : "no_space", s);
	} else if (r != CURLE_OK || !wrote_ok || (code && (code < 200 || code >= 300))) {
		const char *er = !wrote_ok || r == CURLE_WRITE_ERROR ? "io" : curl_err(r == CURLE_HTTP_RETURNED_ERROR ? CURLE_OK : r, code);
		if (!s->resumable)
			remove(sp);
		set_state(s->id, DL_FAIL, er ? er : "net", s);
	} else {
		// listo: su nombre (si ya existe, «x (2)»), la comprobación y lo de después
		char nm[256];
		util_strlcpy(nm, s->fixed_name ? s->name : gname[0] ? gname : j.cd_name[0] ? j.cd_name : s->name[0] ? s->name : "descarga", sizeof nm);
		if (!fsx_name_ok(nm))
			util_strlcpy(nm, "descarga", sizeof nm);
		if (j.autoins) { // se bajó a la SD «por si era un CIA»: se mira la cabecera (0x2020) y, si lo es, que se llame .cia
			FILE *hf = fopen(sp, "rb");
			u32 hs = 0;
			if (hf) {
				if (fread(&hs, 4, 1, hf) != 1)
					hs = 0;
				fclose(hf);
			}
			size_t ln = strlen(nm);
			bool named = (ln > 4 && !strcasecmp(nm + ln - 4, ".cia")) || (ln > 5 && !strcasecmp(nm + ln - 5, ".zcia"));
			if (hs != 0x2020 && !named)
				j.autoins = false;
			else if (!named && ln + 4 < sizeof nm)
				strcat(nm, ".cia");
		}
		util_strlcpy(s->name, nm, sizeof s->name);
		ops_free_name(s->path, sizeof s->path, s->dir, nm);
		char fp[720];
		snprintf(fp, sizeof fp, "sdmc:%s", s->path);
		if (rename(sp, fp) != 0) {
			remove(sp);
			set_state(s->id, DL_FAIL, "io", s);
		} else {
			s->total = got;
			if (s->hash[0])
				s->hash_ok = check_hash(s->path, s->hash);
			xs = XS_DONE;
			state_lock();
			event_add(EV_FETCH, nm, s->host, got);
			event_set_path(s->path);
			state_unlock();
			if (!s->fixed_name) // el historial de descargas (los enlaces de la Nube caducan: no se guardan)
				hist_add(s->url, nm, s->host, got, false);
			size_t l = strlen(nm);
			bool cia = (l > 4 && !strcasecmp(nm + l - 4, ".cia")) || (l > 5 && !strcasecmp(nm + l - 5, ".zcia")), /* (.zcia: se descomprime al instalarlo) */
			     zip = l > 4 && !strcasecmp(nm + l - 4, ".zip");
			if (s->hash_ok != 0 && (s->after & DLA_INSTALL) && cia && strlen(s->path) < 256) {
				char err[24] = "";
				int iid = ins_request(s->path, s->device[0] ? s->device : s->host, true, err, sizeof err);
				if (iid < 0) // (si no, queda pendiente: la consola pregunta si instalarlo, como 3dsDL)
					util_strlcpy(s->err, err, sizeof s->err);
				else
					ins_mark_fetched(iid);
				s->after_done = true;
			} else if (s->hash_ok != 0 && (s->after & DLA_UNZIP) && zip) {
				for (int k = 0; k < 600 && !D.quit; k++) { // si hay otro ZIP en marcha, se espera a que acabe
					int zr = zipjob_extract(s->path, false, s->device[0] ? s->device : s->host);
					if (zr != ZIP_BUSY) {
						if (zr != ZIP_OK)
							util_strlcpy(s->err, "unzip", sizeof s->err);
						break;
					}
					svcSleepThread(1000 * 1000000ll);
				}
				s->after_done = true;
			}
			set_state(s->id, DL_DONE, s->err[0] ? s->err : NULL, s);
		}
	}
	state_lock();
	xfer_progress(j.xid, got);
	xfer_end(j.xid, xs);
	state_unlock();
}

/* un corte de la red (el Wi-Fi que se va un momento, un servidor que no contesta) no la da por perdida: vuelve a la cola
 * y lo intenta sola, cada vez un poco más tarde, siguiendo donde iba si el servidor lo permite (3dsDL la deja fallida
 * hasta que se reintenta a mano) */
static bool dl_transient(const char *e)
{
	return !strcmp(e, "offline") || !strcmp(e, "net");
}

static void dl_retry_later(u32 id)
{
	static const int WAIT_S[DL_RETRIES] = {3, 10, 30};
	lock();
	DlItem *it = find(id);
	if (it && it->st == DL_FAIL && !D.quit && it->tries < DL_RETRIES && dl_transient(it->err)) {
		it->retry_at = util_ms() + WAIT_S[it->tries] * 1000ull;
		it->tries++;
		it->st = DL_QUEUED; // (err se queda: la consola y la web dicen por qué se reintenta)
		D.rev++;
		util_log("dl %lu: %s; reintento %d de %d en %d s", (unsigned long)id, it->err, it->tries, DL_RETRIES, WAIT_S[it->tries - 1]);
	}
	unlock();
}

static void dl_thread(void *arg)
{
	(void)arg;
	int core = svcGetProcessorID();
	D_core0 = core == 0;
	util_log("dl: el hilo de las descargas va en el núcleo %d", core);
	while (!D.quit) {
		DlItem s;
		bool have = false;
		lock();
		u64 now = util_ms();
		for (int i = 0; i < D.n; i++)
			if (D.it[i].st == DL_QUEUED && D.it[i].retry_at <= now) {
				D.it[i].retry_at = 0;
				D.it[i].st = DL_RUN;
				D.it[i].err[0] = 0;
				s = D.it[i];
				have = true;
				D.cur = s.id;
				D.pause = D.cancel = false;
				D.rev++;
				break;
			}
		unlock();
		if (!have) {
			LightEvent_WaitTimeout(&D.ev, 1000 * 1000000ll);
			continue;
		}
		if (!util_ip()) { // sin Wi-Fi: se espera un poco antes de darlo por perdido
			for (int k = 0; k < 20 && !util_ip() && !D.quit; k++)
				svcSleepThread(500 * 1000000ll);
		}
		if (!util_ip())
			set_state(s.id, DL_FAIL, "offline", NULL);
		else
			run(&s);
		dl_lowprio(false);
		ins_fetch_set(false);
		lock();
		D.cur = 0;
		D.pause = D.cancel = false; // (si no, una descarga cancelada cortaba todo lo demás que va por internet: Música, la tienda…)
		unlock();
		dl_retry_later(s.id);
	}
}

void dl_init(void)
{
	hc_init();
	sh_init();
	(void)suites_init; // (ya no se cambia el orden de los cifrados)
	LightLock_Init(&NOHC_L);
	NOHC_OK = true;
	LightLock_Init(&D.lock);
	LightEvent_Init(&D.ev, RESET_ONESHOT);
	D.ready = true;
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	// como el servidor: en New 3DS, al núcleo 2; si no, en el de la app pero por delante de la interfaz
	// (casi siempre espera datos de la red; con menos prioridad, cada fotograma le quitaba la CPU y el TLS iba a sorbos)
	bool n3ds = false;
	APT_CheckNew3DS(&n3ds);
	PAR_N3DS = n3ds, PAR_PRIO = prio;
	D.thr = n3ds ? threadCreate(dl_thread, NULL, 64 * 1024, prio - 1, 2, false) : NULL;
	if (!D.thr)
		D.thr = threadCreate(dl_thread, NULL, 64 * 1024, prio - 1, 0, false);
}

void dl_exit(void)
{
	D.quit = true;
	LightEvent_Signal(&D.ev);
	if (D.thr) {
		threadJoin(D.thr, 5000000000ull);
		threadFree(D.thr);
		D.thr = NULL;
	}
	if (hc_inited)
		httpcExit(), hc_inited = false; // (aunque se diera por estropeado, se abrió)
	hc_ready = false;
	if (sslc_on)
		sslcExit(), sslc_on = false;
}
