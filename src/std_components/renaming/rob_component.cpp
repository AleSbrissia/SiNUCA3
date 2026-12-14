//
// Copyright (C) 2026  HiPES - Universidade Federal do Paraná
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//

/**
 * @file rob_component.cpp
 * @brief Implementation of the Reorder Buffer component.
 */

#include "rob_component.hpp"

#include <cstring>

#include "utils/logger.hpp"

RobComponent::RobComponent()
    : rob(),
      robSize(0),
      commitWidth(1),
      cycles(0),
      fullCycles(0),
      occupationSum(0),
      insertedInstructions(0),
      committedInstructions(0),
      flushedInstructions(0),
      flushes(0) {}

int RobComponent::Configure(Config config) {
    long configuredRobSize = defaultBufferSize;
    long configuredCommitWidth = 1;

    if (config.Integer("robSize", &configuredRobSize, false)) return 1;
    if (configuredRobSize <= 0) return config.Error("robSize", "must be > 0");

    if (config.Integer("commitWidth", &configuredCommitWidth, false)) return 1;
    if (configuredCommitWidth <= 0)
        return config.Error("commitWidth", "must be > 0");

    this->robSize = (unsigned int)configuredRobSize;
    this->commitWidth = (unsigned int)configuredCommitWidth;

    if (this->rob.Allocate((int)this->robSize)) return 1;

    this->packets.Allocate(0, sizeof(PendingInsert));
    this->insertConnections.assign(this->robSize, -1);

    return 0;
}

void RobComponent::CommitInstructions() {
    for (unsigned int i = 0; i < this->commitWidth; ++i) {
        InstructionPacket instruction;
        unsigned int newprd, oldprd, spr1, spr2;
        bool isFloat, dispatched, executed;

        int idx = this->rob.GetRobFirstInstruction(&instruction, &newprd,
                                                   &oldprd, &spr1, &spr2,
                                                   &isFloat, &dispatched,
                                                   &executed);
        if (idx < 0 || !executed) return;

        RobPacket response;
        memset(&response, 0, sizeof(response));
        response.type = RobResponseCommit;
        response.data.responseCommit.RobIdx = (unsigned int)idx;
        response.data.responseCommit.newprd = newprd;
        response.data.responseCommit.oldprd = oldprd;
        response.data.responseCommit.isFloat = isFloat;

        /* Without space for the response, tries again in the next cycle. */
        if (this->SendResponseToConnection(this->insertConnections[idx],
                                           &response))
            return;

        this->rob.Commit();
        ++this->committedInstructions;
    }
}

void RobComponent::PacketHandler() {
    long numberOfConnections = this->GetNumberOfConnections();
    PendingInsert pending;

    for (long i = 0; i < numberOfConnections; ++i) {
        while (this->ReceiveRequestFromConnection(i, &pending.packet) == 0) {
            switch (pending.packet.type) {
                case RobRequestInsert:
                    pending.connectionID = i;
                    this->packets.Enqueue(&pending);
                    break;

                case RobResponseSetExecuted:
                    this->rob.SetExecuted(
                        pending.packet.data.responseSetExecuted.RobIdx);
                    break;

                case RobRequestFlush:
                    this->Flush();
                    break;

                default:
                    SINUCA3_WARNING_PRINTF(
                        "Connection %ld sent an invalid message to RoB.\n", i);
            }
        }
    }
}

void RobComponent::InsertPending() {
    PendingInsert pending;

    while (!this->rob.IsFull() &&
           this->packets.GetFirstElement(&pending) == 0) {
        unsigned int idx = this->rob.GetNextIndex();

        RobPacket response;
        memset(&response, 0, sizeof(response));
        response.type = RobResponseInsert;
        response.data.responseInsert.RobIdx = idx;

        /* Without space for the response, tries again in the next cycle. */
        if (this->SendResponseToConnection(pending.connectionID, &response))
            return;

        this->rob.Insert(pending.packet);
        this->insertConnections[idx] = pending.connectionID;
        this->packets.Pop();
        ++this->insertedInstructions;
    }
}

