// Runs a C# program on Windows in the Mono that Unity's Windows players have, which comes as a DLL alone:
//
//   mono_host.exe MONO_DLL ASSEMBLIES PROGRAM.exe [ARGUMENTS...]
//
// ASSEMBLIES is the folder that holds Mono's own and the program's. check.sh --remote runs BindingsCheck.cs
// with it, as the Windows VM has no Unity.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static HMODULE mono;

static FARPROC find(const char* name)
{
    FARPROC function = GetProcAddress(mono, name);
    if (function == NULL)
    {
        fprintf(stderr, "mono_host: Mono has no %s()\n", name);
        exit(2);
    }
    return function;
}

int main(int argc, char** argv)
{
    if (argc < 4 || (mono = LoadLibraryA(argv[1])) == NULL)
    {
        fprintf(stderr, "usage: mono_host.exe MONO_DLL ASSEMBLIES PROGRAM.exe [ARGUMENTS...]\n");
        return 2;
    }
    ((void (*)(const char*))find("mono_set_assemblies_path"))(argv[2]);
    void* domain = ((void* (*)(const char*, const char*))find("mono_jit_init_version"))("mono_host", "v4.0.30319");
    void* program = ((void* (*)(void*, const char*))find("mono_domain_assembly_open"))(domain, argv[3]);
    if (program == NULL)
    {
        fprintf(stderr, "mono_host: %s doesn't load\n", argv[3]);
        return 2;
    }
    const int result = ((int (*)(void*, void*, int, char**))find("mono_jit_exec"))(domain, program, argc - 3, argv + 3);
    // Without mono_jit_cleanup(): the process ends.
    fflush(stdout);
    return result;
}
