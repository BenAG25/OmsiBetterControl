// Laedt die echte DLL in ein fremdes Programm: muss stdcall-sauber und inaktiv sein.
#include <windows.h>
#include <cstdio>
// Ruft fn wie OMSI auf (Argumente auf dem Stack, Aufgerufener raeumt auf) und misst den Stackversatz.
static __declspec(naked) int __cdecl drift(void*, int, const void*) {   // fn, Anzahl, Argumente
    __asm {
        push ebp
        mov ebp, esp
        push esi
        push edi
        mov edi, esp
        mov ecx, [ebp + 12]
        mov edx, [ebp + 16]
    next:
        test ecx, ecx
        jz go
        dec ecx
        push dword ptr [edx + ecx * 4]
        jmp next
    go:
        call dword ptr [ebp + 8]
        mov eax, edi
        sub eax, esp
        mov esp, edi
        pop edi
        pop esi
        pop ebp
        ret
    }
}
int main(int, char** v) {
    HMODULE m = LoadLibraryA(v[1]);
    if (!m) { printf("FEHLER LoadLibrary %lu\n", GetLastError()); return 1; }
    float f = 0; BYTE b = 0; int bad = 0;
    const void* none[1] = {nullptr}; const void* var[3] = {nullptr, &f, &b}; const void* trig[2] = {nullptr, &b};
    struct { const char* n; int c; const void** a; } calls[] = {{"PluginStart", 1, none}, {"AccessSystemVariable", 3, var}, {"AccessVariable", 3, var},
        {"AccessStringVariable", 3, var}, {"AccessTrigger", 2, trig}, {"PluginFinalize", 0, none}};
    for (auto& c : calls) {
        void* p = (void*)GetProcAddress(m, c.n);
        b = 9;
        int d = p ? drift(p, c.c, c.a) : -1;
        bool ok = p && d == 0 && (c.c < 2 || b == 0);
        printf("%s  %s (Stackversatz %d)\n", ok ? "ok    " : "FEHLER", c.n, d);
        bad += !ok;
    }
    return bad != 0;
}
