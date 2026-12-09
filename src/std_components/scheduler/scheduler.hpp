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

const unsigned int DEFAULT_ISSUE_QUEUE_SIZE = 16;
const unsigned int DEFAULT_EXECUTION_LATENCY = 1;
const unsigned int DEFAULT_ISSUE_WIDTH = 1;

struct SchedulerExecution {
    SchedulerPacket packet;
    unsigned int remainingCycles;
    unsigned int connectionID;
};

/** @brief Buffers renamed instructions for future selection and issue. */
class Scheduler : public Component<SchedulerPacket> {
  private:
    IssueQueue readyQueue;
    std::vector<SchedulerExecution> executions;
    unsigned long numberOfInstructions;
    unsigned long numberOfExecutedInstructions;
    unsigned int executionLatency;
    unsigned int issueWidth;

    /** @brief Receives instructions and stores them in the issue queue. */
    void ReceiveInstructions();
    /** @brief Completes instructions whose simulated execution ended. */
    void CompleteExecutions();
    /** @brief Moves ready instructions into simulated execution. */
    void IssueReadyInstructions();

  public:
    inline Scheduler()
        : numberOfInstructions(0),
          numberOfExecutedInstructions(0),
          executionLatency(DEFAULT_EXECUTION_LATENCY),
          issueWidth(DEFAULT_ISSUE_WIDTH) {}

    /** @brief Initializes the issue queue. */
    virtual int Configure(Config config);
    /** @brief Receives, issues, executes, and writes back instructions. */
    virtual void Clock();
    /** @brief Prints the number of instructions received. */
    virtual void PrintStatistics();

    virtual ~Scheduler() {}
};

#endif  // SINUCA3_STD_COMPONENTS_SCHEDULER_SCHEDULER_HPP_
