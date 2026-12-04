# kernelbox-quartz-AI

Built 100% with AI (no manual coding). Exploring the limits of AI-driven development.

## Goal

The goal of this project is to see how far AI can go in building and improving a small kernel, with no manual coding.

## My role

I will only help fix a few bugs, if necessary. All other code is written by AI.

## Credits

Based on [kernelbox-quartz](https://github.com/finnthehuman-devel/kernelbox-quartz) by finnthehuman-devel, shared with the author's permission.

## License

Licensed under the GNU General Public License v3.0. See the [LICENSE](LICENSE) file.

## Build (sem libc / sem ndk-sysroot)

So precisa do `clang` (Termux/AndroidIDE, aarch64). Tudo e freestanding, com syscalls diretas.

```sh
./build.sh run        # compila src/*.c e executa o kbox_system
./build_apps.sh       # compila apps/*.c para ~/kbox_fs/bin
```

Se der `Permission denied` ao executar, copie o `kbox_system` para uma pasta dentro do `$HOME`.

## Programas (apps/)

Cada `apps/<nome>.c` tem o seu proprio `main(int argc, char** argv)` e pode incluir `ulib.h` (compatibilidade) ou `<kbox/libc.h>` (API nova). Copie `apps/TEMPLATE.c.txt`, rode `./build_apps.sh <nome>` e, no shell `kern`, use `exec bin/<nome>`.

A libc freestanding, com chamadas Linux adaptadas em tempo de compilação para AArch64, ARM32 e x86_64, fica em `libc/include/kbox/libc.h`. Escopo e API: [`libc/README.md`](libc/README.md). Ela não é uma implementação completa de libc/POSIX.

## Limites atuais

- `exec` ainda nao repassa argumentos.
- Binarios de ate 256KB.
- `mount` e simbolico (so imprime).
- A libc fornece apenas um subconjunto freestanding; nao inclui alocador, `errno` ou POSIX completo.
