/*==============================================================================
 *  Closed embedded models as RP2040 firmware (FreeRTOS + EDG-PN version 2).
 *  The nets are those of sims/explorer/nets.h.
 *
 *  MODEL_jobshop / MODEL_jobshop_rev  job shop, m2 offered first to job 1 / 2
 *  MODEL_levelcrossing                level crossing (marked graph)
 *  MODEL_parking                      parking scenario (IOPT-inspired)
 *  MODEL_sensorchoice                 choice steered by condition places;
 *                                     sensor A never reports
 *  EDG_PN_V1                          build without release inputs, i.e. with
 *                                     the version-1 offer rule (stall demo)
 *
 *  Nothing is scripted from outside: the nets are closed, the firmware starts
 *  them and the emulator only observes the UART trace and the LED levels.
 *  Every model calls configure() before the tasks are created; it prints how
 *  many transitions have two or more shared inputs (they keep every offer).
 *============================================================================*/
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"
#include "pico/stdlib.h"

#include "edg.h"
#include "edg_pn.h"

#define PRIO       (tskIDLE_PRIORITY + 1)
#define STACK      512

/* eight LEDs: GP16..GP22, GP26 */
static const unsigned LED_PIN[8] = { 16, 17, 18, 19, 20, 21, 22, 26 };

static void configure(edg_pn_place_t *P, size_t np, edg_pn_transition_t *T, size_t nt)
{
#ifdef EDG_PN_V1
    (void)P; (void)np; (void)T; (void)nt;
    printf("release inputs: none (version-1 offer rule)\n");
#else
    size_t outside = edg_pn_auto_release(P, np, T, nt);
    printf("release inputs: configured, %u transition(s) keep every offer\n", (unsigned)outside);
#endif
}

/*=============================================================================
 *  job shop (8 places, 6 transitions)
 *===========================================================================*/
#if defined(MODEL_jobshop) || defined(MODEL_jobshop_rev)
/* m2 offers in the explorer's order (j1_m1_m2 first) unless MODEL_jobshop_rev,
 * which reverses it (j2_m2 first). The two images differ only in this line. */
#if defined(MODEL_jobshop_rev)
#define M2_CONSUMERS { qt[3], qt[1] }
#else
#define M2_CONSUMERS { qt[1], qt[3] }
#endif

static edg_pn_place_t      P[8];
static edg_pn_transition_t T[6];
static edg_actuator_t      L[8];
static QueueHandle_t qp[8], qt[6], ql[8];

static const char *PN[8] = { "j1", "j1m1", "j1m2", "j2", "j2m1", "j2m2", "m1", "m2" };
static const int    M0[8] = {  1,     0,      0,     1,     0,      0,     1,    1  };

