# i3DS

*Antes Cloud3DS · formerly Cloud3DS*

Maneja la tarjeta SD de tu consola desde el móvil o el PC: escanea un QR y listo. Sin apps, sin cables y sin configurar nada.

*English below · [Read in English](#english)*

<a href='https://ko-fi.com/W3A028X2KV' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi3.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>

<p align="center">
<img src="docs/inicio.png" width="260" alt="Inicio"> <img src="docs/centro.png" width="260" alt="Centro de control"> <img src="docs/apps.png" width="260" alt="Apps">
</p>

## Descargar e instalar

<img src="docs/qr-cia.png" width="170" align="right" alt="QR de descarga del .cia">

**Instalar sin cables con FBI (recomendado)**
1. En la 3DS abre **FBI** → *Remote Install* → *Scan QR Code*.
2. Escanea el código QR de la derecha. Descarga siempre la última versión del `.cia`.
3. i3DS aparece en el menú HOME.

**Instalar a mano**
- **`.cia`**: descarga `i3DS.cia` de la [última versión](https://github.com/venomshine/i3DS/releases/latest), cópialo a la SD e instálalo con FBI.
- **`.3dsx`**: copia `i3DS.3dsx` a `sd:/3ds/` y ábrelo desde el Homebrew Launcher.

Necesitas una consola con homebrew (por ejemplo, con [3ds.hacks.guide](https://3ds.hacks.guide/)) y conexión Wi-Fi. Funciona en 3DS, 2DS, New 3DS y New 2DS.

**Si ya tenías Cloud3DS**, i3DS lo sustituye al instalarse: es la misma app con otro nombre. Tus datos pasan solos de `sd:/3ds/Cloud3DS` a `sd:/3ds/i3DS`.

## Cómo se usa

1. Conecta la consola a tu Wi-Fi (o al punto de acceso de tu móvil si no tienes router) y abre **i3DS**.
2. **Desde el móvil:** abre **Compartir** y escanea el QR de la pantalla de arriba con la cámara. Se abre tu SD en el navegador, sin escribir nada.
3. **Desde el PC:** escribe en el navegador la dirección que aparece (por ejemplo `192.168.1.34`) y el **PIN** de 4 cifras.
4. Listo: navega, sube, descarga y organiza. Cada dispositivo queda recordado; la próxima vez entra solo.

**Actualizaciones:** i3DS busca versiones nuevas al abrirse. Cuando haya una, ve a **Ajustes → Actualizaciones** y pulsa **Actualizar**: la descarga, comprueba que es el archivo original y la instala, sin FBI ni cables.

El móvil o el PC tienen que estar en **la misma red** que la consola. En algunas Wi-Fi públicas los dispositivos no se pueden ver entre sí; ahí no funcionará. Tus archivos no salen de tu red: la web de la consola solo se ve en tu Wi-Fi y nada de ella pasa por Internet. La app solo sale a Internet para lo que tú usas: buscar actualizaciones en GitHub (se puede desactivar en Ajustes), la Tienda, SoundCloud en Música, reconocer canciones, la Nube (OneDrive) y las Descargas.

## Funciones

### En la consola

Cada función es una aplicación del inicio. Arriba se ve la elegida con lo más útil de ella, y los iconos se pueden reordenar: mantén pulsado uno (o pulsa X) y arrástralo.

- **Archivos:** la SD con accesos rápidos, búsqueda, selección múltiple, papelera, ZIP, MD5/SHA-256, visor de fotos y editor de texto. Instala CIA y `.zcia`.
- **Apps:** tus juegos y apps instalados en una biblioteca, con el tiempo de juego y lo que ocupa cada uno. Permite abrirlos, copiar la partida, desinstalar solo la actualización o los DLC, borrar los datos extra (siempre con copia previa) o desinstalar.
- **Compartir:** el QR, la dirección y el PIN para el móvil o el PC, la actividad en directo y los dispositivos vinculados. Desde aquí también se envían archivos y apps homebrew a otra 3DS en la misma Wi-Fi; la otra acepta cada envío o marca a la tuya como «de confianza». Solo homebrew: nunca juegos de cartucho, de la eShop ni del sistema.
- **Descargas:** desde un enlace, escaneando un código QR o con el enlace copiado. Todo queda en `/Downloads`. Los CIA se instalan al terminar, con el icono y el nombre de la app desde el principio. En New 3DS van por seis conexiones a la vez; en la 3DS normal, por cuatro.
- **Enlaces:** los que guardas para luego y los de tus descargas. Vuelve a descargarlos, compártelos con su código QR o envíalos al móvil.
- **Tienda:** las apps de VENOMSHiNE y las que recomienda, listas para instalar. Indica cuáles tienes ya instaladas.
- **Nube:** OneDrive en la consola, como Archivos y al día solo. Se conecta con un código QR, sin escribir contraseñas. Abre sin guardar en la SD: la música suena al momento, los PDF y mangas van a Libros y las fotos al visor. Las subidas van en segundo plano; las capturas nuevas y las copias de tus partidas (Checkpoint y JKSM) se suben solas.
- **Música:** **SoundCloud** en streaming, sin cuenta: búsqueda, Descubrir, géneros, «Me gusta», listas propias y artistas que sigues, con aviso cuando suben algo nuevo. Mientras suena: la carátula de fondo, la onda real, los comentarios en su segundo, radio al acabar la lista, ecualizador y moverse por la canción con el Circle Pad. También la música de la SD por canciones, artistas y álbumes, con sus carátulas. Sigue sonando con la tapa cerrada. Las canciones protegidas con DRM se ven con un candado: SoundCloud solo las deja escuchar en su app.
- **Reconocer canciones:** escucha lo que suena con el micrófono y te dice qué canción es; las encontradas se guardan en Reconocidas.
- **Libros:** PDF, manga y cómics (CBZ), EPUB, DOCX y TXT con su biblioteca de portadas y la página por la que vas. Se leen con la consola en vertical, con zoom y manga de derecha a izquierda. Usa [MuPDF](https://mupdf.com).
- **Ajustes:** conexión, seguridad, idioma, tema, accesibilidad y actualizaciones. En «Acerca de», los QR de GitHub, Discord y Ko-fi, y un QR para informar de un problema.
- **Centro de control:** se abre deslizando hacia abajo desde la esquina superior derecha de la pantalla táctil, o con L+R. Servidor, código QR, modo rápido (New 3DS), sonido, reproductor, brillo, reconocer canciones, tema y descargas.
- **Accesibilidad:** tamaño de texto, negrita, más contraste, reducir movimiento, formas de botón y sonidos de la interfaz.
- **Operaciones delicadas protegidas:** al instalar, desinstalar o borrar datos aparece una pantalla de espera que bloquea los botones y HOME hasta que termina. Una descarga que se está instalando se puede cancelar sin riesgo.
- **Se actualiza sola:** busca versiones nuevas en GitHub y las instala desde Ajustes, comprobando antes que el archivo es el original (SHA-256). Nunca baja de versión.
- **Puedes cerrar la tapa:** mientras transfiere o suena música, la consola no se suspende y apaga la pantalla.
- Tema oscuro y claro. Idiomas: **español, inglés y japonés** (o el de la consola).

### En el navegador (móvil o PC)

- **Conectar en un segundo:** QR en la consola para el móvil y dirección + PIN para el PC. El PIN es siempre el mismo para que te lo aprendas; puedes elegir el tuyo o pedir uno al azar en Ajustes. Tras varios intentos fallidos se bloquea un rato.
- **Dispositivos con su nombre real** («Mi-iPhone», «DESKTOP-ABC123»), o el modelo si la red no lo da. Puedes renombrarlos, ver quién está conectado y **desvincular** a cualquiera.
- **Explorador de la SD:** accesos rápidos a **Capturas**, **Fotos**, **CIAs**, **Homebrew** y **Apps**; lista o cuadrícula con miniaturas; búsqueda y orden por nombre, fecha o tamaño.
- **Carpetas destacadas** con uno de seis colores; las **carpetas del sistema** van aparte, en su propio grupo plegable.
- **Subir arrastrando** archivos sueltos o carpetas enteras, con cola, progreso, velocidad y tiempo restante.
- **Copiar y mover** dentro de la SD, también varios a la vez, eligiendo el destino en un selector de carpetas.
- **Si algo ya existe**, eliges: **reemplazar** (o **combinar**, si es una carpeta), **renombrar**, **conservar ambos**, **omitir** o **cancelar todo**.
- **Descargar** archivos y ver **fotos**, **vídeos** y **textos** directamente en el navegador.
- **Crear carpetas, renombrar y borrar**, también varios a la vez.
- **Instalar CIA y `.zcia`** subiéndolos desde la web.
- **Seguro por defecto:** modo **solo lectura** y **carpetas del sistema protegidas** (`Nintendo 3DS`, `3ds`, `luma`, `boot.firm`…).
- **Sin sorpresas:** las subidas y las copias se escriben en un temporal y solo se guardan al terminar; si se corta, no quedan archivos a medias. Avisa si no hay espacio o si el archivo pasa de 4 GB (límite de FAT32).
- El servidor se puede apagar en Ajustes → Conexión o en el centro de control (la Nube y las Descargas siguen funcionando).

## Próximas mejoras

En lo que estoy trabajando para las siguientes versiones:

- **Crear tu propio CIA:** generar el instalador (CIA) de una app homebrew instalada para guardarlo tú mismo, sin tener que enviarlo a otra consola.
- **Inicio:** agrupar los iconos en carpetas.

¿Echas algo en falta? Cuéntamelo en un [issue](https://github.com/venomshine/i3DS/issues) o en [Discord](https://discord.com/invite/yVKp8JwV4e).

## Controles

| Botón | Acción |
|---|---|
| **Cruceta** | Moverse por el inicio y por las listas |
| **↑ en lo primero** | Pasar a los botones de la cabecera; ← → para elegir, A para pulsar, ↓ o B para volver |
| **A** | Abrir o elegir |
| **B** | Atrás; en la pantalla principal de una aplicación, vuelve al inicio |
| **X** | En el inicio: reordenar los iconos · en Archivos: crear una carpeta o un documento, o pegar lo copiado |
| **Y** | En Archivos: opciones de lo elegido |
| **L / R** | Cambiar de sección · con la tapa cerrada y música: pausa o sigue (dos veces: anterior o siguiente) |
| **L + R** | Abrir el centro de control |
| **Circle Pad** | En Música: moverse por la canción que suena |
| **SELECT** | Volver al inicio desde cualquier aplicación |
| **START** | Salir (siempre pregunta) |

Todo se puede hacer también con la pantalla táctil.

## Errores y sugerencias

¿Algo falla o se ve raro? Abre un [issue](https://github.com/venomshine/i3DS/issues), usa el QR de **Ajustes → Acerca de** o escríbeme en [Discord](https://discord.com/invite/yVKp8JwV4e). Si algo falla en la red, el archivo `sd:/3ds/i3DS/net.log` ayuda mucho a encontrar el problema. Si quieres apoyar el proyecto, invítame a un café:

<a href='https://ko-fi.com/W3A028X2KV' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi3.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>

## Compilar desde el código

1. Instala [devkitPro](https://devkitpro.org/wiki/Getting_Started) con el paquete *3DS Development*.
2. Compila:
   ```
   dkp-pacman -S 3ds-dev 3ds-curl 3ds-mbedtls 3ds-zstd   # 3ds-zstd es opcional: sin él, los .zcia no se instalan
   make
   ```
   Se genera `i3DS.3dsx`.
3. Para el `.cia`, pon [`bannertool`](https://github.com/carstene1ns/3ds-bannertool) y [`makerom`](https://github.com/3DSGuy/Project_CTR) en el PATH y ejecuta `make cia`. También genera `i3DS.sha256`, que se sube a la release junto al `.cia` y el `.3dsx`: la app lo usa para comprobar las actualizaciones.

```
source/   código de la app
  main.c          arranque, bucle principal e interfaz de la consola
  server.c        servidor web: la página y la API de archivos
  fsx.c ops.c     operaciones de la SD; copiar y mover
  names.c         nombre real de los dispositivos (mDNS, NetBIOS y el router)
  install.c       instalar CIA de la SD o al descargarlos
  zcia.c          instalar .zcia (CIA comprimidos con zstd)
  titles.c        Apps: tamaños, tiempo de juego, copias de la partida, desinstalar por partes
  dl.c            descargas de Internet (curl, varias conexiones a la vez)
  hist.c          Enlaces: guardados y descargados
  store.c         la Tienda (la lista vive en tienda.json)
  ciabuild.c      armar el CIA de una app homebrew instalada (Compartir)
  share.c otra3ds.c    Compartir con otra 3DS
  reader.c        Libros: MuPDF en su hilo y la biblioteca
  cloud.c         OneDrive
  netfile.c       el disco «nube:»: abrir archivos de Internet en memoria, sin guardarlos en la SD
  music.c mlib.c  reproductor de música y biblioteca de la SD
  sc.c sclib.c schls.c   SoundCloud (búsquedas, streaming HLS/AAC) y su biblioteca
  songid.c songsig.c     reconocer canciones (sigue a SongRec)
  img.c           abrir fotos para el visor y las miniaturas
  txt.c hl.c      editor de texto y colores de código
  update.c        buscar e instalar actualizaciones desde GitHub
  state.c         estado compartido, dispositivos y configuración
  gfx.c ui.c icons.c   gráficos, componentes e iconos
  sfx.c lcd.c led.c    sonidos de la interfaz, brillo y luz de notificación
  i18n.c          idiomas (la tabla i18n_table.h se genera con tools/gen_i18n.py)
web/      página web (se sirve comprimida desde romfs)
lib/      cJSON, QR Code generator, stb_image
romfs/    certificados raíz de Mozilla para HTTPS
cia/      icono, banner, sonido y configuración del .cia
tools/    traducciones, icono, banner y sonido del banner, y empaquetado del .cia
tests/    pruebas automáticas (API, web y capturas en el emulador; editor de texto en el PC)
```

Para añadir o corregir traducciones, edita `tools/i18n_tr.py` y ejecuta `python3 tools/gen_i18n.py`.

---

## English

Manage your console's SD card from your phone or PC: scan a QR code and you're in. No apps, no cables, nothing to set up. The interface is available in Spanish, English and Japanese.

**Install:** open **FBI** → *Remote Install* → *Scan QR Code* and scan the QR above, or download `i3DS.cia` / `i3DS.3dsx` from the [latest release](https://github.com/venomshine/i3DS/releases/latest). If you had Cloud3DS, i3DS replaces it and moves your data from `sd:/3ds/Cloud3DS` to `sd:/3ds/i3DS`.

**Use:** open i3DS with the console on Wi-Fi. Open **Share** and scan the QR code with your phone's camera, or type the address and PIN shown on the console in your PC's browser (same network). Browse, upload (drag and drop files or whole folders), download, copy and move, view photos and videos, rename and delete, and install CIA and `.zcia` files.

**On the console**, every feature is an app on the home menu, and the icons can be rearranged:
- **Files:** the SD card with search, multi-select, trash, ZIP, checksums, a photo viewer and a text editor.
- **Apps:** your installed games and apps with play time and size; launch, back up saves, remove updates or DLC, and uninstall.
- **Share:** QR, address and PIN for your phone or PC, activity and devices; also send files and homebrew apps to another 3DS.
- **Downloads:** from a link or a QR code into `/Downloads`; CIA files install when done. Six connections at once on New 3DS, four on the original 3DS.
- **Links:** links saved for later and those of your downloads.
- **Store:** VENOMSHiNE's apps and recommended ones, ready to install.
- **Cloud:** OneDrive, managed like Files; screenshots and save backups upload in the background.
- **Music:** SoundCloud streaming and the SD card's music; keeps playing with the lid closed.
- **Song Recognition:** listens through the microphone and tells you what's playing.
- **Books:** PDF, CBZ, EPUB, DOCX and TXT, read with the console held vertically.
- **Settings**, including **Accessibility** (text size, bold text, higher contrast, reduce motion, button shapes and interface sounds).
- **Control Center:** swipe down from the top-right corner of the touch screen, or press L+R.

**Coming next:** building a CIA of an installed homebrew app for yourself, and grouping home menu icons into folders.

**Updates:** i3DS checks GitHub for new versions when it opens. Go to **Settings → Updates** to download, verify (SHA-256) and install the new one without FBI.

**Build:** devkitPro with `3ds-dev 3ds-curl 3ds-mbedtls` (and optionally `3ds-zstd` for `.zcia`), then `make` (or `make cia` with bannertool and makerom, which also creates `i3DS.sha256` for the release).

Bugs and ideas: [issues](https://github.com/venomshine/i3DS/issues) or [Discord](https://discord.com/invite/yVKp8JwV4e).

---

Hecho por **VENOMSHiNE** · [GitHub](https://github.com/venomshine) · [Discord](https://discord.com/invite/yVKp8JwV4e) · [Ko-fi](https://ko-fi.com/venomshine)

i3DS es un proyecto no oficial y no está afiliado a Nintendo. *i3DS is an unofficial project, not affiliated with Nintendo.*

## Licencia

i3DS es software libre bajo la **[GNU GPL v3](LICENSE)** con términos adicionales de atribución ([NOTICE.md](NOTICE.md)):

- Puedes usar, estudiar y modificar el código, pero lo que hagas con él también debe ser de código abierto bajo la GPL-3.0.
- **Debes dar crédito visible** en tu README y en la pantalla de créditos o «Acerca de» de tu app:
  > Basado en i3DS (antes Cloud3DS) de VENOMSHiNE — https://github.com/venomshine/i3DS
- No puedes presentarlo como tuyo, y las versiones modificadas deben indicar que lo son.

*License: GNU GPL v3 with additional attribution terms — see [NOTICE.md](NOTICE.md).*

Incluye cJSON (MIT), QR Code generator de Project Nayuki (MIT), libcurl (curl), Mbed TLS (Apache-2.0), MuPDF (AGPL-3.0), FAAD2 (GPL-2.0 o posterior) y los certificados raíz de Mozilla (MPL-2.0), entre otros, que conservan sus licencias: la lista completa está en [NOTICE.md](NOTICE.md). El reconocimiento de canciones sigue a [SongRec](https://github.com/marin-m/SongRec) (GPL-3.0).
