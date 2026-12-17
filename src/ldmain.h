#ifndef LDMAIN_H
#define LDMAIN_H
// `ld <elf>` so diagnostica; `exec <elf> [args]` diagnostica e executa.
int ld_validate(const char* line);
int ld_load_and_exec(const char* line);
#define ELF_EINVAL  (-22)
#define ELF_ENOEXEC (-8)
#endif