int main(void)
{
    edg_stdio_init("cmp job-shop");

    for (int i = 0; i < 8; i++) { qp[i] = edg_wire(8); ql[i] = edg_wire(8); }
    for (int i = 0; i < 6; i++) qt[i] = edg_wire(8);

    /* places: consumers are the output transitions, in rotation order */
    P[0] = (edg_pn_place_t){ .name = "j1",   .in = qp[0], .consumer = { qt[0] },             .n_consumers = 1 };
    P[1] = (edg_pn_place_t){ .name = "j1m1", .in = qp[1], .consumer = { qt[1] },             .n_consumers = 1 };
    P[2] = (edg_pn_place_t){ .name = "j1m2", .in = qp[2], .consumer = { qt[2] },             .n_consumers = 1 };
    P[3] = (edg_pn_place_t){ .name = "j2",   .in = qp[3], .consumer = { qt[3] },             .n_consumers = 1 };
    P[4] = (edg_pn_place_t){ .name = "j2m1", .in = qp[4], .consumer = { qt[5] },             .n_consumers = 1 };
    P[5] = (edg_pn_place_t){ .name = "j2m2", .in = qp[5], .consumer = { qt[4] },             .n_consumers = 1 };
    P[6] = (edg_pn_place_t){ .name = "m1",   .in = qp[6], .consumer = { qt[0], qt[4] },      .n_consumers = 2 };
    P[7] = (edg_pn_place_t){ .name = "m2",   .in = qp[7], .consumer = M2_CONSUMERS,         .n_consumers = 2 };
    for (int i = 0; i < 8; i++) { P[i].monitor[0] = ql[i]; P[i].n_monitors = 1; }

    /* transitions */
    T[0] = (edg_pn_transition_t){ .name = "j1_m1",    .in = qt[0], .pre = { qp[0], qp[6] }, .n_pre = 2, .post = { qp[1] }, .n_post = 1, .trace = true };
    T[1] = (edg_pn_transition_t){ .name = "j1_m1_m2", .in = qt[1], .pre = { qp[1], qp[7] }, .n_pre = 2, .post = { qp[2], qp[6] }, .n_post = 2, .trace = true };
    T[2] = (edg_pn_transition_t){ .name = "j1_end",   .in = qt[2], .pre = { qp[2] }, .n_pre = 1, .post = { qp[0], qp[7] }, .n_post = 2, .trace = true };
    T[3] = (edg_pn_transition_t){ .name = "j2_m2",    .in = qt[3], .pre = { qp[3], qp[7] }, .n_pre = 2, .post = { qp[5] }, .n_post = 1, .trace = true };
    T[4] = (edg_pn_transition_t){ .name = "j2_m2_m1", .in = qt[4], .pre = { qp[5], qp[6] }, .n_pre = 2, .post = { qp[4], qp[7] }, .n_post = 2, .trace = true };
    T[5] = (edg_pn_transition_t){ .name = "j2_end",   .in = qt[5], .pre = { qp[4] }, .n_pre = 1, .post = { qp[3], qp[6] }, .n_post = 2, .trace = true };

    for (int i = 0; i < 8; i++)
        L[i] = (edg_actuator_t){ .name = PN[i], .gpio = LED_PIN[i], .in = ql[i], .trace = false };

    for (int i = 0; i < 8; i++) edg_pn_mark(qp[i], (unsigned)M0[i]);
    configure(P, 8, T, 6);

    BaseType_t ok = pdPASS;
    for (int i = 0; i < 8; i++) {
        ok &= xTaskCreate(edg_pn_place_task,      PN[i], STACK, &P[i], PRIO, NULL);
        ok &= xTaskCreate(edg_actuator_task,      PN[i], STACK, &L[i], PRIO, NULL);
    }
    for (int i = 0; i < 6; i++) ok &= xTaskCreate(edg_pn_transition_task, T[i].name, STACK, &T[i], PRIO, NULL);
    configASSERT(ok == pdPASS);

    printf("tasks=%d heap_free=%u\n", 8+8+6, (unsigned)xPortGetFreeHeapSize());
    printf("starting scheduler...\n");
    vTaskStartScheduler();
    for (;;) { }
}

/*=============================================================================
 *  level-crossing controller (12 places, 7 transitions)
 *
 *  far/near/zone are the train, sense/passed the two sensors, evA/evB the
 *  events they deliver, okA/okB the free event slots, gUp/gDown the gate with
 *  its motor in mvDown/mvUp. `lowered` issues a one-shot permit `go` (the
 *  signal that clears once the gate is down) and `cross` consumes it, so a
 *  train is in the zone only while the gate is down. Gate travel and the
 *  crossing are timed (duration_ms), which only postpones the deposits.
 *===========================================================================*/
#elif defined(MODEL_levelcrossing)

static edg_pn_place_t      P[12];
static edg_pn_transition_t T[7];
static edg_actuator_t      L[6];
static QueueHandle_t qp[12], qt[7], ql[6];

static const char *PN[12] = { "far", "near", "zone", "evA", "evB", "okA", "okB",
                              "gUp", "gDown", "mvDown", "mvUp", "go" };
static const int    M0[12] = {  1,     0,      0,      0,     0,     1,     1,
                                1,     0,       0,        0,      0  };
/* the operator view: gate up, gate down, motor down, motor up, train near, zone */
static const int    LPLACE[6] = { 7, 8, 9, 10, 1, 2 };

