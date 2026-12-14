//
// Copyright (C) 2025  HiPES - Universidade Federal do Paraná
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

#include "renaming.hpp"

int Renaming::Configure(Config config) {
    if (config.ComponentReference("Fetcher", &this->fetcher, true))
        return 1;

    if (config.ComponentReference("Rob", &this->robComponent, true))
        return 1;

    if (config.ComponentReference("Scheduler", &this->scheduler, true))
        return 1;

    if (config.Integer("numIntPhysicalRegisters",
                       (long*)&this->numIntPhysicalRegisters))
        return 1;

    if (this->numIntPhysicalRegisters < 0)
        return config.Error("numIntPhysicalRegisters", "not > 0");

    if (config.Integer("numFpPhysicalRegisters",
                       (long*)&this->numFpPhysicalRegisters))
        return 1;
    if (this->numFpPhysicalRegisters < 0)
        return config.Error("numFpPhysicalRegisters", "not > 0");

    this->numMapRegisters = MAP_MAX_SIZE;
    if (this->numIntPhysicalRegisters == 0)
        this->numIntPhysicalRegisters = DEFAULT_INT_PHYSICAL_REGISTERS;

    if (this->numFpPhysicalRegisters == 0)
        this->numFpPhysicalRegisters = DEFAULT_FP_PHYSICAL_REGISTERS;

    this->totalPhysicalRegisters =
        this->numIntPhysicalRegisters + this->numFpPhysicalRegisters;

    this->fetcherID = this->fetcher->Connect(0);
    this->robComponentID = this->robComponent->Connect(1);
    this->schedulerID = this->scheduler->Connect(2);

    if (this->intBusyTable.Allocate(this->numIntPhysicalRegisters)) return 1;
    if (this->fpBusyTable.Allocate(this->numFpPhysicalRegisters)) return 1;
    if (this->intFreeTable.Allocate(this->numIntPhysicalRegisters)) return 1;
    if (this->fpFreeTable.Allocate(this->numFpPhysicalRegisters)) return 1;

    /*
     * Sets all registers with free
     */
    for (unsigned int i = 0; i < this->numIntPhysicalRegisters; ++i)
        this->intFreeTable.SetBin(i);

    for (unsigned int i = 0; i < this->numFpPhysicalRegisters; ++i)
        this->fpFreeTable.SetBin(i);

    for (unsigned int i = 0; i < this->numMapRegisters; ++i) {
        this->mapTable[i] = (i + 1) % this->numIntPhysicalRegisters;
        this->intFreeTable.ResetBin((i + 1) % this->numIntPhysicalRegisters);
    }
    /*
     * The physical register 0 is reserved for ZERO.
     */
    this->intFreeTable.ResetBin(0);
    this->fpFreeTable.ResetBin(0);

    return 0;
}

unsigned int Renaming::MapRegister(Register reg) {
    if (reg.isFloat == false) {
        for (unsigned int i = 1; i < this->numIntPhysicalRegisters; ++i) {
            if (this->intFreeTable.GetBin(i) == 1) {
                this->intFreeTable.ResetBin(i);
                this->mapTable[reg.val] = i ;
                return i;
            }
        }
    } else {
        for (unsigned int i = 1; i < this->numFpPhysicalRegisters; ++i) {
            if (this->fpFreeTable.GetBin(i) == 1) {
                this->fpFreeTable.ResetBin(i);
                this->mapTable[reg.val] = i ;
                return i;
            }
        }
    }

    SINUCA3_ERROR_PRINTF(
        "O NÚMERO DE REGISTRADORES FÍSICOS NÃO É SUFICIENTE\n");

    // é para dar stall nao parar a simulação 
    return 0;
}

unsigned int Renaming::LookupRegister(Register reg) {
    if (this->mapTable.count(reg.val) > 0)
        return this->mapTable[reg.val];

    /* The register is not mapped. */
    return this->MapRegister(reg);
}

