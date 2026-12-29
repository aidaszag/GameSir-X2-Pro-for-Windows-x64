// Unit tests for the service/installer helpers.
#include <cstdio>
#include "../src/svcutil.h"

using namespace x2p;
static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
    CHECK(parseArgs({}).mode == Mode::Run);
    CHECK(parseArgs({L"--calibrar", L"--sin-pausa"}).mode == Mode::Calibrate);
    CHECK(parseArgs({L"--calibrar", L"--sin-pausa"}).noPause);
    CHECK(parseArgs({L"--diagnostico"}).mode == Mode::Diagnose);
    CHECK(parseArgs({L"--servicio"}).mode == Mode::Service);
    CHECK(parseArgs({L"--instalar"}).mode == Mode::Install);
    CHECK(parseArgs({L"--desinstalar"}).mode == Mode::Uninstall);
    CHECK(parseArgs({L"--estado", L"--sin-pausa"}).mode == Mode::Status);
    CHECK(parseArgs({L"--version"}).mode == Mode::Version);
    CHECK(parseArgs({L"basura"}).mode == Mode::Help);
    CHECK(!parseArgs({L"--estado"}).noPause);

    CHECK(serviceCommandLine(L"C:\\Program Files\\X2ProXInput\\X2ProXInput.exe") ==
          L"\"C:\\Program Files\\X2ProXInput\\X2ProXInput.exe\" --servicio");
    CHECK(dirOf(L"C:\\Users\\Aidas\\Downloads\\X2 Pro\\X2ProXInput.exe") == L"C:\\Users\\Aidas\\Downloads\\X2 Pro");
    CHECK(dirOf(L"a.exe") == L".");
    CHECK(samePath(L"C:\\Program Files\\X2ProXInput", L"c:/program files/x2proxinput/"));
    CHECK(!samePath(L"C:\\Program Files\\X2ProXInput", L"C:\\Users\\Aidas\\Downloads\\X2ProXInput"));
    CHECK(samePath(L"C:\\", L"c:\\"));

    CHECK(tailLines("a\nb\nc\n", 2) == "b\nc\n");
    CHECK(tailLines("a\r\nb", 5) == "a\nb\n");
    CHECK(tailLines("", 3).empty());

    std::string pend;
    auto l = splitLogLines(pend, "Hola\nmund");
    CHECK(l.size() == 1 && l[0] == "Hola" && pend == "mund");
    l = splitLogLines(pend, "o\n\n   \n\rprogreso\rotro\n");
    CHECK(l.size() == 2 && l[0] == "mundo" && l[1] == "otro" && pend.empty());

    CHECK(!needsRotation(100, 1024));
    CHECK(needsRotation(1024, 1024));
    CHECK(!needsRotation(5000, 0));

    printf("svcutil: %d pruebas OK, %d fallos\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
