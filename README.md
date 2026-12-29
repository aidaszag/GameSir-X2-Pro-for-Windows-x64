# X2ProXInput — GameSir X2 Pro como mando Xbox 360 (XInput) en Windows

**Utilidad para Windows 10/11 x64 que convierte el mando GameSir X2 Pro, conectado por USB, en un mando Xbox 360 virtual**

![version](https://img.shields.io/badge/version-1.1.0-blue)
![platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-0078D6)
![driver](https://img.shields.io/badge/driver-ViGEmBus%201.22.0-informational)
![license](https://img.shields.io/badge/license-MIT-green)

**X2ProXInput** permite utilizar el mando **GameSir X2 Pro** conectado por USB como un **mando Xbox 360 virtual (XInput)**, reconocido de forma nativa por los juegos de Windows. No requiere controladores de núcleo sin firma ni la activación del modo de prueba del sistema.

> **Sobre el nombre:** `X2ProXInput` es la abreviatura del programa, formada por **X2 Pro** (el modelo de mando GameSir) y **XInput** (la interfaz de mandos de Xbox en Windows). No es un nombre descriptivo por sí mismo: el programa es un traductor de mandos GameSir X2 Pro a mandos Xbox 360 virtuales.

---

## Índice

- [Cómo conectar el mando](#cómo-conectar-el-mando)
- [Requisitos](#requisitos)
- [Instalación](#instalación)
- [Comprobar que funciona](#comprobar-que-funciona)
- [Calibración](#calibración)
- [Desinstalación](#desinstalación)
- [Solución de problemas](#solución-de-problemas)
- [Cómo funciona](#cómo-funciona)
- [Estructura del proyecto](#estructura-del-proyecto)
- [Compilar desde el código fuente](#compilar-desde-el-código-fuente)
- [Licencia y créditos](#licencia-y-créditos)

---

## Cómo conectar el mando

> **El mando se conecta a través de su conector USB-C macho**, el mismo que se introduce en el teléfono cuando el GameSir se acopla al dispositivo móvil. **No** debe utilizarse el puerto USB-C hembra del mando.

`GameSir X2 Pro` → **USB-C macho** → cable → `PC`

| | Conector | ¿Se utiliza? |
|---|---|---|
| **USB-C macho** del mando | El que se introduce en el teléfono | **Sí** — transmite los datos |
| **USB-C hembra** del mando | Puerto de paso del mando | **No** — el programa no lo detecta |

- Se requiere un cable o adaptador compatible con ese conector macho: **USB-C hembra a USB-A macho** (habitual en equipos portátiles) o **USB-C a USB-C** si el equipo dispone de ese puerto.
- Conecte el mando antes de iniciar el juego.
- El mando se alimenta y transmite datos a través del mismo cable USB-C.

---

## Requisitos

| Componente | Versión | Notas |
|---|---|---|
| Windows | 10 u 11, **x64** | Únicamente 64 bits |
| [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases/tag/v1.22.0) | 1.22.0 | Controlador firmado por Microsoft. Obligatorio |
| GameSir X2 Pro | — | VID `3537` / PID `0101` |
| [HidHide](https://github.com/nefarius/HidHide/releases/download/v1.5.230.0/HidHide_1.5.230_x64.exe) | 1.5.230 | Opcional, solo si el juego recibe la pulsación duplicada |

---

## Instalación

### 1. Instalar ViGEmBus (una única vez)

Descargue e instale el controlador desde la página oficial de su autor y **reinicie el equipo**:

<https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe>

### 2. Instalar X2ProXInput como servicio (recomendado)

1. Descargue `X2ProXInput_win_x64_1.1.0.zip` desde la sección [**Releases**](../../releases) y descomprímalo en la ubicación deseada.
2. Ejecute **`INSTALAR_SERVICIO.bat`** con doble clic y acepte la solicitud de permisos de administrador.
3. Al finalizar el proceso, el servicio se inicia automáticamente con Windows, sin interfaz visible.

> **¿Se puede borrar la carpeta desde la que se instaló?** Sí. El instalador copia el programa a `C:\Program Files\X2ProXInput` y registra el servicio apuntando a esa copia, no a la carpeta original. Una vez completado este paso, la carpeta descomprimida puede borrarse o moverse y el servicio seguirá funcionando en cada inicio del equipo. Tenga en cuenta que los archivos `.bat` de calibración, estado y diagnóstico no se copian a Archivos de programa: conserve el zip descargado para poder recuperarlos. La calibración ya aplicada queda guardada en `C:\Program Files\X2ProXInput\X2ProXInput.ini`.

> **SmartScreen:** dado que el ejecutable no está firmado digitalmente, Windows puede mostrar el aviso *"Windows protegió su PC"*. Seleccione **Más información → Ejecutar de todas formas**.

### Modo ventana (sin instalación)

Ejecute `X2ProXInput.exe` con doble clic y mantenga la ventana abierta durante la partida. Si el servicio está instalado, este modo no es necesario.

---

## Comprobar que funciona

1. Ejecute **`ESTADO.bat`**. El resultado debe indicar:
   - `instalado y FUNCIONANDO`
   - `ViGEmBus: instalado`
   - `GameSir X2 Pro conectado`
2. Pulse **Windows + R**, escriba `joy.cpl` y confirme con **Enter**. Debe aparecer **"Controller (XBOX 360 For Windows)"**. Acceda a *Propiedades* y verifique la respuesta de los botones.

---

## Calibración

Si la asignación de algún botón no es correcta:

```bat
CALIBRAR.bat            :: calibración guiada (crea X2ProXInput.ini)
BORRAR_CALIBRACION.bat  :: restaura la asignación predeterminada
```

Durante la calibración, pulse **ESPACIO** para omitir un control no disponible en el mando y **ENTER** al finalizar para guardar los cambios. Si el servicio está instalado, se detendrá temporalmente, almacenará la calibración y se reiniciará.

---

## Desinstalación

Ejecute **`DESINSTALAR_SERVICIO.bat`**. Se eliminarán el servicio y sus archivos. Posteriormente podrá seguir utilizando `X2ProXInput.exe` en modo ventana.

---

## Solución de problemas

| Síntoma | Causa probable | Solución |
|---|---|---|
| `ESTADO.bat`: "GameSir X2 Pro no conectado" | Cable conectado al puerto hembra | Conecte el cable al **USB-C macho** del mando |
| `ESTADO.bat`: "no está instalado el driver ViGEmBus" | ViGEmBus ausente o equipo no reiniciado | Instale ViGEmBus y reinicie; el servicio lo detecta automáticamente |
| "Otro programa lo tiene bloqueado" | Otro software captura el dispositivo | Cierre Steam, DS4Windows, reWASD, x360ce o PadForge |
| El juego recibe cada pulsación dos veces | Coexisten el mando genérico y el virtual | Configure **HidHide** (véase a continuación) |
| Sin vibración | No implementado | — |

**Registro del servicio:** `C:\ProgramData\X2ProXInput\X2ProXInput.log` (`ESTADO.bat` muestra las últimas líneas).

**Informe de diagnóstico:** ejecute `DIAGNOSTICO.bat`, pulse todos los botones cuando el programa lo solicite y adjunte el archivo `X2ProXInput_diagnostico.txt` generado.

### HidHide (opcional)

1. Instale [HidHide](https://github.com/nefarius/HidHide/releases/download/v1.5.230.0/HidHide_1.5.230_x64.exe).
2. Abra **HidHide Configuration Client**.
3. Pestaña **Applications**: añada `C:\Program Files\X2ProXInput\X2ProXInput.exe` (y el de la carpeta del zip si utiliza el modo ventana). **Requisito imprescindible**; de lo contrario, el programa tampoco detectará el mando.
4. Pestaña **Devices**: marque **únicamente** el GameSir (no el mando Xbox) y active *"Enable device hiding"*.

---

## Cómo funciona

```
GameSir X2 Pro --USB HID--> X2ProXInput --ViGEmClient--> Xbox 360 virtual --XInput--> Juego
```

Windows 10/11 x64 solo carga controladores de núcleo firmados por Microsoft, y dicha firma exige un certificado corporativo de pago. Un controlador sin firma obligaría a activar el *modo de prueba*, que incorpora una marca de agua y bloquea juegos con sistemas antitrampa. Por este motivo, la función de controlador la desempeña **ViGEmBus** (firmado) y X2ProXInput opera como **servicio de Windows**: se instala una única vez, se inicia con el equipo y no muestra interfaz.

---

## Estructura del proyecto

```
X2ProXInput/
├── X2ProXInput.exe            programa compilado (modo ventana)
├── INSTALAR_SERVICIO.bat      instala el servicio
├── DESINSTALAR_SERVICIO.bat   lo elimina
├── ESTADO.bat                 estado del servicio y del mando
├── CALIBRAR.bat               calibración guiada
├── BORRAR_CALIBRACION.bat     restaura la asignación predeterminada
├── DIAGNOSTICO.bat            genera un informe
├── LEEME.txt                  guía de uso completa
├── LICENCIAS_TERCEROS.txt     licencias de terceros
└── codigo_fuente/
    ├── src/                   main.cpp, mapping.cpp, hid_win.cpp, svcutil.h
    ├── tests/                 pruebas de mapping y svcutil
    ├── third_party/           ViGEmClient (MIT)
    ├── compat/                cabeceras de compatibilidad mingw
    ├── build.sh               compilación
    ├── run_tests.sh           pruebas
    ├── package.sh             empaquetado del zip
    └── COMPILAR.md            instrucciones de compilación
```

---

## Compilar desde el código fuente

Requiere `mingw-w64` y un intérprete de comandos POSIX (MSYS2, Git Bash o WSL):

```bash
cd codigo_fuente
./build.sh        # compila X2ProXInput.exe
./run_tests.sh    # ejecuta las pruebas
./package.sh      # genera X2ProXInput_win_x64.zip
```

Detalles completos en [`codigo_fuente/COMPILAR.md`](X2ProXInput/codigo_fuente/COMPILAR.md).

---

## Licencia y créditos

- **X2ProXInput:** MIT. Véase [`codigo_fuente/LICENSE`](X2ProXInput/codigo_fuente/LICENSE).
- **ViGEmClient:** MIT © 2018 Benjamin Höglinger-Stelzer. Véase [`LICENCIAS_TERCEROS.txt`](X2ProXInput/LICENCIAS_TERCEROS.txt).
- **ViGEmBus** y **HidHide** no se distribuyen con este proyecto: se descargan desde sus páginas oficiales.
- El ejecutable enlaza estáticamente el runtime de mingw-w64 / GCC (libstdc++, libgcc con la excepción de runtime de GCC; winpthreads con licencia MIT/BSD).

---

<sub>X2ProXInput 1.1.0 · Windows 10/11 x64 · Proyecto no afiliado a GameSir, Microsoft ni Nefarius.</sub>
