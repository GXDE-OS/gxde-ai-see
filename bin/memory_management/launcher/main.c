// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Launcher only: all memory operations remain in the original Java program.
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    size_t capacity = 4096;
    char *path = NULL;
    for (;;) {
        char *next = realloc(path, capacity);
        if (!next) { free(path); return 127; }
        path = next;
        ssize_t count = readlink("/proc/self/exe", path, capacity - 1);
        if (count < 0) { perror("Cannot locate memory launcher"); free(path); return 127; }
        if ((size_t)count < capacity - 1) { path[count] = '\0'; break; }
        if (capacity >= 1024 * 1024) { free(path); return 127; }
        capacity *= 2;
    }
    char *slash = strrchr(path, '/');
    if (!slash) { free(path); return 127; }
    *slash = '\0';
    char *java = NULL, *classpath = NULL, *library = NULL, *property = NULL;
    if (asprintf(&java, "%s/../lib/runtime/bin/java", path) < 0 ||
        asprintf(&classpath, "%s/../lib/app/*", path) < 0 ||
        asprintf(&library, "%s/../lib/jni/libsqlitejdbc.so", path) < 0 ||
        asprintf(&property, "-Dorg.sqlite.lib.path=%s/../lib/jni", path) < 0) {
        free(java); free(classpath); free(library); free(property); free(path); return 127;
    }
    char **arguments = calloc((size_t)argc + 8, sizeof(char *));
    if (!arguments) return 127;
    size_t i = 0;
    arguments[i++] = java;
    if (access(library, R_OK) == 0) arguments[i++] = property;
    arguments[i++] = "-cp";
    arguments[i++] = classpath;
    arguments[i++] = "top.gxde.ai.mem.mgr.Main";
    for (int j = 1; j < argc; ++j) arguments[i++] = argv[j];
    arguments[i] = NULL;
    execv(java, arguments);
    fprintf(stderr, "Cannot start private Java runtime: %s\n", strerror(errno));
    free(arguments); free(java); free(classpath); free(library); free(property); free(path);
    return 127;
}
