// Teste minimo: sem libc e sem ulib.h. So _start + write + exit.
// ./build_apps.sh rawhello   e depois   ~/kbox_fs/bin/rawhello
#if defined(__aarch64__)
__asm__(".text\n.global _start\n.type _start, %function\n_start:\n"
        "  mov x0, #1\n  adr x1, 1f\n  mov x2, #15\n  mov x8, #64\n  svc #0\n"  // write
        "  mov x0, #0\n  mov x8, #93\n  svc #0\n"                               // exit
        "1: .ascii \"ola do ELF cru\\n\"\n");
#elif defined(__arm__)
__asm__(".text\n.arm\n.global _start\n.type _start, %function\n_start:\n"
        "  mov r0, #1\n  adr r1, 1f\n  mov r2, #15\n  mov r7, #4\n  svc #0\n"
        "  mov r0, #0\n  mov r7, #1\n  svc #0\n"
        "1: .ascii \"ola do ELF cru\\n\"\n");
#elif defined(__x86_64__)
__asm__(".text\n.global _start\n_start:\n"
        "  mov $1, %eax\n  mov $1, %edi\n  lea 1f(%rip), %rsi\n  mov $15, %edx\n  syscall\n"
        "  mov $60, %eax\n  xor %edi, %edi\n  syscall\n"
        "1: .ascii \"ola do ELF cru\\n\"\n");
#endif
