/*
 * script.h - the scene scripts ("action lists") and the queue that runs
 * them.
 *
 * The queue holds up to 9 scripts, each with the line it is at and the
 * actor it runs for, linked in the order they were queued. The
 * interpreter (Script_process, 0x402120) is not written yet: scripts are
 * queued and logged, not run.
 */

#ifndef SAN_SCRIPT_H
#define SAN_SCRIPT_H

#include "sanitarium.h"

#define SCRIPT_QUEUE_SIZE 10    /* entry 0 is never used */

struct script_entry {
    int script;                 /* -1: free */
    int line;
    int actor;
    int next, prev;             /* entry indices, 0: none */
};

struct script_queue {
    struct script_entry entries[SCRIPT_QUEUE_SIZE];
    int first, last;
    int skip;                   /* g_skipProcessing: nothing is queued */
};

extern struct script_queue g_scripts;

void script_reset(void);
/* sntrm.exe 0x401050 Script_queueScript */
void script_queue(int script, int actor);
/* sntrm.exe 0x401000 Script_isInQueue */
int script_in_queue(int script);

#endif /* SAN_SCRIPT_H */