int main(void)
{
    edg_stdio_init("cmp level crossing");

    for (int i = 0; i < 12; i++) qp[i] = edg_wire(8);
    for (int i = 0; i < 7; i++)  qt[i] = edg_wire(8);
    for (int i = 0; i < 6; i++)  ql[i] = edg_wire(8);

    P[0]  = (edg_pn_place_t){ .name = "far",    .in = qp[0],  .consumer = { qt[0] }, .n_consumers = 1 };
    P[1]  = (edg_pn_place_t){ .name = "near",   .in = qp[1],  .consumer = { qt[3] }, .n_consumers = 1 };
    P[2]  = (edg_pn_place_t){ .name = "zone",   .in = qp[2],  .consumer = { qt[4] }, .n_consumers = 1 };
    P[3]  = (edg_pn_place_t){ .name = "evA",    .in = qp[3],  .consumer = { qt[1] }, .n_consumers = 1 };
    P[4]  = (edg_pn_place_t){ .name = "evB",    .in = qp[4],  .consumer = { qt[5] }, .n_consumers = 1 };
    P[5]  = (edg_pn_place_t){ .name = "okA",    .in = qp[5],  .consumer = { qt[0] }, .n_consumers = 1 };
    P[6]  = (edg_pn_place_t){ .name = "okB",    .in = qp[6],  .consumer = { qt[4] }, .n_consumers = 1 };
    P[7]  = (edg_pn_place_t){ .name = "gUp",    .in = qp[7],  .consumer = { qt[1] }, .n_consumers = 1 };
    P[8]  = (edg_pn_place_t){ .name = "gDown",  .in = qp[8],  .consumer = { qt[5] }, .n_consumers = 1 };
    P[9]  = (edg_pn_place_t){ .name = "mvDown", .in = qp[9],  .consumer = { qt[2] }, .n_consumers = 1 };
    P[10] = (edg_pn_place_t){ .name = "mvUp",   .in = qp[10], .consumer = { qt[6] }, .n_consumers = 1 };
    P[11] = (edg_pn_place_t){ .name = "go",     .in = qp[11], .consumer = { qt[3] }, .n_consumers = 1 };

    T[0] = (edg_pn_transition_t){ .name = "sense",   .in = qt[0], .pre = { qp[0], qp[5] }, .n_pre = 2,
                                  .post = { qp[1], qp[3] }, .n_post = 2, .trace = true };
    T[1] = (edg_pn_transition_t){ .name = "lower",   .in = qt[1], .pre = { qp[3], qp[7] }, .n_pre = 2,
                                  .post = { qp[9], qp[5] }, .n_post = 2, .trace = true };
    T[2] = (edg_pn_transition_t){ .name = "lowered", .in = qt[2], .pre = { qp[9] }, .n_pre = 1,
                                  .post = { qp[8], qp[11] }, .n_post = 2, .duration_ms = 400, .trace = true };
    T[3] = (edg_pn_transition_t){ .name = "cross",   .in = qt[3], .pre = { qp[1], qp[11] }, .n_pre = 2,
                                  .post = { qp[2] }, .n_post = 1, .duration_ms = 800, .trace = true };
    T[4] = (edg_pn_transition_t){ .name = "passed",  .in = qt[4], .pre = { qp[2], qp[6] }, .n_pre = 2,
                                  .post = { qp[0], qp[4] }, .n_post = 2, .trace = true };
    T[5] = (edg_pn_transition_t){ .name = "raise",   .in = qt[5], .pre = { qp[4], qp[8] }, .n_pre = 2,
                                  .post = { qp[10], qp[6] }, .n_post = 2, .trace = true };
    T[6] = (edg_pn_transition_t){ .name = "raised",  .in = qt[6], .pre = { qp[10] }, .n_pre = 1,
                                  .post = { qp[7] }, .n_post = 1, .duration_ms = 400, .trace = true };

    for (int i = 0; i < 6; i++) {
        P[LPLACE[i]].monitor[0] = ql[i];
        P[LPLACE[i]].n_monitors = 1;
        L[i] = (edg_actuator_t){ .name = PN[LPLACE[i]], .gpio = LED_PIN[i], .in = ql[i], .trace = false };
    }
    for (int i = 0; i < 12; i++) edg_pn_mark(qp[i], (unsigned)M0[i]);
    configure(P, 12, T, 7);

    BaseType_t ok = pdPASS;
    for (int i = 0; i < 12; i++) ok &= xTaskCreate(edg_pn_place_task, PN[i], STACK, &P[i], PRIO, NULL);
    for (int i = 0; i < 7; i++)  ok &= xTaskCreate(edg_pn_transition_task, T[i].name, STACK, &T[i], PRIO, NULL);
    for (int i = 0; i < 6; i++)  ok &= xTaskCreate(edg_actuator_task, PN[LPLACE[i]], STACK, &L[i], PRIO, NULL);
    configASSERT(ok == pdPASS);

    printf("tasks=%d heap_free=%u\n", 12+7+6, (unsigned)xPortGetFreeHeapSize());
    printf("starting scheduler...\n");
    vTaskStartScheduler();
    for (;;) { }
}


