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

---

## O que é

O **Quartz** é um mini sistema para Android (aarch64) escrito em C **freestanding**: sem libc e sem `ndk-sysroot`, só syscalls Linux diretas. Ele é composto por:

- um **hipervisor** (`src/cvm_hv.c`) que mantém um "chroot falso" (`kbox_fs`) e executa programas;
- um **kernel** e um shell (`kern`) que conversam com o hipervisor por um barramento (`bus.h`);
- um **carregador de ELF** (`src/ldexec64.c`) que valida e executa binários aarch64;
- o **Quartz Desktop** (`src/gui.c`), uma interface gráfica que fala o protocolo X11 direto por TCP.

## Requisitos

- Android com **Termux** (ou outro terminal) e `clang` (`pkg install clang`).
- Para a interface gráfica: um servidor X11 no próprio celular (por exemplo, o XSDL).
- Para o `soload` (opcional): o clang do **NDK**.

## Rodar de forma simples

```sh
termux-setup-storage   # uma vez: libera o /sdcard (aparece um pedido de permissão)
bash ./run.sh          # compila, copia para o $HOME e executa (DISPLAY padrão 127.0.0.1:0)
```

O `run.sh` compila o sistema, os apps (`apps/`) e os programas nativos (`native/`). Se os apps ou o `native/` não compilarem, ele avisa e o Quartz roda mesmo assim.

## Build manual

```sh
./build.sh run           # compila src/*.c e executa o kbox_system
./build_apps.sh          # compila apps/*.c para ~/kbox_fs/bin
bash ./build_native.sh   # compila native/*.c com o clang do NDK
```

O Android não executa arquivos do `/sdcard` nem de pastas de projeto (como `AndroidIDEProjects`). Por isso o `build.sh run` copia o `kbox_system` para o `$HOME` antes de executar. Se der `Permission denied`, copie o binário para uma pasta dentro do `$HOME`.

Para quem usa o AndroidIDE, o `build.gradle` tem tarefas que só chamam os scripts: `./gradlew buildKernel`, `./gradlew buildApps` e `./gradlew cleanKernel`.

## Estrutura

| Pasta/arquivo | Conteúdo |
|---|---|
| `src/cvm_hv.c` | Hipervisor: chroot falso, listar/ler arquivos, executar programas |
| `src/kernel.c`, `src/kern.c` | Boot e shell `kern` |
| `src/ldexec64.c`, `src/ldmain.h` | Carregador/validador de ELF aarch64 |
| `src/bus.h`, `eipc.c`, `hvcbus.c` | Barramento kernel ↔ hipervisor |
| `src/gui.c` | Quartz Desktop (X11 sem libc) |
| `apps/` | Programas para o Quartz (sem libc): `hello`, `soinfo`, e `ulib.h` |
| `native/` | Programas Android normais (usam `dlopen`): `soload` |
| `legacy/` | GUI antiga (`gui_classic.c`), fora do build |
| `alt/` | Versão antiga do hipervisor sem libc, fora do build |
| `xbd.sh` | Script herdado do projeto original; depende de um `./xc` que não está neste repositório |

## Como o Quartz funciona

1. O `kbox_system` inicia o hipervisor, que chama `kbox_main` (`kernel.c`).
2. O kernel pede o chroot falso. O `kbox_fs` fica em `$HOME/kbox_fs` (o `kernel.c` tenta primeiro `/data/data/com.termux/files/home/kbox_fs` e, se não conseguir criar, o hipervisor usa o `$HOME`).
3. As "montagens" (`/system`, `/dev`, `/lib`, `/boot`, `/apex`, `/etc`, `/proc`, `/sys`) são simbólicas: só imprimem. Para essas pastas, a consulta de arquivos cai no caminho real do Android quando não existe nada igual dentro do `kbox_fs`.
4. O `kern_main` abre a interface gráfica direto. Ao fechá-la, você cai no shell `kern`.

Regras de caminho: caminhos relativos ficam dentro do `kbox_fs`; `/sdcard`, `/storage`, `/mnt/sdcard` e `/mnt/user` são **caminhos reais** do Android; `..` é recusado.

## Shell `kern`

| Comando | O que faz |
|---|---|
| `ls [pasta]` | Lista (ordenado, sem arquivos ocultos, até 1024 itens) |
| `cat <arquivo>` | Mostra o conteúdo de um arquivo |
| `ld <elf>` | Só valida o ELF, sem executar |
| `exec <elf> [args]` | Executa um ELF aarch64 (até 15 argumentos, separados por espaço, sem aspas, 256 bytes no total) |
| `gui` | Abre a interface gráfica de novo |
| `exit` | Sai |

## Carregador de ELF

O `ld`/`exec` aceita ELF64 little-endian aarch64 (`ET_EXEC` ou `ET_DYN`, com ou sem interpretador). Recusa:

- ARM32 ("stage-2") e x86_64;
- objetos relocáveis (`.o`);
- ELF cujo `PT_INTERP` não existe no sistema (a mensagem mostra qual interpretador falta).

O programa roda **direto do arquivo**, com `fork` + `execve`, e o hipervisor imprime o código de saída (ou o sinal que o matou). O Quartz só executa um programa por vez.

## Quartz Desktop (Quartz Interface 1.5)

Conecta no X11 em `127.0.0.1:<6000 + número do DISPLAY>` (padrão `127.0.0.1:0`), sem autenticação. Sem servidor X, mostra "sem conexão X11" e continua no shell `kern`.

