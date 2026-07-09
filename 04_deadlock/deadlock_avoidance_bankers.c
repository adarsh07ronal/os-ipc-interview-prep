/*
 * DEADLOCK AVOIDANCE: Banker's Algorithm
 * ------------------------------------------
 * Prevention (previous file) changes HOW you acquire locks structurally.
 * Avoidance is different: the system knows, ahead of time, each
 * process's MAXIMUM possible resource demand, and before granting any
 * request it simulates "what if I grant this?" and only grants it if
 * the resulting state is still SAFE (i.e. there's still some order in
 * which every process could finish even in the worst case).
 *
 * TRICK (the interview-favorite distinction):
 *   - Deadlock PREVENTION: attack one of the 4 Coffman conditions
 *     structurally (e.g. lock ordering). Cheap, but limits what you can
 *     express (e.g. must acquire in a fixed order).
 *   - Deadlock AVOIDANCE (banker's algorithm): allow any acquisition
 *     order, but reject requests dynamically if they'd risk deadlock.
 *     Requires knowing max resource needs in advance -- rarely
 *     practical in general-purpose OSes (that's WHY real OSes mostly do
 *     prevention or detection+recovery instead), but it's the standard
 *     textbook algorithm interviewers expect you to be able to trace by
 *     hand and implement.
 *   - Deadlock DETECTION (timeout / wait-for graph, previous file):
 *     let deadlock happen, then notice and recover (kill/rollback a
 *     process). Cheapest to implement, most wasteful when it triggers.
 *
 * This implementation runs the textbook example: 5 processes, 3
 * resource types, and checks a request for safety before granting it.
 */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#define NUM_PROCESSES 5
#define NUM_RESOURCES 3

static int available[NUM_RESOURCES]              = {3, 3, 2};
static int maximum[NUM_PROCESSES][NUM_RESOURCES]  = {
    {7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}
};
static int allocation[NUM_PROCESSES][NUM_RESOURCES] = {
    {0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}
};
static int need[NUM_PROCESSES][NUM_RESOURCES]; /* maximum - allocation, computed below */

static void compute_need(void) {
    for (int p = 0; p < NUM_PROCESSES; p++)
        for (int r = 0; r < NUM_RESOURCES; r++)
            need[p][r] = maximum[p][r] - allocation[p][r];
}

/* Returns true and fills safe_sequence[] if the current state is safe. */
static bool is_safe_state(int safe_sequence[NUM_PROCESSES]) {
    int work[NUM_RESOURCES];
    bool finish[NUM_PROCESSES] = {false};
    memcpy(work, available, sizeof(work));

    int count = 0;
    while (count < NUM_PROCESSES) {
        bool progressed = false;
        for (int p = 0; p < NUM_PROCESSES; p++) {
            if (finish[p]) continue;
            bool can_finish = true;
            for (int r = 0; r < NUM_RESOURCES; r++) {
                if (need[p][r] > work[r]) { can_finish = false; break; }
            }
            if (can_finish) {
                for (int r = 0; r < NUM_RESOURCES; r++) work[r] += allocation[p][r];
                finish[p] = true;
                safe_sequence[count++] = p;
                progressed = true;
            }
        }
        if (!progressed) return false;   /* no process could finish -> unsafe (potential deadlock) */
    }
    return true;
}

/* Attempts to grant a resource request; rolls back if it would be unsafe. */
static bool request_resources(int p, int request[NUM_RESOURCES]) {
    for (int r = 0; r < NUM_RESOURCES; r++) {
        if (request[r] > need[p][r]) {
            printf("Process %d: request exceeds declared maximum need -- rejected.\n", p);
            return false;
        }
        if (request[r] > available[r]) {
            printf("Process %d: not enough available resources right now -- must wait.\n", p);
            return false;
        }
    }

    /* tentatively grant */
    for (int r = 0; r < NUM_RESOURCES; r++) {
        available[r]      -= request[r];
        allocation[p][r]  += request[r];
        need[p][r]        -= request[r];
    }

    int seq[NUM_PROCESSES];
    if (is_safe_state(seq)) {
        printf("Process %d: request GRANTED. Safe sequence: ", p);
        for (int i = 0; i < NUM_PROCESSES; i++) printf("P%d%s", seq[i], i < NUM_PROCESSES - 1 ? " -> " : "\n");
        return true;
    } else {
        /* rollback -- granting this request would risk deadlock */
        for (int r = 0; r < NUM_RESOURCES; r++) {
            available[r]      += request[r];
            allocation[p][r]  -= request[r];
            need[p][r]        += request[r];
        }
        printf("Process %d: request DENIED -- granting it would lead to an UNSAFE state (deadlock risk).\n", p);
        return false;
    }
}

int main(void) {
    compute_need();

    int seq[NUM_PROCESSES];
    printf("Initial state safety check:\n");
    if (is_safe_state(seq)) {
        printf("  SAFE. Example safe sequence: ");
        for (int i = 0; i < NUM_PROCESSES; i++) printf("P%d%s", seq[i], i < NUM_PROCESSES - 1 ? " -> " : "\n");
    } else {
        printf("  UNSAFE (unexpected for this textbook example!)\n");
    }

    printf("\nP1 requests (1,0,2) -- classic textbook example, should be GRANTED:\n");
    int req1[NUM_RESOURCES] = {1, 0, 2};
    request_resources(1, req1);

    printf("\nP4 requests (3,3,0) -- exceeds available resources, should be DENIED (must wait):\n");
    int req4[NUM_RESOURCES] = {3, 3, 0};
    request_resources(4, req4);

    printf("\nP0 requests (0,2,0) -- would leave an unsafe state, should be DENIED:\n");
    int req0[NUM_RESOURCES] = {0, 2, 0};
    request_resources(0, req0);

    return 0;
}
