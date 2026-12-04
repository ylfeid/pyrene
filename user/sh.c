// SPDX-License-Identifier: GPL-2.0-only
/* A tiny shell: runs the embedded programs by name, one at a time. */
#include "ulib.h"

#define LINE_MAX    128

static void help(void)
{
    puts("builtins: help, exit\n"
         "programs: hello, syscalls, isolate, sh, fault_null, fault_kernel,\n"
         "          fault_wtext, fault_xdata, fault_udf, fault_stack\n");
}

/* Strips leading and trailing blanks and the newline, in place. */
static char *trim(char *s, long n)
{
    while (n && (s[n - 1] == '\n' || s[n - 1] == ' '))
        n--;
    s[n] = '\0';
    while (*s == ' ')
        s++;
    return s;
}

static void run(const char *name)
{
    long pid = spawn(name, strlen(name));
    long code;

    if (pid == -ENOENT) {
        puts("sh: ");
        puts(name);
        puts(": not found\n");
        return;
    }
    if (pid < 0) {
        puts("sh: could not start ");
        puts(name);
        puts("\n");
        return;
    }
    code = wait(pid);
    if (code) {
        puts("[");
        puts(name);
        puts(" exited with ");
        putnum(code);
        puts("]\n");
    }
}

int main(void)
{
    char buf[LINE_MAX];

    puts("pyrene sh, type help\n");
    for (;;) {
        long n;
        char *cmd;

        puts("$ ");
        n = read(0, buf, sizeof(buf) - 1);
        if (n <= 0)
            return 1;
        cmd = trim(buf, n);
        if (!*cmd)
            continue;
        if (!strcmp(cmd, "exit"))
            return 0;
        if (!strcmp(cmd, "help"))
            help();
        else
            run(cmd);
    }
}
