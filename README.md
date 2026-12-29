# X2ProXInput

**GameSir X2 Pro como mando de Xbox 360 en Windows 10/11 x64**

![version](https://img.shields.io/badge/version-1.1.0-blue)
![platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-0078D6)
![driver](https://img.shields.io/badge/driver-ViGEmBus%201.22.0-informational)
![license](https://img.shields.io/badge/license-MIT-green)

X2ProXInput lee el mando **GameSir X2 Pro** por USB y crea un **mando Xbox 360 virtual (XInput)** que los juegos de Windows detectan de forma nativa. No requiere drivers de nucleo sin firmar ni activar el modo de prueba de Windows.

---

## Indice

- [Como conectar el mando](#cómo-conectar-el-mando)
- [Requisitos](#requisitos)
- [Instalacion](#instalación)
- [Comprobar que funciona](#comprobar-que-funciona)
- [Calibracion](#calibración)
- [Desinstalacion](#desinstalación)
- [Solucion de problemas](#solución-de-problemas)
- [Como funciona](#cómo-funciona)
- [Estructura del proyecto](#estructura-del-proyecto)
- [Compilar desde el codigo fuente](#compilar-desde-el-código-fuente)
- [Licencia y creditos](#licencia-y-créditos)

---

## Como conectar el mando

> **El mando se conecta por su conector USB-C macho**, el mismo que se introduce en el movil cuando enganchas el GameSir al telefono. **No** se usa el puerto USB-C hembra del mando.

```
+------------------+                              +----------+
| GameSir X2 Pro   |  USB-C macho  --  cable  --  |    PC    |
| (lado izquierdo) |                              | USB-A/C  |
+------------------+                              +----------+
```

| | Conector | Se usa |
|---|---|---|
| **USB-C macho** del mando | El que se mete en el movil | **Si** - por aqui van los datos |
| **USB-C hembra** del mando | Puerto de paso del mando | **No** - el programa no lo detecta |

- Necesitas un cable o adaptador que entre en ese conector macho: **USB-C hembra a USB-A macho** (lo habitual en un portatil) o **USB-C a USB-C** si tu PC tiene ese puerto.
- Conecta el mando **antes** de abrir el juego.
- El mando debe estar en **modo USB/PC**, no emparejado por Bluetooth.

---

## Requisitos

| Componente | Version | Notas |
|---|---|---|
| Windows | 10 u 11, **x64** | Solo 64 bits |
| [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases/tag/v1.22.0) | 1.22.0 | Driver firmado por Microsoft. Obligatorio |
| GameSir X2 Pro | - | VID `3537` / PID `0101` |
| [HidHide](https://github.com/nefarius/HidHide/releases/download/v1.5.230.0/HidHide_1.5.230_x64.exe) | 1.5.230 | Opcional, solo si el juego recibe la pulsacion dos veces |

---

## Instalacion

### 1. Instalar ViGEmBus (una sola vez)

Descarga e instala el driver desde la pagina oficial de su autor y **reinicia el PC**:

<https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe>

### 2. Instalar X2ProXInput como servicio (recomendado)

1. Descarga `X2ProXInput_win_x64_1.1.0.zip` desde la seccion [**Releases**](../../releases) y descomprimelo donde quieras.
2. Doble clic en **`INSTALAR_SERVICIO.bat`** y acepta el permiso de administrador.
3. Cuando aparezca *"Listo!"*, ya esta: arranca solo con Windows, sin ventanas.

> **SmartScreen:** al no estar firmado, Windows puede mostrar *"Windows protegio su PC"*. Pulsa **Mas informacion - Ejecutar de todas formas**.

### Modo ventana (sin instalar nada)

Doble clic en `X2ProXInput.exe` y deja la ventana abierta mientras juegas. Si el servicio esta instalado, no hace falta.

---

## Comprobar que funciona

1. Doble clic en **`ESTADO.bat`**. Debe indicar:
   - `instalado y FUNCIONANDO`
   - `ViGEmBus: instalado`
   - `GameSir X2 Pro conectado`
2. Tecla **Windows + R** - escribe `joy.cpl` - Enter. Debe aparecer **"Controller (XBOX 360 For Windows)"**. Entra en *Propiedades* y pulsa los botones.

> Si tu mando Xbox Wireless por Bluetooth esta encendido veras dos mandos Xbox. Apagalo si el juego coge el equivocado.

---

## Calibracion

Si algun boton no corresponde:

```bat
CALIBRAR.bat            :: calibracion guiada (crea X2ProXInput.ini)
BORRAR_CALIBRACION.bat  :: vuelve al mapeo por defecto
```

Durante la calibracion, pulsa **ESPACIO** para saltar un control que tu mando no tenga y **ENTER** al final para guardar. Con el servicio instalado se detiene un momento, guarda la calibracion tambien en el servicio y lo vuelve a arrancar.

---

## Desinstalacion

Doble clic en **`DESINSTALAR_SERVICIO.bat`**. Elimina el servicio y sus archivos. Despues puedes seguir usando `X2ProXInput.exe` en modo ventana.

---

## Solucion de problemas

| Sintoma | Causa probable | Solucion |
|---|---|---|
| `ESTADO.bat`: "GameSir X2 Pro no conectado" | Cable en el puerto hembra o mando en Bluetooth | Conectalo al **USB-C macho** del mando y ponlo en modo USB/PC |
| `ESTADO.bat`: "no esta instalado el driver ViGEmBus" | Falta ViGEmBus o no se reinicio | Instala ViGEmBus y reinicia; el servicio lo detecta solo |
| "Otro programa lo tiene bloqueado" | Otro software captura el mando | Cierra Steam, DS4Windows, reWASD, x360ce o PadForge |
| El juego recibe cada pulsacion dos veces | Ve el mando generico y el virtual | Configura **HidHide** (ver abajo) |
| Sin vibracion | No implementado | - |

**Registro del servicio:** `C:\ProgramData\X2ProXInput\X2ProXInput.log` (`ESTADO.bat` muestra las ultimas lineas).

**Informe de diagnostico:** ejecuta `DIAGNOSTICO.bat`, pulsa todos los botones cuando lo pida y adjunta el `X2ProXInput_diagnostico.txt` generado.

### HidHide (opcional)

1. Instala [HidHide](https://github.com/nefarius/HidHide/releases/download/v1.5.230.0/HidHide_1.5.230_x64.exe).
2. Abre **HidHide Configuration Client**.
3. Pestana **Applications**: anade `C:\Program Files\X2ProXInput\X2ProXInput.exe` (y el de la carpeta del zip si usas modo ventana). **Imprescindible**, o el programa tampoco vera el mando.
4. Pestana **Devices**: marca **solo** el GameSir (no el mando Xbox) y activa *"Enable device hiding"*.

---

## Como funciona

```
GameSir X2 Pro --USB HID--> X2ProXInput --ViGEmClient--> Xbox 360 virtual --XInput--> Juego
```

Windows 10/11 x64 solo carga drivers de nucleo firmados por Microsoft, y esa firma exige un certificado de empresa de pago. Un driver sin firmar obligaria a activar el *modo de prueba*, que anade una marca de agua y bloquea juegos con antitrampas. Por eso el trabajo de driver lo hace **ViGEmBus** (firmado) y X2ProXInput funciona como **servicio de Windows**: se instala una vez, arranca con el PC y no se ve.

---

## Estructura del proyecto

```
X2ProXInput/
|- X2ProXInput.exe            programa compilado (modo ventana)
|- INSTALAR_SERVICIO.bat      instala el servicio
|- DESINSTALAR_SERVICIO.bat   lo elimina
|- ESTADO.bat                 estado del servicio y del mando
|- CALIBRAR.bat               calibracion guiada
|- BORRAR_CALIBRACION.bat     restaura el mapeo por defecto
|- DIAGNOSTICO.bat            genera un informe
|- LEEME.txt                  guia de uso completa
|- LICENCIAS_TERCEROS.txt     licencias de terceros
`- codigo_fuente/
   |- src/                    main.cpp, mapping.cpp, hid_win.cpp, svcutil.h
   |- tests/                  pruebas de mapping y svcutil
   |- third_party/            ViGEmClient (MIT)
   |- compat/                 cabeceras de compatibilidad mingw
   |- build.sh                compilacion
   |- run_tests.sh            pruebas
   |- package.sh              empaquetado del zip
   `- COMPILAR.md             instrucciones de compilacion
```

---

## Compilar desde el codigo fuente

Requiere `mingw-w64` y un shell POSIX (MSYS2, Git Bash o WSL):

```bash
cd codigo_fuente
./build.sh        # compila X2ProXInput.exe
./run_tests.sh    # ejecuta las pruebas
./package.sh      # genera X2ProXInput_win_x64.zip
```

Detalles completos en [`codigo_fuente/COMPILAR.md`](X2ProXInput/codigo_fuente/COMPILAR.md).

---

## Licencia y creditos

- **X2ProXInput:** MIT. Ver [`codigo_fuente/LICENSE`](X2ProXInput/codigo_fuente/LICENSE).
- **ViGEmClient:** MIT (c) 2018 Benjamin Hoglinger-Stelzer. Ver [`LICENCIAS_TERCEROS.txt`](X2ProXInput/LICENCIAS_TERCEROS.txt).
- **ViGEmBus** y **HidHide** no se incluyen: se descargan de sus paginas oficiales.
- El ejecutable enlaza estaticamente el runtime de mingw-w64 / GCC (libstdc++, libgcc con la excepcion de runtime de GCC; winpthreads con licencia MIT/BSD).

---

<sub>X2ProXInput 1.1.0 - Windows 10/11 x64 - No afiliado a GameSir, Microsoft ni Nefarius.</sub>