int Renaming::RenameInstruction(const InstructionPacket packet) {
    const StaticInstructionInfo* info = packet.staticInfo;

    /* Each register is only valid when the respective operand exists. */
    const bool hasRd = info->numberOfWriteRegs >= 1;
    const bool hasRsa = info->numberOfReadRegs >= 1;
    const bool hasRsb = info->numberOfReadRegs >= 2;

    const Register rd = info->writtenRegsArray[0];
    const Register rsa = info->readRegsArray[0];
    const Register rsb = info->readRegsArray[1];

    /* Deal with this later, instructions with 3 sources*/
    if (info->numberOfReadRegs > 2) {
        SINUCA3_WARNING_PRINTF(
            "Instruction %s has %d sources, only the first 2 are renamed.\n",
            info->instMnemonic, info->numberOfReadRegs);
    }

    /*
     * The destination defines if the instruction is integer or floating-point.
     * Without a destination (e.g. a store), the first source defines it.
     */
    bool isFloat = false;
    if (hasRd)
        isFloat = rd.isFloat;
    else if (hasRsa)
        isFloat = rsa.isFloat;

    /* TODO: instructions mixing integer and floating-point registers. */
    if ((hasRsa && (bool)rsa.isFloat != isFloat) ||
        (hasRsb && (bool)rsb.isFloat != isFloat)) {
        SINUCA3_DEBUG_PRINTF("Instruction %s uses mixed registers.\n",
                             info->instMnemonic);
        return 0;
    }

    /*
     * A missing operand stays mapped to the physical register 0, which is
     * reserved and never busy. For an operand that exists, 0 means that there's
     * no free physical register and the instruction must be retried.
     */
    unsigned int spr1 = 0, spr2 = 0, oldprd = 0, newprd = 0;

    /* The sources must be read before the destination is remapped. */
    if (hasRsa) {
        spr1 = this->LookupRegister(rsa);
        if (spr1 == 0) return 1;
    }

    if (hasRsb) {
        spr2 = this->LookupRegister(rsb);
        if (spr2 == 0) return 1;
    }

    /* Searches for a new physical register only if there's a destination. */
    if (hasRd) {
        oldprd = this->LookupRegister(rd);
        if (oldprd == 0) return 1;

        if (isFloat) {
            for (unsigned int i = 0; i < this->numFpPhysicalRegisters; ++i) {
                if (this->fpFreeTable.GetIterator() != 0 &&
                    this->fpFreeTable.GetElementIterator()) {
                    newprd = this->fpFreeTable.GetIterator();
                    break;
                }
                this->fpFreeTable.Next();
            }
        } else {
            for (unsigned int i = 0; i < this->numIntPhysicalRegisters; ++i) {
                if (this->intFreeTable.GetIterator() != 0 &&
                    this->intFreeTable.GetElementIterator()) {
                    newprd = this->intFreeTable.GetIterator();
                    break;
                }
                this->intFreeTable.Next();
            }
        }

        /* There aren't physical registers available. */
        if (newprd == 0) return 1;
    }

    RobPacket request;
    request.type = RobRequestInsert;
    request.data.requestInsert.instruction = packet;
    request.data.requestInsert.newprd = newprd;
    request.data.requestInsert.oldprd = oldprd;
    request.data.requestInsert.spr1 = spr1;
    request.data.requestInsert.spr2 = spr2;
    request.data.requestInsert.isFloat = isFloat;

    if (this->robComponent->SendRequest(this->robComponentID, &request) != 0)
        return 1;

    /* TODO: send to the scheduler too. */

    /* Only changes the tables after the instruction was sent. */
    if (hasRd) {
        if (isFloat) {
            this->fpFreeTable.ResetBin(newprd);
            this->fpBusyTable.SetBin(newprd);
        } else {
            this->intFreeTable.ResetBin(newprd);
            this->intBusyTable.SetBin(newprd);
        }
        this->mapTable[rd.val] = newprd;
    }

    return 0;
}

void Renaming::CommitInstruction(unsigned int newprd, unsigned int oldprd,
                                 bool isFloat) {
    /* The instruction has no destination, so no register changes. */
    if (newprd == 0) return;

    if (isFloat) {
        /* The old value can't be read anymore. */
        this->fpFreeTable.SetBin(oldprd);
        /* TODO: do this when the execution finishes. */
        this->fpBusyTable.ResetBin(newprd);
    } else {
        this->intFreeTable.SetBin(oldprd);
        this->intBusyTable.ResetBin(newprd);
    }
}

void Renaming::PacketHandler() {
    /* TODO: Process buffered requests and responses. */
    long numberOfConnections = this->GetNumberOfConnections();
    RenamingPacket packet;
    for (long i = 0; i < numberOfConnections; ++i) {
        while (this->ReceiveRequestFromConnection(i, &packet) == 0) {
            switch (packet.type) {
                case RequestRenaming:
                    /*
                     * Check if was possible to allocate an entry in rob or exists
                     * free registers.
                     */
                    if ((this->RenameInstruction(packet.data.instruction))) {
                        SINUCA3_WARNING_PRINTF(
                            "Error Renaming instruction.\n");
                    }
                    break;

                case ResponseCommit: 

                default:
                    SINUCA3_WARNING_PRINTF(
                        "Connection %ld send a invalid message to Renaming.\n", i);
            }
        }
    }
}

void Renaming::Clock() {
    this->PacketHandler();
}

void Renaming::PrintStatistics() {}
