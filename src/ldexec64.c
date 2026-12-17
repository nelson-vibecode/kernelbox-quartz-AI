// ldexec64.c — comandos `ld` e `exec` do shell kern. Sem libc.
// Nao ha loader em memoria: o diagnostico fica em elfcheck.c (le so os
// cabecalhos, sem limite de tamanho) e quem carrega e executa e o execve.
#include "ldmain.h"
#include "bus.h"

// separa "programa args" (programa pode vir entre aspas) e poe '/' na frente
static const char* split(const char* line, char* path, int cap) {
    int j = 0;
    while (*line == ' ') line++;
    char q = 0;
    if (*line == '"' || *line == '\'') q = *line++;
    while (line[0] == '.' && line[1] == '/') line += 2;
    if (*line != '/') path[j++] = '/';
    while (*line && (q ? *line != q : *line != ' ')) {
        if (j >= cap - 1) return 0;
        path[j++] = *line++;
    }
    path[j] = 0;
    if (q && *line == q) line++;
    while (*line == ' ') line++;
    return line;
}

int ld_validate(const char* line) {
    char path[512];
    if (!split(line, path, sizeof(path))) { eipc_print("ld: caminho longo demais\n"); return ELF_EINVAL; }
    return hvcbus_call(HVC_ELF_CHECK, path) ? ELF_ENOEXEC : 0;
}

int ld_load_and_exec(const char* line) {
    char path[512];
    const char* args = split(line, path, sizeof(path));
    if (!args) { eipc_print("ld: caminho longo demais\n"); return ELF_EINVAL; }
    if (hvcbus_call(HVC_ELF_CHECK, path)) return ELF_ENOEXEC;
    eipc_exec_req er = { path, *args ? args : 0 };
    long rc = eipc_call(0, EIPC_SYS_EXEC_PATH, &er);
    if (rc != 0) { eipc_print("ld: exec falhou\n"); return (int)rc; }
    return 0;
}
