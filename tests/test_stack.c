#include <string.h>

#include "check.h"
#include "stack.h"

#define GAP_PX 8u
#define CARD_PX 80u

static Stack newStack(uint32_t cards) {
    return (Stack){.height_px = cards * (CARD_PX + GAP_PX) - GAP_PX, .gap_px = GAP_PX};
}

static StackState ask(Stack* stack, uint64_t pid, uint32_t id, uint64_t arrival_ms,
                      uint64_t now_ms) {
    const StackRequest request = {
        .owner_pid = pid, .id = id, .arrival_ms = arrival_ms, .remaining_ms = 2000};
    const StackCard* card = stackAsk(stack, &request, now_ms);
    return card != NULL ? card->state : StackState_Unused;
}

static void send(Stack* stack, uint64_t pid, uint32_t id) {
    stackSetReady(stackFind(stack, pid, id));
}

/* Shows every card that fits and returns how many. */
static uint32_t placeAll(Stack* stack, uint64_t now_ms) {
    uint32_t count = 0;
    StackCard* card;
    while ((card = stackNextReady(stack)) != NULL) {
        count += stackPlace(stack, card, CARD_PX, now_ms);
    }
    return count;
}

static void cardsStackInOrderOfArrival(void) {
    Stack stack = newStack(3);
    CHECK(ask(&stack, 2, 1, 110, 200) == StackState_Receiving);
    CHECK(ask(&stack, 1, 1, 100, 200) == StackState_Receiving);
    send(&stack, 2, 1);
    CHECK(stackNextReady(&stack) == NULL);  // The older one is still arriving.
    send(&stack, 1, 1);
    CHECK(placeAll(&stack, 300) == 2);
}

static void cardsEndOneByOne(void) {
    Stack stack = newStack(3);
    for (uint32_t id = 1; id <= 3; id++) {
        CHECK(ask(&stack, 1, id, id, 100) == StackState_Receiving);
        send(&stack, 1, id);
        CHECK(placeAll(&stack, 100 * id) == 1);
    }
    StackCard ended;
    CHECK(!stackRemoveEnded(&stack, 2099, &ended));
    CHECK(stackRemoveEnded(&stack, 2100, &ended));
    CHECK(ended.height_px == CARD_PX);
    CHECK(ended.id == 1 && ended.state == StackState_Shown);
    CHECK(!stackRemoveEnded(&stack, 2100, &ended));
    CHECK(ask(&stack, 1, 1, 1, 2200) == StackState_Done);
}

static void laterCardsWaitForRoom(void) {
    Stack stack = newStack(2);
    for (uint32_t id = 1; id <= 4; id++) {
        const StackState expected =
            id <= STACK_PENDING_LIMIT ? StackState_Receiving : StackState_Waiting;
        CHECK(ask(&stack, 1, id, id, 100) == expected);
    }
    send(&stack, 1, 1);
    send(&stack, 1, 2);
    CHECK(placeAll(&stack, 100) == 2);
    CHECK(ask(&stack, 1, 4, 4, 200) == StackState_Waiting);  // 3 comes first.
    CHECK(ask(&stack, 1, 3, 3, 200) == StackState_Receiving);
    CHECK(ask(&stack, 1, 4, 4, 200) == StackState_Receiving);
    send(&stack, 1, 3);
    send(&stack, 1, 4);
    CHECK(placeAll(&stack, 200) == 0);
    CHECK(stackNextReady(&stack) == NULL);  // It is known not to fit.
    StackCard ended;
    CHECK(stackRemoveEnded(&stack, 2100, &ended) && stackRemoveEnded(&stack, 2100, &ended));
    CHECK(placeAll(&stack, 2100) == 2);
}

static StackCard* askAt(Stack* stack, uint32_t id, uint32_t position, uint32_t revision,
                        uint64_t now_ms) {
    const StackRequest request = {.owner_pid = 1,
                                  .id = id,
                                  .revision = revision,
                                  .position = position,
                                  .arrival_ms = id,
                                  .remaining_ms = 2000};
    return stackAsk(stack, &request, now_ms);
}

/* A full position, or a card that is still arriving, holds back no other column. */
static void positionsAreIndependent(void) {
    Stack stack = newStack(1);
    for (uint32_t id = 1; id <= 3; id++) {
        (void)askAt(&stack, id, 0, 0, 100);
        send(&stack, 1, id);
        (void)placeAll(&stack, 100);
    }
    CHECK(askAt(&stack, 4, 1, 0, 100)->state == StackState_Receiving);
    CHECK(askAt(&stack, 5, 2, 0, 100)->state == StackState_Receiving);
    send(&stack, 1, 5);
    CHECK(placeAll(&stack, 100) == 1);
    CHECK(stackFind(&stack, 1, 5)->state == StackState_Shown);
    CHECK(askAt(&stack, 6, 99, 0, 100)->position < STACK_POSITION_COUNT);
}