/*=============================================================================
 *  car park inspired by the IOPT library model ATPN08_park3levels
 *  (32 places, 48 transitions, 16 inputs, 8 outputs). Kept, with the library's
 *  names: one entrance/exit pair, the capacity pool FreePlaces, two areas and
 *  the two one-lane ramps between them. Dropped: the second gate pair and third
 *  area, the two-sensor ramp detectors and the wrong-way alarms. Three cars
 *  circulate through `Out`; capacity 2. Barrier, ramp travel and payment are
 *  timed so that the cycle is visible.
 *===========================================================================*/
#elif defined(MODEL_parking)

#define NP 14
#define NT 12
static edg_pn_place_t      P[NP];
static edg_pn_transition_t T[NT];
static edg_actuator_t      L[6];
static QueueHandle_t qp[NP], qt[NT], ql[6];

static const char *PN[NP] = { "Out", "FreeIn1", "WaitingIn1", "EnteringIn1", "FreePlaces",
                              "InArea1", "InArea2", "InSlop12", "OnSlop12", "InSlop21",
                              "OnSlop21", "FreeOut1", "WaitingOut1", "EnteringOut1" };
static const int    M0[NP] = { 3, 1, 0, 0, 2, 0, 0, 1, 0, 1, 0, 1, 0, 0 };
/* operator view: space free, car at the entry, area 1, area 2, ramp up, ramp down */
static const int    LPLACE[6] = { 4, 2, 5, 6, 8, 10 };

