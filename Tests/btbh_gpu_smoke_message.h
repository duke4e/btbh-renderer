/* A report's message that names a file by its path, in the smokes (since 0.27.1). A report's message holds 255
 * characters (BTBHGPUSceneReport.message[256] and its siblings: public structs, whose size doesn't change), so in a
 * long build folder (macOS's TMPDIR, /var/folders/<2>/<28>/T/..., or a long worktree name) a message that ends with a
 * path is cut short. Since 0.27.1 every refusal that names a file by its path (a shader, a lookup table, a texture
 * array's layer) names the file first, then the path: a smoke checks which file a refusal names with
 * smoke_message_names, the path whole, or the file's name and as much of the path as the message kept. */
#ifndef BTBH_GPU_SMOKE_MESSAGE_H
#define BTBH_GPU_SMOKE_MESSAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* The fewest characters of the path a cut message must have kept: every message that ends with a path says what it is
   about in fewer than 255 - 32 characters before it (the longest, a stale lean scene shader's, 193 with a Metal
   library's name). */
#define SMOKE_MESSAGE_PATH_KEPT 32u

/* Whether `message` (a report's, `capacity` bytes) names `path`, or the start of one (a folder and the start of a file
   name: the part after its last '/' or '\\' is taken as the file's name). True when the message holds it whole; or
   when the message filled its capacity (it was cut), names the file (its name anywhere in the message: a refusal names
   it before the path) and ends with the path's first characters, at least SMOKE_MESSAGE_PATH_KEPT of them. False for
   an empty path, and for a message that wasn't cut and doesn't hold the whole path. A cut message without the file's
   name says on stderr which it is: one that names another file, or one cut before the file's name. */
static inline bool smoke_message_names(const char *message, size_t capacity, const char *path) {
    if (message == NULL || path == NULL || path[0] == '\0') {
        return false;
    }
    if (strstr(message, path) != NULL) {
        return true;
    }
    const size_t length = strlen(message);
    if (capacity == 0u || length + 1u != capacity) {
        return false;
    }
    const size_t path_length = strlen(path);
    if (path_length <= SMOKE_MESSAGE_PATH_KEPT) {
        return false;
    }
    /* The file's name as the library takes it (btbh_gpu_path_name): after the last separator, those at its end kept
       with it; the whole path when it is only separators. */
    const char *end = path + path_length;
    while (end > path && (end[-1] == '/' || end[-1] == '\\')) {
        --end;
    }
    const char *name = end;   /* (only separators: `end` is `path`, and so is the name) */
    while (name > path && name[-1] != '/' && name[-1] != '\\') {
        --name;
    }
    size_t kept_found = 0u;
    for (size_t kept = path_length - 1u < length ? path_length - 1u : length; kept >= SMOKE_MESSAGE_PATH_KEPT;
         --kept) {
        if (memcmp(message + length - kept, path, kept) == 0) {
            kept_found = kept;
            break;
        }
    }
    if (strstr(message, name) == NULL) {
        /* Which of two cases: before the path it kept, the message names another file (a name with this one's
           extension: a name-first refusal about a sibling), or it names none (a refusal cut before the file's name). */
        const char *extension = strchr(name, '.');
        bool another = false;
        if (extension != NULL && kept_found > 0u) {
            const char *first = strstr(message, extension);
            another = first != NULL && first < message + length - kept_found;
        }
        if (another) {
            fprintf(stderr, "smoke_message_names: the message names another file, not %s: \"%s\"\n", name, message);
        } else if (extension != NULL && kept_found > 0u) {
            fprintf(stderr, "smoke_message_names: the message was cut before the file's name (%s), so it could name "
                "any file in its folder: \"%s\"\n", name, message);
        } else {
            fprintf(stderr, "smoke_message_names: the message doesn't name %s (cut before it, or it names another "
                "file): \"%s\"\n", name, message);
        }
        return false;
    }
    return kept_found > 0u;
}

#endif
