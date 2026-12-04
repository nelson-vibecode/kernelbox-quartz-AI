# KBox libc (freestanding)

Este diretório contém uma libc mínima para os programas em `apps/`. Ela não é uma libc POSIX completa: fornece chamadas diretas ao Linux e funções básicas de memória, strings e saída, sem NDK, sysroot de runtime, alocador ou `errno`.

## Uso

```c
#include <kbox/libc.h>

int main(int argc, char **argv) {
    printf("Olá, %s (argc=%d)\n", argc > 1 ? argv[1] : "mundo", argc);
    return 0;
}
```

Compile com `./build_apps.sh nome`. O script inclui `libc/include` e gera executáveis estáticos freestanding. A arquitetura é selecionada pelo compilador (`__aarch64__`, `__arm__` ou `__x86_64__`); para ARM64, use um Clang configurado para `aarch64-linux-gnu` ou o Clang AArch64 do Termux. Os binários dependem dos números/ABI de syscall Linux e do ambiente de execução disponível no host.

## API disponível

- Syscalls: `kbox_sys_read`, `kbox_sys_write` e `exit`; retornos de syscall são crus, com erros negativos, sem definir `errno`.
- Memória/strings: `memset`, `memcpy`, `memmove`, `memcmp`, `strlen`, `strcmp`, `strncmp`, `strcpy`, `strncpy`, `strchr`.
- Entrada/saída básica: `getchar`, `putchar`, `puts` e `printf` com `%s`, `%c`, `%d`, `%i`, `%u`, `%x`, `%X`, `%p`, `%%` e modificadores `l`, `ll`, `z`.
- Conversão: `atoi`.

O antigo `apps/ulib.h` continua disponível como camada de compatibilidade (`u_print`, `u_print_int`, `u_streq` etc.). Para ampliar a libc, adicione APIs aqui e mantenha os números de syscall sincronizados com a ABI Linux da arquitetura. Ainda não há `malloc`, streams (`FILE`), filesystem POSIX, threads nem suporte completo a formatos de `printf`.