void RobComponent::Flush() {
    this->flushedInstructions += this->rob.GetOccupation();
    ++this->flushes;

    this->rob.Flush();
    this->packets.Flush();
}

void RobComponent::Clock() {
    this->CommitInstructions();
    this->PacketHandler();
    this->InsertPending();

    ++this->cycles;
    this->occupationSum += this->rob.GetOccupation();
    if (this->rob.IsFull()) ++this->fullCycles;
}

void RobComponent::PrintStatistics() {
    double averageOccupation = 0;
    if (this->cycles > 0)
        averageOccupation = (double)this->occupationSum / this->cycles;

    SINUCA3_LOG_PRINTF("=== REORDER BUFFER STATISTICS ===\n");
    SINUCA3_LOG_PRINTF("Inserted instructions: %lu\n",
                       this->insertedInstructions);
    SINUCA3_LOG_PRINTF("Committed instructions: %lu\n",
                       this->committedInstructions);
    SINUCA3_LOG_PRINTF("Flushed instructions: %lu (%lu flushes)\n",
                       this->flushedInstructions, this->flushes);
    SINUCA3_LOG_PRINTF("Instructions still in the RoB: %u\n",
                       this->rob.GetOccupation());
    SINUCA3_LOG_PRINTF("Average occupation: %.2f of %u\n", averageOccupation,
                       this->robSize);
    SINUCA3_LOG_PRINTF("Cycles with the RoB full: %lu of %lu\n",
                       this->fullCycles, this->cycles);
}

RobComponent::~RobComponent() {}

#ifndef NDEBUG

#define ROB_CHECK(cond)                                            \
    if (!(cond)) {                                                 \
        SINUCA3_ERROR_PRINTF("TestRob:%d: %s\n", __LINE__, #cond); \
        return 1;                                                  \
    }

/** @brief Runs a cycle: delivers requests, clocks, delivers responses. */
static void RobTestCycle(RobComponent* rob) {
    rob->PosClock();
    rob->Clock();
    rob->PosClock();
}

static int RobTestInsert(RobComponent* rob, int id, unsigned int newprd) {
    RobPacket packet;
    memset(&packet, 0, sizeof(packet));
    packet.type = RobRequestInsert;
    packet.data.requestInsert.newprd = newprd;
    packet.data.requestInsert.oldprd = newprd + 1000;
    return rob->SendRequest(id, &packet);
}

static int RobTestSetExecuted(RobComponent* rob, int id, unsigned int idx) {
    RobPacket packet;
    memset(&packet, 0, sizeof(packet));
    packet.type = RobResponseSetExecuted;
    packet.data.responseSetExecuted.RobIdx = idx;
    return rob->SendRequest(id, &packet);
}

/** @brief Returns the index of the next insert response, -1 if none. */
static int RobTestInserted(RobComponent* rob, int id) {
    RobPacket packet;
    if (rob->ReceiveResponse(id, &packet)) return -1;
    if (packet.type != RobResponseInsert) return -2;
    return packet.data.responseInsert.RobIdx;
}

/** @brief Returns the newprd of the next commit response, -1 if none. */
static int RobTestCommitted(RobComponent* rob, int id) {
    RobPacket packet;
    if (rob->ReceiveResponse(id, &packet)) return -1;
    if (packet.type != RobResponseCommit) return -2;
    if (packet.data.responseCommit.oldprd !=
        packet.data.responseCommit.newprd + 1000)
        return -3;
    return packet.data.responseCommit.newprd;
}

/** @brief Responses, waiting when full and commit in order. */
static int TestRobProtocol() {
    RobComponent rob;
    yaml::Parser parser;
    Map<Linkable*> aliases;
    ROB_CHECK(rob.Configure(CreateFakeConfig(&parser, "robSize: 2\n",
                                             &aliases)) == 0);
    int renaming = rob.Connect(4);
    int execution = rob.Connect(4);

    /* The third instruction does not fit: it waits without a response. */
    for (int i = 0; i < 3; ++i)
        ROB_CHECK(RobTestInsert(&rob, renaming, 100 + i) == 0);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 2);
    ROB_CHECK(RobTestInserted(&rob, renaming) == 0);
    ROB_CHECK(RobTestInserted(&rob, renaming) == 1);
    ROB_CHECK(RobTestInserted(&rob, renaming) == -1);

    /* 1 finishes before 0: nothing can leave. */
    RobTestSetExecuted(&rob, execution, 1);
    RobTestCycle(&rob);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 2);
    ROB_CHECK(RobTestCommitted(&rob, renaming) == -1);

    /* 0 finishes: commits in the next cycle, opening space for 102. */
    RobTestSetExecuted(&rob, execution, 0);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, renaming) == -1);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, renaming) == 100);
    ROB_CHECK(RobTestInserted(&rob, renaming) == 0);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, renaming) == 101);

    /* 102 reused entry 0, but must not be seen as executed. */
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 1);
    RobTestSetExecuted(&rob, execution, 0);
    RobTestCycle(&rob);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, renaming) == 102);
    ROB_CHECK(rob.GetOccupation() == 0);

    /* Only who inserted is notified. */
    ROB_CHECK(RobTestCommitted(&rob, execution) == -1);
    return 0;
}

