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

Cada `apps/<nome>.c` tem o seu proprio `main(int argc, char** argv)` e usa `ulib.h`.
Copie `apps/TEMPLATE.c.txt`, rode `./build_apps.sh <nome>` e, no shell `kern`, use `exec bin/<nome>`.

## Limites atuais

- `exec` ainda nao repassa argumentos.
- Binarios de ate 256KB.
- `mount` e simbolico (so imprime).

## Quartz Desktop (Quartz Interface 1.5)

`src/gui.c` agora e uma interface estilo desktop (a GUI antiga esta em `legacy/gui_classic.c`, fora do build):

- Area de trabalho com icones, plano de fundo (Cristal, Aurora, Floresta, Grade) e menu de contexto (botao direito)
- Barra de tarefas: Menu Quartz, botoes das janelas, relogio/data, "mostrar area de trabalho"
- Janelas: mover, redimensionar, minimizar, maximizar (duplo clique no titulo), fechar, Alt+Tab, Alt+F4
- Apps: Terminal (ate 3), Arquivos (navegar, criar pasta, apagar, abrir texto), Bloco de Notas (edicao, Ctrl+S), Calculadora, Configuracoes
- Configuracoes: tema escuro/claro, cor de destaque, plano de fundo, barra no topo/embaixo, escala, relogio 12/24h, fuso, info do sistema
- Opcoes salvas em `$HOME/kbox_fs/etc/quartz.conf`
- Atalhos: Super = Menu Quartz, Ctrl+Alt+T = terminal, Esc = fechar menus

## Rodar de forma simples

```sh
termux-setup-storage   # uma vez: libera o /sdcard (aparece um pedido de permissao)
bash ./run.sh          # compila, copia para o $HOME e executa (DISPLAY padrao 127.0.0.1:0)
```
No app Arquivos, o botao "SD" abre o /sdcard. O Android nao deixa executar binarios de dentro do /sdcard.

## Executar programas de /sdcard (emulated/0)

O Android bloqueia `execve` em `/sdcard` e `/storage/emulated/0` (montados como noexec).
Agora o Quartz resolve isso sozinho: ao executar um ELF desses lugares ele **copia** o programa
(e as `.so` que estao na mesma pasta) para `$HOME/kbox_fs/.run/<pid>`, roda a copia com
`LD_LIBRARY_PATH` apontando para ela e com a pasta atual no original, e **apaga** tudo no fim.

- Terminal da interface: `cd /sdcard/pasta` e depois `meuprograma args` (ou `./meuprograma`, ou o caminho completo). Limite de 60 s para esses programas.
- Shell `kern`: `exec /sdcard/pasta/meuprograma args` (caminhos de `/sdcard`, `/storage...` sao reais; os demais sao relativos ao kbox_fs).
- `ls` e `cat` tambem enxergam `/sdcard/...` no shell `kern`.

Se ainda aparecer "not found", a mensagem agora diz qual arquivo/interpretador falta
(`ld: interpretador ausente: ...`) ou o erro do execve (`errno 2` = interpretador ou `.so` ausente).

## soinfo: abrir uma .so por dentro

`apps/soinfo.c` le uma biblioteca/ELF (32 ou 64 bits) **sem executar nada** e mostra arquitetura,
dependencias (NEEDED), nome interno e as funcoes exportadas/importadas.
O `run.sh` ja compila os apps; no terminal da interface:

```sh
cd /sdcard/alarms
soinfo libteecl.so            # cabecalho + dependencias + funcoes exportadas
soinfo libteecl.so TEEC       # so simbolos que contem "TEEC"
soinfo libteecl.so -i         # funcoes que a lib importa
```

## soload: carregar uma .so arm64 e chamar funcoes

`native/soload.c` e um programa Android normal (usa `dlopen`), compilado com o clang do **NDK**
por `bash ./build_native.sh` (o `run.sh` ja chama). Se o script nao achar o NDK:
`CC=/caminho/.../bin/aarch64-linux-android24-clang bash ./build_native.sh`.

```sh
cd /sdcard/alarms
soload libminha.so                        # so carrega e confirma
soload libminha.so soma 2 3               # chama long soma(long,long)  -> mostra o retorno
soload libminha.so tamanho s:texto        # s:... passa um ponteiro para o texto
```

- So arm64: lib de 32 bits recebe um aviso (use o `soinfo` para ver o conteudo dela).
- A lib e as `.so` ao lado dela sao copiadas para `kbox_fs/.run` (o Android nao mapeia codigo do /sdcard) e apagadas depois de carregar.
- A funcao e chamada como `long f(long,long,long,long,long,long)`: use `soinfo lib.so` para ver os nomes. Se a funcao travar, o programa fecha com o sinal do erro.
