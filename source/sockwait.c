/* Esperar a los sockets sin parar al resto de la app.
 *
 * En la 3DS todas las llamadas de red del proceso pasan por una sola sesión con el servicio de red (soc:U), que atiende
 * una petición cada vez. Un hilo que se queda esperando dentro de poll() (el servidor web, 20 ms; libcurl, hasta 100 ms
 * entre lecturas) frena mientras tanto los recv de las descargas, y estas no pasaban de unos 280 KB/s por hilo. Como
 * 3dsDL: todo poll() del programa (también el de libcurl, con -Wl,--wrap=poll en el Makefile) pregunta siempre sin
 * esperar y duerme entre pregunta y pregunta, fuera del servicio: cada 1 ms al principio, luego cada 5 y cada 20 */
#include <3ds.h>
#include <poll.h>

int __real_poll(struct pollfd *fds, nfds_t n, int timeout);

int __wrap_poll(struct pollfd *fds, nfds_t n, int timeout)
{
	if (n == 0 && timeout > 0) { // (libcurl duerme así cuando no tiene socket que mirar; libctru lo rechaza y giraba)
		svcSleepThread((s64)timeout * 1000000);
		return 0;
	}
	if (n == 0 || timeout == 0)
		return __real_poll(fds, n, timeout);
	u64 t0 = osGetTime();
	for (;;) {
		int r = __real_poll(fds, n, 0);
		if (r != 0)
			return r;
		u64 waited = osGetTime() - t0;
		if (timeout > 0 && waited >= (u64)timeout)
			return 0;
		s64 step = waited < 5 ? 1 : waited < 50 ? 5 : 20;
		if (timeout > 0 && (u64)step > (u64)timeout - waited)
			step = (s64)((u64)timeout - waited);
		svcSleepThread(step * 1000000);
	}
}
