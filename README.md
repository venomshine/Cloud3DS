# Cloud3DS

**Tu nube local para Nintendo 3DS.** Maneja la tarjeta SD de tu consola desde el móvil o el PC: escanea un QR y listo. Sin apps, sin cables y sin configurar nada. Solo Plug-and-Play.

*English below · [Read in English](#english)*

<a href='https://ko-fi.com/W3A028X2KV' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi3.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>

<p align="center">
  <img src="docs/inicio.png" width="260" alt="El inicio: cada función es una aplicación, con lo que suena, lo último leído y lo que está en marcha abajo">
  <img src="docs/conectar.png" width="260" alt="Conectar: el QR, la dirección, el PIN y la actividad">
  <img src="docs/musica.png" width="260" alt="Música: SoundCloud con tus listas y lo que recomienda">
</p>

## Descargar e instalar

<img src="docs/qr-cia.png" width="170" align="right" alt="QR de descarga del .cia">

**Instalar sin cables con FBI (recomendado)**
1. En la 3DS abre **FBI** → *Remote Install* → *Scan QR Code*.
2. Escanea el código QR de la derecha. Descarga siempre la última versión del `.cia`.
3. Cloud3DS aparece en el menú HOME.

**Instalar a mano**
- **`.cia`**: descarga `Cloud3DS.cia` de la [última versión](https://github.com/venomshine/Cloud3DS/releases/latest), cópialo a la SD e instálalo con FBI.
- **`.3dsx`**: copia `Cloud3DS.3dsx` a `sd:/3ds/` y ábrelo desde el Homebrew Launcher.

Necesitas una consola con homebrew (por ejemplo, con [3ds.hacks.guide](https://3ds.hacks.guide/)) y conexión Wi-Fi. Funciona en 3DS, 2DS, New 3DS y New 2DS.

## Cómo se usa

1. Conecta la consola a tu Wi-Fi (o al punto de acceso de tu móvil si no tienes router) y abre **Cloud3DS**.
2. **Desde el móvil:** abre **Conectar** y escanea el QR de la pantalla de arriba con la cámara. Se abre tu SD en el navegador, sin escribir nada.
3. **Desde el PC:** escribe en el navegador la dirección que aparece (por ejemplo `192.168.1.34`) y el **PIN** de 4 cifras.
4. Listo: navega, sube, descarga y organiza. Cada dispositivo queda recordado; la próxima vez entra solo.

**Actualizaciones:** Cloud3DS busca versiones nuevas al abrirse. Cuando haya una, ve a **Ajustes → Actualizaciones** y pulsa **Actualizar**: la descarga, comprueba que es el archivo original y la instala, sin FBI ni cables.

El móvil o el PC tienen que estar en **la misma red** que la consola. En algunas Wi-Fi públicas los dispositivos no se pueden ver entre sí; ahí no funcionará. Tus archivos no salen de tu red: la web de la consola solo se ve en tu Wi-Fi y nada de ella pasa por Internet. La app solo sale a Internet para lo que tú usas: buscar actualizaciones en GitHub (se puede desactivar en Ajustes), escuchar SoundCloud en Música, la Nube (OneDrive) y las Descargas.

## Funciones

- **Conectar en un segundo:** QR en la consola para el móvil y dirección + PIN para el PC. El PIN es siempre el mismo para que te lo aprendas; puedes elegir el tuyo o pedir uno al azar en Ajustes. Tras varios intentos fallidos se bloquea un rato.
- **Dispositivos con su nombre real:** la consola lo pregunta a la red («Mi-iPhone», «DESKTOP-ABC123»), y si no lo encuentra se ve el modelo («iPhone · Safari»). Puedes renombrarlos desde la consola o desde la web, ver quién está conectado y **desvincular** a cualquiera; en su navegador aparece al momento.
- **Explorador de la SD** en el navegador: accesos rápidos a **Capturas** (Luma), **Fotos** (cámara), **CIAs**, **Homebrew** y **Títulos** (los juegos y aplicaciones instalados); lista o cuadrícula con miniaturas; búsqueda y orden por nombre, fecha o tamaño.
- **Carpetas destacadas:** marca cualquier carpeta con uno de seis colores para encontrarla enseguida; sale la primera. Las **carpetas del sistema** van aparte, en su propio grupo plegable.
- **Subir arrastrando** archivos sueltos o carpetas enteras, con cola, progreso, velocidad y tiempo restante.
- **Copiar y mover** archivos y carpetas dentro de la SD, también varios a la vez, eligiendo el destino en un selector de carpetas.
- **Si algo ya existe**, eliges: **reemplazar** (o **combinar**, si es una carpeta), **renombrar**, **conservar ambos**, **omitir** o **cancelar todo**, y puedes aplicarlo a todos de una vez.
- **Descargar** archivos y ver **fotos** (deslizando entre ellas), **vídeos** y **textos** directamente en el navegador.
- **Crear carpetas, renombrar y borrar**, también varios a la vez.
- **Seguro por defecto:** modo **solo lectura** y **carpetas del sistema protegidas** (`Nintendo 3DS`, `3ds`, `luma`, `boot.firm`…): llevan un candado y no se pueden borrar ni renombrar mientras la protección esté activa.
- **Sin sorpresas:** las subidas y las copias se escriben en un temporal y solo se guardan al terminar; si se corta, no quedan archivos a medias. Avisa si no hay espacio o si el archivo pasa de 4 GB (límite de FAT32).
- **En la consola, por aplicaciones:** el inicio reúne cada función como una aplicación con su icono; arriba se ve la elegida con lo más útil de ella (espacio libre, dispositivos conectados, descargas en curso…).
  - **Archivos:** la SD con accesos rápidos, búsqueda, selección múltiple, papelera, ZIP, MD5/SHA-256, visor de fotos y editor de texto.
  - **Títulos:** los juegos y aplicaciones instalados con lo que ocupa cada uno, ordenables por tamaño. Permite copiar la partida, desinstalar solo la actualización o los DLC, borrar los datos extra (siempre con copia previa) o desinstalar el título.
  - **Conectar:** el QR, la dirección y el PIN, la actividad en directo y los dispositivos vinculados.
  - **Descargas:** desde un enlace, escaneando un código QR o con el enlace copiado; la última tarjeta, «Ver lo descargado», abre `/Downloads`, donde queda todo lo descargado (también desde la Nube). Los archivos grandes llegan por cuatro conexiones a la vez y los CIA se instalan mientras se descargan.
  - **Nube:** OneDrive en la consola, como Archivos y al día solo (lo que cambies desde el móvil o el PC aparece en unos segundos). Abre sin guardar en la SD: la música suena al momento, los PDF y mangas van al Lector y las fotos al visor. También abre textos (y guarda los cambios en la nube), páginas, ZIP y CIA; copia, corta, cambia el nombre, elimina, crea carpetas y selecciona varios. Comparte el portapapeles con Archivos: lo copiado en la SD se sube con X y lo copiado en la nube se descarga en cualquier carpeta de la SD. Las capturas nuevas se suben solas.
  - **Música:** **SoundCloud** en streaming, sin cuenta: busca canciones, artistas y playlists (también solo de artistas verificados), con una sección Descubrir, géneros y búsquedas recientes. Biblioteca en la consola: «Me gusta», listas propias y artistas que sigues, con aviso (también en las notificaciones del sistema) cuando suben algo nuevo. Perfil de cada artista con su cabecera, biografía, populares, canciones, álbumes y listas. Mientras suena: la carátula de fondo, la onda real de la canción, sus reproducciones, los comentarios en el segundo en que se escribieron, radio de canciones parecidas al acabar la lista, ecualizador (con presets o a mano) y moverse por la canción con el Circle Pad. Se descargan las que el autor permite. Las canciones protegidas con DRM (muchas de discográficas) se ven con un candado: SoundCloud solo las deja escuchar en su app. **En la consola**, la música de la SD por canciones, artistas y álbumes, con sus carátulas (las de las etiquetas o el `cover.jpg` de la carpeta). Sigue sonando con la tapa cerrada, por los auriculares o por los altavoces, y se controla con L y R.
  - **Lector:** PDF, manga y cómics (CBZ), EPUB, DOCX y TXT con su biblioteca de portadas (recientes y todos, con la página por la que vas). Se lee con la consola de lado, como un libro, con zoom y manga de derecha a izquierda. Usa [MuPDF](https://mupdf.com).
  - **Compartir:** pasa apps homebrew instaladas a otra consola en la misma Wi-Fi, como Zapya. Se vinculan una vez comprobando un código, cada una ve las apps instaladas de la otra y las pide; quien da acepta cada pedido (o marca a la otra como «de confianza») y Cloud3DS arma su instalador (CIA) a partir de lo instalado, lo envía y la otra lo instala. Solo homebrew: nunca juegos de cartucho, de la eShop ni del sistema. Todavía en pruebas: ver «Próximas mejoras».
  - **Ajustes**; en «Acerca de», los QR de GitHub, Discord y Ko-fi. El **Navegador** llegará en una próxima actualización.
- **Operaciones delicadas protegidas:** al instalar, desinstalar o borrar datos aparece una pantalla de espera que bloquea los botones y HOME hasta que termina, para que no se corte a mitad. Una descarga que se está instalando se puede cancelar sin riesgo.
- El servidor se puede apagar en Ajustes → Conexión (la nube y las descargas siguen funcionando).
- **Se actualiza sola:** busca versiones nuevas en GitHub y las instala desde Ajustes, comprobando antes que el archivo es el original (SHA-256). Nunca baja de versión.
- **Puedes cerrar la tapa:** mientras transfiere o suena música, la consola no se suspende y apaga la pantalla.
- **En el inicio**, arriba: lo que suena y el último libro, para seguir donde lo dejaste.
- Fecha, hora, Wi-Fi y batería en la pantalla superior. Tema oscuro y claro.
- Idiomas: **español, inglés y japonés** (o el de la consola). La web usa el idioma del móvil o del PC.

## Próximas mejoras

En lo que estoy trabajando para las siguientes versiones:

- **Navegador:** que funcione de verdad, con las páginas web completas en la consola.
- **Compartir:**
  - que arme bien los CIA, porque todavía no lo hace correctamente;
  - pasar también otros tipos de archivos entre consolas, no solo apps.
- **Crear tu propio CIA:** generar el instalador (CIA) de una app homebrew instalada para guardarlo tú mismo, sin tener que compartirlo con otra consola.
- **Inicio:**
  - reorganizar los iconos a tu gusto;
  - agruparlos en carpetas.

¿Echas algo en falta? Cuéntamelo en un [issue](https://github.com/venomshine/Cloud3DS/issues) o en [Discord](https://discord.com/invite/yVKp8JwV4e).

## Controles

| Botón | Acción |
|---|---|
| **Cruceta** | Moverse por el inicio y por las listas |
| **↑ en lo primero** | Pasar a los botones de la cabecera (buscar, ordenar, «+», secciones…); ← → para elegir, A para pulsar, ↓ o B para volver |
| **A** | Abrir o elegir |
| **B** | Atrás; en la pantalla principal de una aplicación, vuelve al inicio |
| **Y** | En Archivos: opciones de lo elegido · en Títulos: ordenar por tamaño o por nombre · en el inicio: tamaño de los iconos |
| **X** | En Archivos: crear una carpeta o un documento, o pegar lo copiado |
| **L / R** | Cambiar de sección (Conectar, Música, perfil de un artista, Compartir) · con la tapa cerrada y música: pausa o sigue (dos veces: anterior o siguiente) |
| **Circle Pad** | En Música, de lado: moverse por la canción que suena |
| **SELECT** | Volver al inicio desde cualquier aplicación |
| **START** | Salir (siempre pregunta) |

Todo se puede hacer también con la pantalla táctil.

## Errores y sugerencias

¿Algo falla o se ve raro? Abre un [issue](https://github.com/venomshine/Cloud3DS/issues) o escríbeme en [Discord](https://discord.com/invite/yVKp8JwV4e). Si algo falla en la red, el archivo `sd:/3ds/Cloud3DS/net.log` ayuda mucho a encontrar el problema. Si quieres apoyar el proyecto, invítame a un café:

<a href='https://ko-fi.com/W3A028X2KV' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi3.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>

## Compilar desde el código

1. Instala [devkitPro](https://devkitpro.org/wiki/Getting_Started) con el paquete *3DS Development*.
2. Compila:
   ```
   dkp-pacman -S 3ds-dev 3ds-curl 3ds-mbedtls 3ds-zstd   # 3ds-zstd es opcional: sin él, los .zcia no se instalan
   make
   ```
   Se genera `Cloud3DS.3dsx`.
3. Para el `.cia`, pon [`bannertool`](https://github.com/carstene1ns/3ds-bannertool) y [`makerom`](https://github.com/3DSGuy/Project_CTR) en el PATH y ejecuta `make cia`. También genera `Cloud3DS.sha256`, que se sube a la release junto al `.cia` y el `.3dsx`: la app lo usa para comprobar las actualizaciones.

```
source/   código de la app
  main.c          arranque, bucle principal e interfaz de la consola
  server.c        servidor web: la página y la API de archivos
  fsx.c           operaciones de la SD
  ops.c           copiar y mover dentro de la SD
  names.c         nombre real de los dispositivos (mDNS, NetBIOS y el router)
  install.c       instalar CIA de la SD (con confirmación en la consola) o mientras se descargan
  titles.c        títulos instalados: tamaños, copias de la partida, desinstalar por partes, datos extra
  dl.c            descargas de Internet (curl)
  ciabuild.c      armar el CIA de una app homebrew instalada (Compartir)
  reader.c        el Lector: MuPDF en su hilo y la biblioteca
  cloud.c         OneDrive
  netfile.c       el disco «nube:»: abrir archivos de Internet en memoria, sin guardarlos en la SD
  music.c         reproductor de música (ecualizador, saltar, tapa cerrada)
  mlib.c          biblioteca de música de la SD y sus carátulas
  sc.c sclib.c    SoundCloud (búsquedas, streaming HLS/AAC, carátulas) y su biblioteca en la consola
  schls.c         listas HLS y trozos fMP4 de SoundCloud
  share.c         Compartir entre consolas
  browser.c       navegador web (en desarrollo, aún no se abre; brcss, brlayout, jsdom, canvas, svg)
  img.c           abrir fotos para el visor y las miniaturas de la consola
  txt.c           abrir, editar y guardar textos sin cambiar su formato
  hl.c            colores de código en el editor (Python, C/C++, Java, JS, Lua, HTML, JSON…)
  update.c        buscar e instalar actualizaciones desde GitHub
  state.c         estado compartido, dispositivos, historial y configuración
  gfx.c ui.c icons.c   gráficos, componentes e íconos
  i18n.c          idiomas (la tabla i18n_table.h se genera con tools/gen_i18n.py)
web/      página web (se sirve comprimida desde romfs)
lib/      cJSON, QR Code generator, stb_image
romfs/    certificados raíz de Mozilla para HTTPS
cia/      icono, banner, sonido y configuración del .cia
tools/    traducciones, icono y banner, sonido del banner y empaquetado del .cia
tests/    pruebas automáticas (API, web y capturas en el emulador; editor de texto en el PC)
```

Para añadir o corregir traducciones, edita `tools/i18n_tr.py` y ejecuta `python3 tools/gen_i18n.py`.

---

## English

**Your local cloud for Nintendo 3DS.** Manage your console's SD card from your phone or PC: scan a QR code and you're in. No apps, no cables, nothing to set up — an easy alternative to FTPD. The interface is available in Spanish, English and Japanese.

**Install:** open **FBI** → *Remote Install* → *Scan QR Code* and scan the QR above, or download `Cloud3DS.cia` / `Cloud3DS.3dsx` from the [latest release](https://github.com/venomshine/Cloud3DS/releases/latest).

**Use:** open Cloud3DS with the console on Wi-Fi. Scan the QR code with your phone's camera, or type the address and PIN shown on the console in your PC's browser (same network). Browse, upload (drag and drop files or whole folders), download, copy and move, view photos and videos, rename and delete. If something already exists, choose to replace (or merge folders), rename, keep both, skip or cancel all. Highlight folders with a color, and system folders are shown in their own group. Devices show their real name when the network provides it, can be renamed and unpaired from the console. On the console, every feature is an app on the home menu: Files, Titles (installed games and apps, their size, updates, DLC, extra data, save backups and uninstalling), Connect (QR, address, PIN, activity and devices), Downloads (from a link or a QR code; CIA files install while they download), Cloud (OneDrive, managed like Files and kept up to date live; music, PDFs, manga and photos open straight from the cloud without saving to the SD card), Music (SoundCloud streaming with likes, your own playlists, followed artists with new-upload alerts, artist profiles, Discover, real waveforms, timed comments, radio, an equalizer and Circle Pad seeking, plus the SD card's music with album art), Reader (PDF, CBZ, EPUB, DOCX and TXT with covers and progress), Share (homebrew apps between consoles) and Settings. SELECT always returns to the home menu. Installing, uninstalling and deleting data show a waiting screen that blocks the buttons and HOME until they finish. The server can be turned off in Settings → Connection. The PIN stays the same until you change it (pick your own in Settings). Read-only mode and system-folder protection are on hand, and uploads and copies never leave half-written files behind.

**Coming next:** a fully working Browser; Share building CIA files correctly (it doesn't yet) and sending other kinds of files between consoles; building a CIA of an installed homebrew app for yourself, without sharing it; and rearranging the home menu icons and grouping them into folders.

**Updates:** Cloud3DS checks GitHub for new versions when it opens. Go to **Settings → Updates** to download, verify (SHA-256) and install the new one without FBI.

**Build:** devkitPro with `3ds-dev 3ds-curl 3ds-mbedtls 3ds-zstd` (zstd is optional: without it .zcia files are recognised but not installed), then `make` (or `make cia` with bannertool and makerom, which also creates `Cloud3DS.sha256` for the release).

Bugs and ideas: [issues](https://github.com/venomshine/Cloud3DS/issues) or [Discord](https://discord.com/invite/yVKp8JwV4e).

---

Hecho por **VENOMSHiNE** · [GitHub](https://github.com/venomshine) · [Discord](https://discord.com/invite/yVKp8JwV4e) · [Ko-fi](https://ko-fi.com/venomshine)

Cloud3DS es un proyecto no oficial y no está afiliado a Nintendo. *Cloud3DS is an unofficial project, not affiliated with Nintendo.*

## Licencia

Cloud3DS es software libre bajo la **[GNU GPL v3](LICENSE)** con términos adicionales de atribución ([NOTICE.md](NOTICE.md)):

- Puedes usar, estudiar y modificar el código, pero lo que hagas con él también debe ser de código abierto bajo la GPL-3.0.
- **Debes dar crédito visible** en tu README y en la pantalla de créditos o «Acerca de» de tu app:
  > Basado en Cloud3DS de VENOMSHiNE — https://github.com/venomshine/Cloud3DS
- No puedes presentarlo como tuyo, y las versiones modificadas deben indicar que lo son.

*License: GNU GPL v3 with additional attribution terms — see [NOTICE.md](NOTICE.md).*

Incluye cJSON (MIT), QR Code generator de Project Nayuki (MIT), libcurl (curl), Mbed TLS (Apache-2.0), MuPDF (AGPL-3.0), FAAD2 (GPL-2.0 o posterior) y los certificados raíz de Mozilla (MPL-2.0), entre otros, que conservan sus licencias: la lista completa está en [NOTICE.md](NOTICE.md).
