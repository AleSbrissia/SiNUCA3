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
 * @file issue_queue.hpp
 * @brief Issue queue used by the scheduler.
 */

#ifndef SINUCA3_STD_COMPONENTS_SCHEDULER_ISSUE_QUEUE_HPP_
#define SINUCA3_STD_COMPONENTS_SCHEDULER_ISSUE_QUEUE_HPP_

#include "std_components/renaming/renaming.hpp"

/**
 * @brief Stores scheduler requests until their operands are ready.
 * @details The queue is intentionally small and explicit so that the
 * selection policy can be replaced by a more detailed implementation later.
 */
class IssueQueue {
  private:
    SchedulerPacket* entries;
    unsigned int capacity;
    unsigned int occupation;

  public:
    IssueQueue()
        : entries(NULL), capacity(0), occupation(0) {}

    int Allocate(unsigned int size);
    bool IsFull() const;
    bool IsEmpty() const;
    unsigned int GetOccupation() const;

    int Enqueue(const SchedulerPacket* packet);
    int SelectReady(SchedulerPacket* packet);
    int UpdateQueue(const unsigned int destination);

    ~IssueQueue();
};

#endif  // SINUCA3_STD_COMPONENTS_SCHEDULER_ISSUE_QUEUE_HPP_
