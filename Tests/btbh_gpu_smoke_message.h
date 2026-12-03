/* A report's message that names a file by its path, in the smokes (since 0.27.1). A report's message holds 255
 * characters (BTBHGPUSceneReport.message[256] and its siblings: public structs, whose size doesn't change), so in a
 * long build folder (macOS's TMPDIR, /var/folders/<2>/<28>/T/..., or a long worktree name) a message that ends with a
 * path is cut short, and the file's name at its end is the first thing lost. A smoke that checks which file a refusal
 * names checks the path with smoke_message_names: whole, or as much of it as the message kept. */
#ifndef BTBH_GPU_SMOKE_MESSAGE_H
#define BTBH_GPU_SMOKE_MESSAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* The fewest characters of the path a cut message must have kept: every message that ends with a path says what it is
   about in fewer than 255 - 32 characters before it (the longest, a stale lean scene shader's, 193 with a Metal
   library's name). */
#define SMOKE_MESSAGE_PATH_KEPT 32u

/* Whether `message` (a report's, `capacity` bytes) names `path`, or the start of one (a folder and the start of a file
   name): the message holds it whole; or the message filled its capacity (it was cut) and ends with the path's first
   characters, at least SMOKE_MESSAGE_PATH_KEPT of them. A message that wasn't cut must hold the whole path. */
static inline bool smoke_message_names(const char *message, size_t capacity, const char *path) {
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
    for (size_t kept = path_length - 1u < length ? path_length - 1u : length; kept >= SMOKE_MESSAGE_PATH_KEPT;
         --kept) {
        if (memcmp(message + length - kept, path, kept) == 0) {
            return true;
        }
    }
    return false;
}

#endif
