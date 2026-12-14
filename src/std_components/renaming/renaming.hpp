#ifndef SINUCA3_RENAMING_HPP_
#define SINUCA3_RENAMING_HPP_

//
// Copyright (C) 2024  HiPES - Universidade Federal do Paraná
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

#include <map>

#include "config/config.hpp"
#include "engine/component.hpp"
#include "engine/default_packets.hpp"
#include "std_components/fetch/boom_fetch.hpp"
#include "std_components/scheduler/scheduler.hpp"
#include "utils/binary_table.hpp"
#include "utils/circular_buffer.hpp"
#include "utils/logger.hpp"

const int MAP_MAX_SIZE = MAX_REGISTERS;
const int DEFAULT_INT_PHYSICAL_REGISTERS = 96;
const int DEFAULT_FP_PHYSICAL_REGISTERS = 64;

enum RenamingPacketType {
    RequestRenaming,
    ResponseCommit
};

struct RenamingPacket {
    union {
        InstructionPacket instruction;
    } data;
    RenamingPacketType type;
};


/**
 * @brief The Renaming Component is responsible for handling with
 * hazards and improve IPC.
 * @details It stores and manages the states of the physical registers,
 * sending renamed instructions to the next stages of the pipeline.
 */
class Renaming : public Component<RenamingPacket> {
  private:
    BoomFetch* fetcher;
    Component<RobPacket>* robComponent;
    Component<SchedulerPacket>* scheduler;
    int robComponentID;
    unsigned int schedulerID;

    std::map<unsigned short, unsigned int> mapTable;
    BinaryTable intBusyTable;
    BinaryTable fpBusyTable;
    BinaryTable intFreeTable;
    BinaryTable fpFreeTable;

    unsigned int fetcherID;
    unsigned int numMapRegisters;
    unsigned int numIntPhysicalRegisters;
    unsigned int numFpPhysicalRegisters;
    unsigned int totalPhysicalRegisters;

    /**
     * @brief Allocates a free physical register and maps reg to it.
     * @return The physical register, or 0 if there isn't a free one.
     */
    unsigned int MapRegister(Register reg);

    /**
     * @brief Gets the physical register mapped to reg, mapping it if needed.
     * @return The physical register, or 0 if there isn't a free one.
     */
    unsigned int LookupRegister(Register reg);

    /**
     * @brief Renames an instruction and sends it to the RoB.
     * @details Supports up to 2 sources. A missing source is sent as the
     * physical register 0, which is reserved and always ready.
     * @return 0 if successful, 1 if the instruction must be retried.
     */
    int RenameInstruction(const InstructionPacket packet);

    void CommitInstruction(unsigned int newprd, unsigned int oldprd,
                           bool isFloat); 

    void PacketHandler();

  public:
    Renaming()
        : fetcher(NULL),
          robComponent(NULL),
          scheduler(NULL),
          robComponentID(-1),
          schedulerID(1),
          fetcherID(-1),
          numMapRegisters(MAP_MAX_SIZE),
          numIntPhysicalRegisters(0),
          numFpPhysicalRegisters(0),
          totalPhysicalRegisters(0) {}

    virtual int Configure(Config config);
    virtual void Clock();
    virtual void PrintStatistics();

    ~Renaming() {}
};

#endif
