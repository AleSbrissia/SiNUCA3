#ifndef SINUCA3_RENAMING_ROB_COMPONENT_HPP_
#define SINUCA3_RENAMING_ROB_COMPONENT_HPP_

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
 * @file rob_component.hpp
 * @brief Reorder Buffer component interface.
 */

#include <vector>

#include "config/config.hpp"
#include "engine/component.hpp"
#include "engine/default_packets.hpp"
#include "std_components/renaming/reorder_buffer.hpp"
#include "utils/circular_buffer.hpp"

/**
 * @brief Component wrapper around ReorderBuffer.
 *
 * @details Any component may connect and send:
 * - RobRequestInsert: allocates an entry. When the instruction enters the RoB,
 *   a RobResponseInsert with its index is sent to the same connection. If the
 *   RoB is full the request waits, in arrival order, and is answered only when
 *   it gets an entry. Nothing is lost, so do not resend it: limit the number of
 *   unanswered requests instead.
 * - RobResponseSetExecuted: marks an entry as executed. Has no response.
 * - RobRequestFlush: discards all entries and all waiting requests. They will
 *   not be answered nor committed. Indexes given before the flush are invalid.
 *
 * Instructions are committed in order, up to `commitWidth` per cycle. For each
 * one a RobResponseCommit is sent to the connection that inserted it. An
 * instruction commits at the earliest one cycle after being marked as executed.
 *
 * Who inserts must read all its responses every cycle. If the response buffer
 * is full, the RoB stalls until there is space, but if it is only partially
 * full the connection itself may silently drop responses (see
 * Connection::PushBuffers).
 *
 * Parameters:
 * - `robSize` (optional, default 16): number of entries.
 * - `commitWidth` (optional, default 1): maximum commits per cycle.
 */
class RobComponent : public Component<RobPacket> {
  private:
    /** @brief A request waiting for a free entry. */
    struct PendingInsert {
        int connectionID;
        RobPacket packet;
    };

    ReorderBuffer rob;
    unsigned int robSize;
    unsigned int commitWidth;
    CircularBuffer packets; /**< PendingInserts, in arrival order. */
    std::vector<int> insertConnections; /**< Which connection inserted each
                                           entry. */

    unsigned long cycles;
    unsigned long fullCycles; /**< Cycles that ended with the RoB full. */
    unsigned long occupationSum; /**< Sum of the occupation of each cycle. */
    unsigned long insertedInstructions;
    unsigned long committedInstructions;
    unsigned long flushedInstructions;
    unsigned long flushes;

    /** @brief Commits up to commitWidth executed instructions, in order. */
    void CommitInstructions();

    /** @brief Reads the messages of all connections. */
    void PacketHandler();

    /** @brief Moves waiting requests to the RoB while there is space. */
    void InsertPending();

    /** @brief Discards all entries and waiting requests. */
    void Flush();

  public:
    RobComponent();

    virtual int Configure(Config config);
    virtual void Clock();
    virtual void PrintStatistics();

    inline unsigned int GetOccupation() const {
        return this->rob.GetOccupation();
    }

    virtual ~RobComponent();
};

#ifndef NDEBUG
/** @brief Test for the RobComponent and its message protocol. */
int TestRob();
#endif  // NDEBUG

#endif  // SINUCA3_RENAMING_ROB_COMPONENT_HPP_
