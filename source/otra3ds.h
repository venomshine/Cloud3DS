/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"
#include "fsx.h"

/* Conectar → otra 3DS: entrar en la SD de otra consola de la misma Wi-Fi, como lo hace el móvil o el PC.
 * - Se entra con su PIN (o con la clave de su código QR) por su servidor web, igual que un navegador: la otra consola
 *   la ve en Dispositivos. La sesión se guarda: la próxima vez ya no pide el PIN.
 * - Se ve su SD carpeta a carpeta; lo elegido se trae a /i3DS/Recibidos (con sus carpetas) y lo de esta SD se le
 *   envía a la carpeta que se esté viendo. Una cosa cada vez; mientras tanto se puede seguir mirando. */

/* la conexión */
enum { OTC_NONE, OTC_JOIN, OTC_NEEDPIN, OTC_OK, OTC_BADPIN, OTC_LOCKED, OTC_FAIL, OTC_LOST };
/* lo que se trae o se envía */
enum { OTX_NONE, OTX_PREP, OTX_RUN, OTX_DONE, OTX_FAIL, OTX_CANCELED, OTX_NOSPACE, OTX_DENIED, OTX_LOST };

typedef struct {
	int  st;          /* OTX_* */
	bool push;        /* enviando desde esta consola (si no, trayendo) */
	char first[64];   /* el primero de lo elegido */
	int  count;       /* lo elegido (una carpeta cuenta como uno) */
	int  files, cur;  /* los archivos que son y el que va */
	u64  total, done; /* bytes */
	char name[64];    /* el archivo que va */
	char where[400];  /* (al acabar) dónde quedó */
	u32  rev;         /* cambia al empezar otro */
} OtXfer;

void ot_init(void);
void ot_exit(void);

/* entrar: con el PIN, con la clave de su QR o (los dos vacíos) con la sesión guardada de otra vez */
void ot_connect(u32 ip, int port, const char *id, const char *name, const char *pin, const char *key);
void ot_disconnect(void);
int  ot_state(void);
const char *ot_name(void);
u32  ot_ip(void);
bool ot_space(u64 *free_b, u64 *total_b);   /* lo libre en su SD (lo que dijo al entrar o al acabar un envío) */
bool ot_has_session(const char *id);
/* las consolas en las que se entra sin PIN (Ajustes → Compartir): la más reciente primero, y olvidarlas */
typedef struct {
	char id[17], name[48];
	u64  when; /* unix */
} OtSess;
int  ot_sessions(OtSess *out, int max);
void ot_forget(const char *id);        /* ya se entró otra vez: no hace falta el PIN */
void ot_tick(void);                         /* (cada vuelta) sigue «conectada» en la otra y nota si deja de responder */

/* su SD */
void ot_list(const char *path);
int  ot_listing(FsxEntry *out, int max, char *path, size_t pn, bool *loading, bool *failed);
u32  ot_rev(void);

/* traer (rutas suyas) o enviar (rutas de esta SD, a su carpeta rdir) */
bool ot_pull(const char *const *paths, const bool *dirs, const u64 *sizes, int n);
bool ot_push(const char *const *paths, const bool *dirs, int n, const char *rdir);
void ot_xfer(OtXfer *out);
void ot_cancel(void);
void ot_clear(void);

#define OT_RECV_DIR "/i3DS/Recibidos"
