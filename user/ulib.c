// SPDX-License-Identifier: GPL-2.0-only
#include "ulib.h"

size_t strlen(const char *s)
{
    size_t n = 0;

    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

void puts(const char *s)
{
    write(1, s, strlen(s));
}

/* Writes v in decimal at out, without a terminator; returns the length. */
size_t numtostr(long v, char *out)
{
    char buf[24];
    int i = sizeof(buf);
    unsigned long u = v < 0 ? -(unsigned long)v : (unsigned long)v;
    size_t n;

    do {
        buf[--i] = '0' + u % 10;
        u /= 10;
    } while (u);
    if (v < 0)
        buf[--i] = '-';
    n = sizeof(buf) - i;
    for (size_t k = 0; k < n; k++)
        out[k] = buf[i + k];
    return n;
}

/* Appends s to the string at dst; returns the new end. */
char *strappend(char *dst, const char *s)
{
    while (*s)
        *dst++ = *s++;
    *dst = '\0';
    return dst;
}

void putnum(long v)
{
    char buf[24];

    write(1, buf, numtostr(v, buf));
}
