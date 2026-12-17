#ifndef ELFCHECK_H
#define ELFCHECK_H
// Le os cabecalhos do ELF (sem carregar nem executar) e escreve o diagnostico em rep.
//   0 = pode executar
//   1 = nao e ELF ou nao abriu (ex.: script): quem chama decide
//  -1 = e ELF, mas NAO vai rodar neste aparelho (motivo em rep)
int elf_check(const char* path, char* rep, int cap);
extern long g_pagesz;   // AT_PAGESZ, preenchido no _hv_start
#endif