/** @brief More than one commit per cycle. */
static int TestRobCommitWidth() {
    RobComponent rob;
    yaml::Parser parser;
    Map<Linkable*> aliases;
    ROB_CHECK(rob.Configure(CreateFakeConfig(&parser,
                                             "robSize: 4\n"
                                             "commitWidth: 2\n",
                                             &aliases)) == 0);
    int id = rob.Connect(8);

    for (int i = 0; i < 3; ++i) RobTestInsert(&rob, id, 100 + i);
    RobTestCycle(&rob);
    for (int i = 0; i < 3; ++i) {
        ROB_CHECK(RobTestInserted(&rob, id) == i);
        RobTestSetExecuted(&rob, id, i);
    }
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 3);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 1);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 0);
    for (int i = 0; i < 3; ++i)
        ROB_CHECK(RobTestCommitted(&rob, id) == 100 + i);
    return 0;
}

/** @brief A flush discards entries and waiting requests. */
static int TestRobFlush() {
    RobComponent rob;
    yaml::Parser parser;
    Map<Linkable*> aliases;
    ROB_CHECK(rob.Configure(CreateFakeConfig(&parser, "robSize: 2\n",
                                             &aliases)) == 0);
    int id = rob.Connect(4);

    for (int i = 0; i < 3; ++i) RobTestInsert(&rob, id, 100 + i);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestInserted(&rob, id) == 0);
    ROB_CHECK(RobTestInserted(&rob, id) == 1);

    RobPacket flush;
    memset(&flush, 0, sizeof(flush));
    flush.type = RobRequestFlush;
    RobTestSetExecuted(&rob, id, 0);
    rob.SendRequest(id, &flush);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 0);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, id) == -1);

    /* Keeps working after the flush. */
    RobTestInsert(&rob, id, 200);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestInserted(&rob, id) == 0);
    RobTestSetExecuted(&rob, id, 0);
    RobTestCycle(&rob);
    RobTestCycle(&rob);
    ROB_CHECK(RobTestCommitted(&rob, id) == 200);
    return 0;
}

/** @brief With the response buffer full the RoB stalls. */
static int TestRobSlowReader() {
    RobComponent rob;
    yaml::Parser parser;
    Map<Linkable*> aliases;
    ROB_CHECK(rob.Configure(CreateFakeConfig(&parser, "robSize: 4\n",
                                             &aliases)) == 0);
    int id = rob.Connect(1);

    RobTestInsert(&rob, id, 100);
    RobTestCycle(&rob);
    RobTestInsert(&rob, id, 101);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 1);
    ROB_CHECK(RobTestInserted(&rob, id) == 0);
    RobTestCycle(&rob);
    ROB_CHECK(rob.GetOccupation() == 2);
    ROB_CHECK(RobTestInserted(&rob, id) == 1);
    return 0;
}

int TestRob() {
    if (TestRobProtocol()) return 1;
    if (TestRobCommitWidth()) return 1;
    if (TestRobFlush()) return 1;
    if (TestRobSlowReader()) return 1;
    return 0;
}

#endif  // NDEBUG