int main(void)
{
    edg_stdio_init("cmp car park");

    for (int i = 0; i < NP; i++) qp[i] = edg_wire(8);
    for (int i = 0; i < NT; i++) qt[i] = edg_wire(8);
    for (int i = 0; i < 6; i++)  ql[i] = edg_wire(8);

    /* consumers in ascending transition order, as in the explorer */
    P[0]  = (edg_pn_place_t){ .name = PN[0],  .in = qp[0],  .consumer = { qt[0] },         .n_consumers = 1 };
    P[1]  = (edg_pn_place_t){ .name = PN[1],  .in = qp[1],  .consumer = { qt[0] },         .n_consumers = 1 };
    P[2]  = (edg_pn_place_t){ .name = PN[2],  .in = qp[2],  .consumer = { qt[1], qt[2] },  .n_consumers = 2 };
    P[3]  = (edg_pn_place_t){ .name = PN[3],  .in = qp[3],  .consumer = { qt[3] },         .n_consumers = 1 };
    P[4]  = (edg_pn_place_t){ .name = PN[4],  .in = qp[4],  .consumer = { qt[2] },         .n_consumers = 1 };
    P[5]  = (edg_pn_place_t){ .name = PN[5],  .in = qp[5],  .consumer = { qt[4], qt[10] }, .n_consumers = 2 };
    P[6]  = (edg_pn_place_t){ .name = PN[6],  .in = qp[6],  .consumer = { qt[6] },         .n_consumers = 1 };
    P[7]  = (edg_pn_place_t){ .name = PN[7],  .in = qp[7],  .consumer = { qt[4] },         .n_consumers = 1 };
    P[8]  = (edg_pn_place_t){ .name = PN[8],  .in = qp[8],  .consumer = { qt[5] },         .n_consumers = 1 };
    P[9]  = (edg_pn_place_t){ .name = PN[9],  .in = qp[9],  .consumer = { qt[6] },         .n_consumers = 1 };
    P[10] = (edg_pn_place_t){ .name = PN[10], .in = qp[10], .consumer = { qt[7] },         .n_consumers = 1 };
    P[11] = (edg_pn_place_t){ .name = PN[11], .in = qp[11], .consumer = { qt[8] },         .n_consumers = 1 };
    P[12] = (edg_pn_place_t){ .name = PN[12], .in = qp[12], .consumer = { qt[9], qt[10] }, .n_consumers = 2 };
    P[13] = (edg_pn_place_t){ .name = PN[13], .in = qp[13], .consumer = { qt[11] },        .n_consumers = 1 };

    T[0]  = (edg_pn_transition_t){ .name = "ArriveIn1",   .in = qt[0],  .pre = { qp[0], qp[1] },  .n_pre = 2, .post = { qp[2] },         .n_post = 1, .duration_ms = 200, .trace = true };
    T[1]  = (edg_pn_transition_t){ .name = "LeaveIn1",    .in = qt[1],  .pre = { qp[2] },         .n_pre = 1, .post = { qp[1], qp[0] },  .n_post = 2, .trace = true };
    T[2]  = (edg_pn_transition_t){ .name = "got_ticket1", .in = qt[2],  .pre = { qp[2], qp[4] },  .n_pre = 2, .post = { qp[3], qp[5] },  .n_post = 2, .duration_ms = 300, .trace = true };
    T[3]  = (edg_pn_transition_t){ .name = "EnteredIn1",  .in = qt[3],  .pre = { qp[3] },         .n_pre = 1, .post = { qp[1] },         .n_post = 1, .trace = true };
    T[4]  = (edg_pn_transition_t){ .name = "Enter12",     .in = qt[4],  .pre = { qp[5], qp[7] },  .n_pre = 2, .post = { qp[8] },         .n_post = 1, .trace = true };
    T[5]  = (edg_pn_transition_t){ .name = "Exit12",      .in = qt[5],  .pre = { qp[8] },         .n_pre = 1, .post = { qp[6], qp[7] },  .n_post = 2, .duration_ms = 600, .trace = true };
    T[6]  = (edg_pn_transition_t){ .name = "Enter21",     .in = qt[6],  .pre = { qp[6], qp[9] },  .n_pre = 2, .post = { qp[10] },        .n_post = 1, .trace = true };
    T[7]  = (edg_pn_transition_t){ .name = "Exit21",      .in = qt[7],  .pre = { qp[10] },        .n_pre = 1, .post = { qp[5], qp[9] },  .n_post = 2, .duration_ms = 600, .trace = true };
    T[8]  = (edg_pn_transition_t){ .name = "ArriveOut1",  .in = qt[8],  .pre = { qp[11] },        .n_pre = 1, .post = { qp[12] },        .n_post = 1, .duration_ms = 500, .trace = true };
    T[9]  = (edg_pn_transition_t){ .name = "LeaveOut1",   .in = qt[9],  .pre = { qp[12] },        .n_pre = 1, .post = { qp[11] },        .n_post = 1, .trace = true };
    T[10] = (edg_pn_transition_t){ .name = "paid1",       .in = qt[10], .pre = { qp[12], qp[5] }, .n_pre = 2, .post = { qp[13], qp[4] }, .n_post = 2, .duration_ms = 300, .trace = true };
    T[11] = (edg_pn_transition_t){ .name = "EnteredOut1", .in = qt[11], .pre = { qp[13] },        .n_pre = 1, .post = { qp[11], qp[0] }, .n_post = 2, .trace = true };

    for (int i = 0; i < 6; i++) {
        P[LPLACE[i]].monitor[0] = ql[i];
        P[LPLACE[i]].n_monitors = 1;
        L[i] = (edg_actuator_t){ .name = PN[LPLACE[i]], .gpio = LED_PIN[i], .in = ql[i], .trace = false };
    }
    for (int i = 0; i < NP; i++) edg_pn_mark(qp[i], (unsigned)M0[i]);
    configure(P, NP, T, NT);

    BaseType_t ok = pdPASS;
    for (int i = 0; i < NP; i++) ok &= xTaskCreate(edg_pn_place_task, PN[i], STACK, &P[i], PRIO, NULL);
    for (int i = 0; i < NT; i++) ok &= xTaskCreate(edg_pn_transition_task, T[i].name, STACK, &T[i], PRIO, NULL);
    for (int i = 0; i < 6; i++)  ok &= xTaskCreate(edg_actuator_task, PN[LPLACE[i]], STACK, &L[i], PRIO, NULL);
    configASSERT(ok == pdPASS);

    printf("tasks=%d heap_free=%u\n", NP + NT + 6, (unsigned)xPortGetFreeHeapSize());
    printf("starting scheduler...\n");
    vTaskStartScheduler();
    for (;;) { }
}

/*=============================================================================
 *  sensor choice (7 places, 6 transitions): a part goes to lane A only with
 *  okA and to lane B only with okB. Sensor A never reports (idleA is empty),
 *  and the part place offers to toA first. With the version-1 rule the part
 *  is reserved for toA and the cell stops after senseB; with release inputs
 *  toA gives the part back and toB takes it.
 *===========================================================================*/
#elif defined(MODEL_sensorchoice)

