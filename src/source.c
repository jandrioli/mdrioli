/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* source.c - reading the Markdown input (see source.h). */
#include "source.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define READ_CHUNK_SIZE 4096U
/* /dev/zero must not eat the RAM */
#define MAX_INPUT_MIB 64U
#define MAX_INPUT_BYTES ((size_t)MAX_INPUT_MIB * 1024U * 1024U)
#define URL_SIZE 512U
#define FETCH_TIMEOUT_SECONDS "20"
#define FETCH_MAX_BYTES "20000000"
#define PIPE_ENDS 2
#define EXIT_EXEC_FAILED 127
#define HOST_GITHUB "github.com/"
#define HOST_GITLAB "gitlab.com/"
#define HTTPS_PREFIX "https://"
#define HTTP_PREFIX "http://"
#define UTF8_BOM "\xEF\xBB\xBF"

typedef enum {
    READ_OK = 0,
    READ_ERR_TOO_LARGE, /* over the limit: reading stopped there */
    READ_ERR_FAILED     /* read error, or out of memory */
} read_result_t;

static read_result_t read_stream(FILE *stream, strbuf_t *text, size_t max_bytes)
{
    char chunk[READ_CHUNK_SIZE];
    size_t count = 0U;

    while ((count = fread(chunk, 1U, sizeof(chunk), stream)) > 0U) {
        if (count > (max_bytes - text->length)) {
            return READ_ERR_TOO_LARGE;
        } else {
            sb_add(text, chunk, count);
        }
        if (text->is_failed) {
            return READ_ERR_FAILED; /* out of memory */
        } else {
            /* Nothing */
        }
    }
    return (ferror(stream) || text->is_failed) ? READ_ERR_FAILED : READ_OK;
}

/* Says why reading `name` (a path, or "standard input") failed. */
static void describe_read_error(read_result_t result, const char *name,
                                bool allow_large_input, char *message,
                                size_t message_size)
{
    switch (result) {
        case READ_ERR_TOO_LARGE:
            (void)snprintf(message, message_size,
                           "%s is over %u MiB, the most mdrioli reads", name,
                           allow_large_input ? SB_MAX_MIB : MAX_INPUT_MIB);
            break;
        case READ_ERR_FAILED:
        case READ_OK: /* not called for success; keep a message anyway */
        default:
            (void)snprintf(message, message_size, "unable to read %s", name);
            break;
    }
}

/* glow prints Go-style lower-case errors: "no such file or directory". */
static void describe_errno(char *out, size_t size)
{
    (void)snprintf(out, size, "%s", strerror(errno));
    if ((size > 0U) && isupper((unsigned char)out[0])) {
        out[0] = (char)tolower((unsigned char)out[0]);
    } else {
        /* Nothing */
    }
}

static source_result_t load_file(const char *path, bool allow_large_input,
                                 strbuf_t *text, char *message,
                                 size_t message_size)
{
    struct stat info;
    char reason[URL_SIZE];
    FILE *file = NULL;
    read_result_t result = READ_OK;

    if ((0 == stat(path, &info)) && S_ISDIR(info.st_mode)) {
        return SOURCE_IS_DIRECTORY;
    }
    file = fopen(path, "rb");
    if (NULL == file) {
        describe_errno(reason, sizeof(reason));
        (void)snprintf(message, message_size,
                       "unable to open file: open %s: %s", path, reason);
        return SOURCE_ERR_FAILED;
    }
    result = read_stream(file, text,
                         allow_large_input ? SB_MAX_BYTES : MAX_INPUT_BYTES);
    (void)fclose(file);
    if (READ_OK != result) {
        describe_read_error(result, path, allow_large_input, message,
                            message_size);
        return SOURCE_ERR_FAILED;
    }
    return SOURCE_OK;
}

static bool is_safe_url(const char *url)
{
    size_t index = 0U;

    for (index = 0U; '\0' != url[index]; index++) {
        if (!isgraph((unsigned char)url[index])) {
            return false;
        }
    }
    return (index > 0U) && (index < URL_SIZE);
}