- Área de trabalho com ícones, plano de fundo (Cristal, Aurora, Floresta, Grade) e menu de contexto (botão direito): Novo terminal, Arquivos, Personalizar, Configurações de tela, Atualizar
- Barra de tarefas: Menu Quartz, botões das janelas, relógio/data, "mostrar área de trabalho"
- Janelas: mover, redimensionar, minimizar, maximizar (duplo clique no título), fechar, Alt+Tab, Alt+F4
- Apps: Terminal (até 3), Arquivos (até 3), Bloco de Notas (até 3), Calculadora, Configurações, e "Sobre o Quartz"
- Atalhos: Super = Menu Quartz, Ctrl+Alt+T = terminal, Alt+F4 = fechar, Alt+Tab = alternar janela, Esc = fechar menus

**Terminal:** cada comando roda em `/system/bin/sh -c` com limite de **10 s** (**60 s** para ELFs do `/sdcard`) e sem entrada interativa (`stdin` vem de `/dev/null`). O `PATH` inclui `kbox_fs/bin`, então apps como o `soinfo` rodam pelo nome. Comandos internos: `cd`, `clear`, `whoami` (sempre mostra `root`), `exit`, `help`. Atalhos na barra do terminal: `ls`, `pwd`, `cd ..`, `uname`, `clear`.

**Arquivos:** Sobe, Início, Raiz, SD, Atual, Pasta+, Arq+, Renom., Copiar, Cortar, Colar, Apagar (também a tecla Delete). O botão "SD" abre o `/sdcard`.

**Bloco de Notas:** edição, Ctrl+S para salvar, pergunta antes de descartar alterações.

**Configurações:** tema escuro/claro, cor de destaque, plano de fundo, barra no topo/embaixo, escala, relógio 12/24 h, fuso horário, abrir com um clique e informações do sistema. Salvas em `$HOME/kbox_fs/etc/quartz.conf`.

A interface usa sempre `$HOME/kbox_fs` como raiz. A cada abertura ela cria as pastas básicas (`system dev lib etc proc sys bin root tmp`) e regrava o `etc/passwd`.

## Executar programas de /sdcard (emulated/0)

O Android bloqueia `execve` em `/sdcard` e `/storage/emulated/0` (montados como noexec). O Quartz resolve isso sozinho: ao executar um ELF desses lugares, ele **copia** o programa (e as `.so` que estão na mesma pasta, até 64) para `$HOME/kbox_fs/.run/<pid>`, roda a cópia com `LD_LIBRARY_PATH` apontando para ela e com a pasta atual no original, e **apaga** tudo no fim.

- Terminal da interface: `cd /sdcard/pasta` e depois `meuprograma args` (ou `./meuprograma`, ou o caminho completo).
- Shell `kern`: `exec /sdcard/pasta/meuprograma args`.
- `ls` e `cat` também enxergam `/sdcard/...` no shell `kern`.

Se aparecer "not found", a mensagem diz qual arquivo ou interpretador falta (`ld: interpretador ausente: ...`) ou o erro do `execve` (`errno 2` = interpretador ou `.so` ausente).

## Programas (apps/)

Cada `apps/<nome>.c` tem o seu próprio `main(int argc, char** argv)` e usa `ulib.h`, um mini runtime sem libc (aarch64, arm e x86_64 só para teste) com `u_print`, `u_print_int`, `u_print_hex`, `u_putc`, `u_strlen`, `u_streq`, `u_open`, `u_close`, `sys_read`, `sys_write` e `sys_exit`.

Para criar um programa novo: copie `apps/TEMPLATE.c.txt` para `apps/<nome>.c`, rode `./build_apps.sh <nome>` e, no `kern`, use `exec bin/<nome>`.

### soinfo: abrir uma .so por dentro

Lê uma biblioteca/ELF (32 ou 64 bits) **sem executar nada** (arquivos de até 16 MB) e mostra arquitetura, dependências (NEEDED), nome interno e funções exportadas/importadas.

```sh
cd /sdcard/alarms
soinfo libteecl.so            # cabeçalho + dependências + funções exportadas
soinfo libteecl.so TEEC       # só símbolos que contêm "TEEC"
soinfo libteecl.so -i         # funções que a lib importa
```

## soload: carregar uma .so arm64 e chamar funções

`native/soload.c` é um programa Android normal (usa `dlopen`), compilado com o clang do **NDK** por `bash ./build_native.sh` (o `run.sh` já chama). Se o script não achar o NDK:
`CC=/caminho/.../bin/aarch64-linux-android24-clang bash ./build_native.sh`.

```sh
cd /sdcard/alarms
soload libminha.so                        # só carrega e confirma
soload libminha.so soma 2 3               # chama long soma(long,long) -> mostra o retorno
soload libminha.so tamanho s:texto        # s:... passa um ponteiro para o texto
```

- Só arm64: lib de 32 bits recebe um aviso (use o `soinfo` para ver o conteúdo dela).
- A lib e as `.so` ao lado dela (até 64) são copiadas para `kbox_fs/.run` e apagadas depois de carregar.
- A função é chamada como `long f(long,long,long,long,long,long)`: use `soinfo lib.so` para ver os nomes. Se a função travar, o programa fecha com o sinal do erro.

## Limites atuais

- Tamanho máximo do ELF: 100 MB. O loader lê só os primeiros 256 KB para validar (cabeçalho, program headers e interpretador).
- Argumentos do `exec`: até 15, separados por espaço, sem aspas, 256 bytes no total.
- `mount` é simbólico (só imprime).
- Só ELF aarch64 de 64 bits executa (ARM32 e x86_64 são recusados).
- Um programa por vez; o terminal da interface não suporta programas interativos.
