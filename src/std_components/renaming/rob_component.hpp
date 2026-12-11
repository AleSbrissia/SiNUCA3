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

#include "config/config.hpp"
#include "engine/component.hpp"
#include "std_components/renaming/reorder_buffer.hpp"
#include "engine/default_packets.hpp"
#include "utils/circular_buffer.hpp"

enum RobPacketType {  
    RobRequestInsert,
    RobRequestFlush,
    RobResponseSetExecuted

};


struct RobPacket {

    union {
        struct {
            InstructionPacket instruction; 
            unsigned int newprd;
            unsigned int oldprd;
            unsigned int spr1;
            unsigned int spr2;
            bool isFloat;
        } requestInsert;
        struct {
            unsigned int RobIdx;
        } responseSetExecuted;

    } data;
    RobPacketType type; 
};

/**
 * @brief Component wrapper around ReorderBuffer.
 *
 * @details The component owns and configures the ReorderBuffer data structure.
 * The message type is temporarily int until the Renaming-to-ROB protocol is
 * defined.
 */
class RobComponent : public Component<RobPacket> {
  private:
    ReorderBuffer rob;
    unsigned int robSize;
    CircularBuffer packets; 

  public:
    RobComponent();

    int Configure(Config config);
    void PacketHandler();
    void Clock();
    void PrintStatistics();

    virtual ~RobComponent();
};

#endif  // SINUCA3_RENAMING_ROB_COMPONENT_HPP_
