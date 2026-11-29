/* Smoke test for the QNX build-and-run path: prints the OS it runs on. */
#include <stdio.h>
#include <sys/utsname.h>

int main(void) {
    struct utsname u;
    uname(&u);
    printf("hello from battery-memory on %s %s %s\n", u.sysname, u.release, u.machine);
    return 0;
}
