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
 * @file scheduler.hpp
 * @brief Basic scheduler interface for renamed instructions.
 */

#ifndef SINUCA3_STD_COMPONENTS_SCHEDULER_SCHEDULER_HPP_
#define SINUCA3_STD_COMPONENTS_SCHEDULER_SCHEDULER_HPP_

#include "std_components/renaming/renaming.hpp"
#include "std_components/scheduler/issue_queue.hpp"

#include <vector>

const unsigned int DEFAULT_ISSUE_QUEUE_SIZE = 32;
const unsigned int DEFAULT_EXECUTION_LATENCY = 1;
const unsigned int DEFAULT_ISSUE_WIDTH = 1;

enum SchedulerPacketType { RENAME, SCHEDULER, STALL };

struct SchedulerPacket {
    union {
        InstructionPacket instruction;
        unsigned int robIndex;
        unsigned int destination;
        unsigned int source1;
        unsigned int source2;
        bool source1Ready;
        bool source2Ready;
    } data;
    SchedulerPacketType type;
};

struct SchedulerExecution {
    SchedulerPacket packet;
    unsigned int remainingCycles;
    unsigned int connectionID;
};

/** @brief Buffers renamed instructions for future selection and issue. */
class Scheduler : public Component<SchedulerPacket> {
  private:
    IssueQueue issueQueue;
    std::vector<SchedulerExecution> executions;
    unsigned long numberOfInstructions;
    unsigned long numberOfExecutedInstructions;
    unsigned int executionLatency;
    unsigned int issueWidth;

    CircularBuffer packets;
    Renaming* renaming;
    unsigned int renamingId;

    void PacketHandler();
    void PacketBuffering();
    int DispatchInstructions(SchedulerPacket packet);
    void CompleteExecutions();
    void IssueReadyInstructions();

  public:
    inline Scheduler()
        : numberOfInstructions(0),
          numberOfExecutedInstructions(0),
          executionLatency(DEFAULT_EXECUTION_LATENCY),
          issueWidth(DEFAULT_ISSUE_WIDTH),
          renaming(NULL), 
          renamingId(-1) {}

    virtual int Configure(Config config);
    virtual void Clock();
    virtual void PrintStatistics();

    virtual ~Scheduler() {}
};

#endif  // SINUCA3_STD_COMPONENTS_SCHEDULER_SCHEDULER_HPP_
