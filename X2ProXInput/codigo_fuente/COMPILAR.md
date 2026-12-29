# X2ProXInput – código fuente

Puente en modo usuario: GameSir X2 Pro por USB (HID `VID_3537&PID_0101`, colección
gamepad `MI_00&COL01`, UsagePage 1 / Usage 4-5) → mando Xbox 360 virtual vía ViGEmBus.

## Estructura
- `src/mapping.*` – lógica pura (sin Windows): decodificación de valores con signo,
  rangos lógicos, hat con estado nulo, mapeo por defecto, normalización de sticks y
  gatillos, archivo de configuración y detección para la calibración.
- `src/hid_win.*` – enumeración (SetupAPI) y lectura HID con `HidP_*` a partir del
  descriptor del propio dispositivo (sin offsets fijos; soporta report IDs).
- `src/main.cpp` – modos: puente en ventana (por defecto), `--calibrar`, `--diagnostico`,
  `--servicio` (lo lanza el SCM de Windows), `--instalar`, `--desinstalar`, `--estado`.
- `src/svcutil.h` – ayudas puras del servicio/instalador (argumentos, rutas, registro).
- `third_party/ViGEmClient` – cliente oficial de Nefarius (MIT), commit `b66d02d`.
- `compat/` – cabeceras de compatibilidad de mayúsculas para mingw.
- `tests/test_mapping.cpp`, `tests/test_svcutil.cpp` – pruebas unitarias.

## Compilar (Linux, mingw-w64)
```sh
sudo apt-get install mingw-w64
./build.sh            # -> build/X2ProXInput.exe (x64, estático: solo DLLs del sistema)
./run_tests.sh        # pruebas con g++ nativo (+ con Wine si está instalado)
```
Usa el compilador `x86_64-w64-mingw32-g++-posix` (ViGEmClient necesita `std::thread`).

## Mapeo por defecto (convención GameSir, no verificada en el X2 Pro)
Botones HID (índice base 0): A0 B1 X3 Y4 LB6 RB7 LT8 RT9 View10 Menu11 Guide12 L3=13 R3=14.
Cruceta = hat. LX=X, LY=Y, RX=Z, RY=Rz. LT=Simulation Brake (0xC5), RT=Accelerator (0xC4);
si no existen: Rx/Ry; si no: botones digitales 8/9. Vibración: no soportada.

## Archivo `X2ProXInput.ini`
Generado por la calibración, junto al exe. Ejemplo:
```
A = button page=0x09 usage=0x01
DUP = hat page=0x01 usage=0x39 dir=0
LX = axis page=0x01 usage=0x30 lo=0 center=128 hi=255 invert=0
LT = axis page=0x02 usage=0xC5 lo=0 center=0 hi=242 invert=0
GUIDE = none
```

## Servicio de Windows (1.1.0)
- Nombre `X2ProXInput`, `SERVICE_WIN32_OWN_PROCESS`, inicio automático, cuenta LocalSystem,
  reinicio automático si falla (5 s / 10 s / 30 s).
- `--instalar` copia el exe (y `X2ProXInput.ini` si existe) a `%ProgramFiles%\X2ProXInput`
  y registra `"...\X2ProXInput.exe" --servicio`. Si ya existía, lo para, actualiza y arranca.
- El servicio reutiliza el mismo bucle que el modo ventana; si falta ViGEmBus o se cae,
  reintenta cada 15 s. Recarga `X2ProXInput.ini` en caliente si cambia.
- Registro: `C:\ProgramData\X2ProXInput\X2ProXInput.log` (rota a `.old` al llegar a 1 MB).
- `--calibrar`/`--diagnostico` paran el servicio (con permisos de administrador), y al
  terminar copian la calibración nueva al servicio y lo vuelven a arrancar.
- No es un driver de núcleo: Windows x64 exige firma de Microsoft para cargarlos. La parte
  de núcleo la pone ViGEmBus (firmado).