/* Runs curl without a shell, so the URL can never be interpreted. */
static source_result_t fetch_url(const char *url, const char *accept,
                                 strbuf_t *text, char *message,
                                 size_t message_size)
{
    int pipe_fds[PIPE_ENDS];
    pid_t child = 0;
    FILE *stream = NULL;
    int status = 0;
    bool is_read = false;

    if (!is_safe_url(url) || (0 != pipe(pipe_fds))) {
        (void)snprintf(message, message_size, "unable to fetch %s", url);
        return SOURCE_ERR_FAILED;
    }
    child = fork();
    if (0 == child) {
        (void)dup2(pipe_fds[1], STDOUT_FILENO);
        (void)close(pipe_fds[0]);
        (void)close(pipe_fds[1]);
        // fixed program, URL is one argument, no shell: see SECURITY-AUDIT.md
        // nosemgrep
        (void)execlp("curl", "curl", "-fsSL", "--max-time",
                     FETCH_TIMEOUT_SECONDS, "--max-filesize", FETCH_MAX_BYTES,
                     "--proto", "=http,https", "--proto-redir", "=http,https",
                     "-A", "mdrioli", "-H", accept, "--", url, (char *)NULL);
        _exit(EXIT_EXEC_FAILED);
    }
    (void)close(pipe_fds[1]);
    stream = fdopen(pipe_fds[0], "r");
    /* curl stops at FETCH_MAX_BYTES, far below our limit */
    is_read = (child > 0) && (NULL != stream) &&
              (READ_OK == read_stream(stream, text, MAX_INPUT_BYTES));
    if (NULL != stream) {
        (void)fclose(stream);
    } else {
        (void)close(pipe_fds[0]);
    }
    if (child > 0) {
        (void)waitpid(child, &status, 0);
    } else {
        /* Nothing: fork failed, so there is no child to reap */
    }
    if (!is_read || !WIFEXITED(status) || (0 != WEXITSTATUS(status))) {
        (void)snprintf(message, message_size, "unable to fetch %s", url);
        return SOURCE_ERR_FAILED;
    }
    return SOURCE_OK;
}

/* Returns "owner/repo" if rest has exactly two path parts, else NULL. */
static bool is_repo_path(const char *rest)
{
    const char *slash = strchr(rest, '/');
    size_t index = 0U;

    if ((NULL == slash) || (slash == rest) || ('\0' == slash[1]) ||
        (NULL != strchr(slash + 1, '/')) || (NULL != strstr(rest, ".."))) {
        return false;
    }
    for (index = 0U; '\0' != rest[index]; index++) {
        if (!isalnum((unsigned char)rest[index]) && ('/' != rest[index]) &&
            ('.' != rest[index]) && ('_' != rest[index]) &&
            ('-' != rest[index])) {
            return false; /* owner/repo only: no ?, #, % or .. tricks */
        }
    }
    return true;
}

/* Maps a repo address to its README URL; false if it is not one. */
static bool readme_url(const char *source, char *url, size_t size)
{
    const char *rest = source;

    if (0 == strncmp(rest, HTTPS_PREFIX, strlen(HTTPS_PREFIX))) {
        rest += strlen(HTTPS_PREFIX);
    } else {
        /* Nothing */
    }
    if ((0 == strncmp(rest, HOST_GITHUB, strlen(HOST_GITHUB))) &&
        is_repo_path(rest + strlen(HOST_GITHUB))) {
        (void)snprintf(url, size, "https://api.github.com/repos/%s/readme",
                       rest + strlen(HOST_GITHUB));
        return true;
    } else if ((0 == strncmp(rest, HOST_GITLAB, strlen(HOST_GITLAB))) &&
               is_repo_path(rest + strlen(HOST_GITLAB))) {
        (void)snprintf(url, size, "https://gitlab.com/%s/-/raw/HEAD/README.md",
                       rest + strlen(HOST_GITLAB));
        return true;
    } else {
        return false;
    }
}

static bool is_http_url(const char *source)
{
    return (0 == strncmp(source, HTTPS_PREFIX, strlen(HTTPS_PREFIX))) ||
           (0 == strncmp(source, HTTP_PREFIX, strlen(HTTP_PREFIX)));
}

source_result_t source_load(const char *source, bool allow_large_input,
                            strbuf_t *text, char *message, size_t message_size)
{
    char url[URL_SIZE];
    read_result_t result = READ_OK;

    if ((NULL == source) || (0 == strcmp(source, "-"))) {
        result = read_stream(
            stdin, text, allow_large_input ? SB_MAX_BYTES : MAX_INPUT_BYTES);
        if (READ_OK != result) {
            describe_read_error(result, "standard input", allow_large_input,
                                message, message_size);
            return SOURCE_ERR_FAILED;
        }
        return SOURCE_OK;
    }
    if (readme_url(source, url, sizeof(url)) && (0 != access(source, F_OK))) {
        return fetch_url(url, "Accept: application/vnd.github.raw", text,
                         message, message_size);
    } else if (is_http_url(source)) {
        return fetch_url(source, "Accept: text/markdown, text/plain", text,
                         message, message_size);
    } else {
        return load_file(source, allow_large_input, text, message,
                         message_size);
    }
}

bool source_is_url(const char *source)
{
    char url[URL_SIZE];

    if ((NULL == source) || (0 == strcmp(source, "-"))) {
        return false;
    } else {
        /* Nothing */
    }
    return is_http_url(source) || (readme_url(source, url, sizeof(url)) &&
                                   (0 != access(source, F_OK)));
}

bool source_is_local_file(const char *source)
{
    struct stat info;

    if ((NULL == source) || (0 == strcmp(source, "-")) || is_http_url(source)) {
        return false;
    }
    /* A repo address is fetched only when no such local path exists. */
    return (0 == stat(source, &info)) && S_ISREG(info.st_mode);
}

size_t source_bom_length(const char *text, size_t length)
{
    return ((length >= strlen(UTF8_BOM)) &&
            (0 == memcmp(text, UTF8_BOM, strlen(UTF8_BOM))))
               ? strlen(UTF8_BOM)
               : 0U;
}
