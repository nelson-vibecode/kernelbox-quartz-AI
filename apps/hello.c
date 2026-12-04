#include "ulib.h"

int main(int argc, char** argv) {
    u_print("hello do kbox!\n");
    u_print("argc = "); u_print_int(argc); u_print("\n");
    for (int i = 0; i < argc; i++) {
        u_print("argv["); u_print_int(i); u_print("] = "); u_print(argv[i]); u_print("\n");
    }
    return 0;
}