#define NP 7
#define NT 6
static edg_pn_place_t      P[NP];
static edg_pn_transition_t T[NT];
static edg_actuator_t      L[NP];
static QueueHandle_t qp[NP], qt[NT], ql[NP];

static const char *PN[NP] = { "part", "idleA", "idleB", "okA", "okB", "doneA", "doneB" };
static const int    M0[NP] = {  1,      0,       1,       0,     0,     0,       0      };

int main(void)
{
    edg_stdio_init("cmp sensor choice");

    for (int i = 0; i < NP; i++) { qp[i] = edg_wire(8); ql[i] = edg_wire(8); }
    for (int i = 0; i < NT; i++) qt[i] = edg_wire(8);

    P[0] = (edg_pn_place_t){ .name = "part",  .in = qp[0], .consumer = { qt[2], qt[3] }, .n_consumers = 2 };
    P[1] = (edg_pn_place_t){ .name = "idleA", .in = qp[1], .consumer = { qt[0] },        .n_consumers = 1 };
    P[2] = (edg_pn_place_t){ .name = "idleB", .in = qp[2], .consumer = { qt[1] },        .n_consumers = 1 };
    P[3] = (edg_pn_place_t){ .name = "okA",   .in = qp[3], .consumer = { qt[2] },        .n_consumers = 1 };
    P[4] = (edg_pn_place_t){ .name = "okB",   .in = qp[4], .consumer = { qt[3] },        .n_consumers = 1 };
    P[5] = (edg_pn_place_t){ .name = "doneA", .in = qp[5], .consumer = { qt[4] },        .n_consumers = 1 };
    P[6] = (edg_pn_place_t){ .name = "doneB", .in = qp[6], .consumer = { qt[5] },        .n_consumers = 1 };
    for (int i = 0; i < NP; i++) { P[i].monitor[0] = ql[i]; P[i].n_monitors = 1; }

    T[0] = (edg_pn_transition_t){ .name = "senseA", .in = qt[0], .pre = { qp[1] },        .n_pre = 1, .post = { qp[3] },        .n_post = 1, .duration_ms = 200, .trace = true };
    T[1] = (edg_pn_transition_t){ .name = "senseB", .in = qt[1], .pre = { qp[2] },        .n_pre = 1, .post = { qp[4] },        .n_post = 1, .duration_ms = 200, .trace = true };
    T[2] = (edg_pn_transition_t){ .name = "toA",    .in = qt[2], .pre = { qp[0], qp[3] }, .n_pre = 2, .post = { qp[5] },        .n_post = 1, .trace = true };
    T[3] = (edg_pn_transition_t){ .name = "toB",    .in = qt[3], .pre = { qp[0], qp[4] }, .n_pre = 2, .post = { qp[6] },        .n_post = 1, .trace = true };
    T[4] = (edg_pn_transition_t){ .name = "retA",   .in = qt[4], .pre = { qp[5] },        .n_pre = 1, .post = { qp[0], qp[1] }, .n_post = 2, .duration_ms = 300, .trace = true };
    T[5] = (edg_pn_transition_t){ .name = "retB",   .in = qt[5], .pre = { qp[6] },        .n_pre = 1, .post = { qp[0], qp[2] }, .n_post = 2, .duration_ms = 300, .trace = true };

    for (int i = 0; i < NP; i++)
        L[i] = (edg_actuator_t){ .name = PN[i], .gpio = LED_PIN[i], .in = ql[i], .trace = false };

    for (int i = 0; i < NP; i++) edg_pn_mark(qp[i], (unsigned)M0[i]);
    configure(P, NP, T, NT);

    BaseType_t ok = pdPASS;
    for (int i = 0; i < NP; i++) {
        ok &= xTaskCreate(edg_pn_place_task, PN[i], STACK, &P[i], PRIO, NULL);
        ok &= xTaskCreate(edg_actuator_task, PN[i], STACK, &L[i], PRIO, NULL);
    }
    for (int i = 0; i < NT; i++) ok &= xTaskCreate(edg_pn_transition_task, T[i].name, STACK, &T[i], PRIO, NULL);
    configASSERT(ok == pdPASS);

    printf("tasks=%d heap_free=%u\n", NP + NP + NT, (unsigned)xPortGetFreeHeapSize());
    printf("starting scheduler...\n");
    vTaskStartScheduler();
    for (;;) { }
}

#else
#error "define a model"
#endif