static void oneColumnSharesItsHeight(void) {
    Stack stack = newStack(2);
    static const uint32_t positions[] = {0, 3, 3, 0};
    for (uint32_t i = 0; i < 4; i++) {
        CHECK(askAt(&stack, i + 1, positions[i], 0, 100)->state == StackState_Receiving);
        send(&stack, 1, i + 1);
    }
    CHECK(placeAll(&stack, 100) == 2);
    CHECK(stackFind(&stack, 1, 1)->state == StackState_Shown);
    CHECK(stackFind(&stack, 1, 2)->state == StackState_Shown);
    CHECK(stackFind(&stack, 1, 3)->state == StackState_Ready);
    CHECK(stackFind(&stack, 1, 4)->state == StackState_Ready);
}

static void updatesReplaceTheContent(void) {
    Stack stack = newStack(2);
    StackCard* card = askAt(&stack, 1, 0, 0, 100);
    send(&stack, 1, 1);
    // Before it is shown.
    CHECK(askAt(&stack, 1, 0, 1, 100)->state == StackState_Receiving);
    CHECK(stackNextReady(&stack) == NULL);
    send(&stack, 1, 1);
    CHECK(placeAll(&stack, 200) == 1);
    CHECK(!stackNeedsContent(askAt(&stack, 1, 0, 1, 300)) && card->end_ms == 2200);
    // On the screen: it stays there and its time starts again.
    CHECK(stackNeedsContent(askAt(&stack, 1, 0, 2, 1000)));
    CHECK(card->state == StackState_Shown && card->end_ms == 3000);
    CHECK(stackNextReady(&stack) == NULL);
    send(&stack, 1, 1);
    CHECK(stackNextReady(&stack) == card && stackResize(&stack, card, CARD_PX + 10));
    CHECK(card->height_px == CARD_PX + 10 && stackNextReady(&stack) == NULL);
    // Too late: its time is over, even if it is still there.
    CHECK(!stackNeedsContent(askAt(&stack, 1, 0, 3, 3000)));
    StackCard ended;
    CHECK(stackRemoveEnded(&stack, 3000, &ended));
    CHECK(askAt(&stack, 1, 0, 4, 3000)->state == StackState_Done);
}

static void updateWaitsForRoom(void) {
    Stack stack = newStack(2);
    for (uint32_t id = 1; id <= 2; id++) {
        (void)askAt(&stack, id, 0, 0, 100);
        send(&stack, 1, id);
        CHECK(placeAll(&stack, 100 * id) == 1);
    }
    StackCard* card = askAt(&stack, 2, 0, 1, 300);
    send(&stack, 1, 2);
    CHECK(!stackResize(&stack, card, CARD_PX + 1) && stackNextReady(&stack) == NULL);
    StackCard ended;
    CHECK(stackRemoveEnded(&stack, 2100, &ended) && ended.id == 1);
    CHECK(stackNextReady(&stack) == card && stackResize(&stack, card, CARD_PX + 1));
}

static void silentOwnerDoesNotBlock(void) {
    Stack stack = newStack(2);
    CHECK(ask(&stack, 1, 1, 1, 100) == StackState_Receiving);  // Then its owner dies.
    CHECK(ask(&stack, 2, 1, 2, 100) == StackState_Receiving);
    send(&stack, 2, 1);
    CHECK(placeAll(&stack, 200) == 0);
    CHECK(ask(&stack, 2, 1, 2, 101 + STACK_LEASE_MS) == StackState_Ready);
    CHECK(placeAll(&stack, 101 + STACK_LEASE_MS) == 1);
}

static void shownCardOutlivesItsOwner(void) {
    Stack stack = newStack(2);
    const StackRequest request = {
        .owner_pid = 1, .id = 1, .arrival_ms = 1, .remaining_ms = 10000};
    CHECK(stackAsk(&stack, &request, 100) != NULL);
    send(&stack, 1, 1);
    CHECK(placeAll(&stack, 100) == 1);
    CHECK(ask(&stack, 2, 1, 2, 9000) == StackState_Receiving);
    CHECK(stackFind(&stack, 1, 1)->state == StackState_Shown);
}

static void cancelKeepsShownCards(void) {
    Stack stack = newStack(2);
    CHECK(ask(&stack, 1, 1, 1, 100) == StackState_Receiving);
    CHECK(ask(&stack, 1, 2, 2, 100) == StackState_Receiving);
    send(&stack, 1, 1);
    CHECK(placeAll(&stack, 100) == 1);
    stackCancel(&stack, 1, 1);
    stackCancel(&stack, 1, 2);
    stackCancel(&stack, 1, 3);
    CHECK(stackFind(&stack, 1, 1)->state == StackState_Shown);
    CHECK(stackFind(&stack, 1, 2) == NULL);
}

static void fullStackRefusesNewCards(void) {
    Stack stack = newStack(2);
    for (uint32_t id = 1; id <= STACK_CAPACITY; id++) {
        CHECK(ask(&stack, 1, id, id, 100) != StackState_Unused);
    }
    CHECK(ask(&stack, 1, 1000, 1000, 100) == StackState_Unused);
    CHECK(ask(&stack, 1, 1, 1, 100) == StackState_Receiving);
}

/* Cards of random heights, positions and updates must neither fill more than the screen
 * nor get stuck. */
static void randomRunsKeepTheStackTidy(void) {
    enum { OWNERS = 5, IDS = 4, STEP_MS = 100 };
    typedef struct {
        uint32_t id;
        uint32_t revision;
        uint32_t position;
        uint64_t arrival_ms;
    } Sent;
    for (unsigned seed = 0; seed < 300; seed++) {
        srand(seed);
        Stack stack = {.height_px = 688, .gap_px = GAP_PX};
        Sent sent[OWNERS][IDS] = {{{0}}};
        uint32_t next_id = 1;
        for (uint64_t now = 1000; now < 120000; now += STEP_MS) {
            const bool stopping = now > 60000;
            for (uint32_t i = 0; i < OWNERS * IDS; i++) {
                const uint64_t owner_pid = i / IDS + 1;
                Sent* message = &sent[i / IDS][i % IDS];
                if (message->id == 0 && !stopping && rand() % 40 == 0) {
                    *message = (Sent){next_id++, 0, (uint32_t)rand() % (seed % 6 + 1), now};
                }
                if (message->id == 0) {
                    continue;
                }
                if (rand() % 300 == 0) {  // The owner dies: it asks no more.
                    message->id = 0;
                    continue;
                }
                message->revision += !stopping && rand() % 20 == 0;
                const StackRequest request = {owner_pid,           message->id,
                                              message->revision,   message->position,
                                              message->arrival_ms, 2000};
                const StackCard* card = stackAsk(&stack, &request, now);
                CHECK(card != NULL);
                if (stackNeedsContent(card) && rand() % 3 != 0) {
                    send(&stack, owner_pid, message->id);
                } else if (card->state == StackState_Done) {
                    message->id = 0;
                }
            }
            stackForgetSilentOwners(&stack, now);  // As leaderUpdate does.
            StackCard ended;
            while (stackRemoveEnded(&stack, now, &ended)) {
            }
            StackCard* card;
            while ((card = stackNextReady(&stack)) != NULL) {
                const uint32_t height_px = 56 + (uint32_t)(rand() % 129);
                if (card->state == StackState_Shown) {
                    (void)stackResize(&stack, card, height_px);
                } else {
                    (void)stackPlace(&stack, card, height_px, now);
                }
            }
            for (uint32_t column = 0; column < STACK_COLUMN_COUNT; column++) {
                uint32_t used_px = 0;
                for (uint32_t i = 0; i < STACK_CAPACITY; i++) {
                    const StackCard* shown = &stack.cards[i];
                    if (shown->state == StackState_Shown &&
                        shown->position % STACK_COLUMN_COUNT == column) {
                        used_px += (used_px != 0 ? GAP_PX : 0) + shown->height_px;
                    }
                }
                CHECK(used_px <= stack.height_px);
            }
        }
        CHECK(!stackIsActive(&stack));
        for (uint32_t i = 0; i < OWNERS * IDS; i++) {
            CHECK(sent[i / IDS][i % IDS].id == 0);
        }
    }
}

int main(void) {
    cardsStackInOrderOfArrival();
    cardsEndOneByOne();
    positionsAreIndependent();
    oneColumnSharesItsHeight();
    updatesReplaceTheContent();
    updateWaitsForRoom();
    laterCardsWaitForRoom();
    silentOwnerDoesNotBlock();
    shownCardOutlivesItsOwner();
    cancelKeepsShownCards();
    fullStackRefusesNewCards();
    randomRunsKeepTheStackTidy();
    puts("stack ok");
    return 0;
}
