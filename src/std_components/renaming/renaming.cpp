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
    std::map<unsigned short, unsigned int>::iterator it =
        this->mapTable.find(reg.val);
    if (it != this->mapTable.end()) return it->second;

    return this->MapRegister(reg);
}

int Renaming::RenameInstruction(const InstructionPacket packet) {

    Register rd, rsa, rsb;
    rd = packet.staticInfo->writtenRegsArray[0];
    rsa = packet.staticInfo->readRegsArray[0];
    rsb = packet.staticInfo->readRegsArray[1];

    /*
     * The instruction may have less than two sources. 
     * rsa and rsb are only valid when the respective source exists.
     */
    const bool hasRsa = packet.staticInfo->numberOfReadRegs >= 1;
    const bool hasRsb = packet.staticInfo->numberOfReadRegs >= 2;

    if (packet.staticInfo->numberOfReadRegs > 2) {
        SINUCA3_WARNING_PRINTF(
            "Instruction %s has %d sources, only the first 2 are renamed.\n",
            packet.staticInfo->instMnemonic,
            packet.staticInfo->numberOfReadRegs);
    }

    /*
     * A missing source stays mapped to the physical register 0, which is
     * reserved and never busy, so it's always seen as ready.
     */
    unsigned int spr1 = 0, spr2 = 0, oldprd = 0, newprd = 0;

    /*
     * We are getting the map of the ISA registers used in this instruction. For
     * a register that exists, 0 means that there's no free physical register.
     */
    if (hasRsa) {
        spr1 = this->LookupRegister(rsa);
        if (spr1 == 0) return 1;
    }

    if (hasRsb) {
        spr2 = this->LookupRegister(rsb);
        if (spr2 == 0) return 1;
    }

    oldprd = this->LookupRegister(rd);
    if (oldprd == 0) return 1;

    /*
     * Instruction only uses integer registers
     */
    if ((rd.isFloat == false) && (!hasRsa || rsa.isFloat == false) &&
        (!hasRsb || rsb.isFloat == false)) {

        /* Travel into the mapTable and returns a free field */
        for (unsigned int i = 0; i < this->numIntPhysicalRegisters; ++i) {
            if (this->intFreeTable.GetIterator() != 0 &&
                this->intFreeTable.GetElementIterator() == true) {
                newprd = this->intFreeTable.GetIterator();
                break;
            }

            this->intFreeTable.Next();
        }

        /*
         * There aren't int registers available.
         */
        if (newprd == 0) {
            return 1;
        }

        /*
         * Send Pack to RoB
        */
        RobPacket request;
        request.type = RobRequestInsert;
        request.data.requestInsert.instruction = packet;
        request.data.requestInsert.newprd = newprd;
        request.data.requestInsert.oldprd = oldprd;
        request.data.requestInsert.spr1 = spr1;
        request.data.requestInsert.spr2 = spr2;
        request.data.requestInsert.isFloat = false;

        if (this->robComponent->SendRequest(this->robComponentID, &request) != 0)
            return 1;

        //deveria enviar para o scheduler tambem

        /*
         * Allocates a new physical register for this instruction.
         * Set the physical register as busy (the value isn't ready) and not
         * free.
         */
        this->intFreeTable.ResetBin(newprd);
        this->intBusyTable.SetBin(newprd);
        this->mapTable[rd.val] = newprd;

        return 0;
    }

    /*
     * Instruction only uses floating-point registers
     */
    if ((rd.isFloat == true) && (!hasRsa || rsa.isFloat == true) &&
        (!hasRsb || rsb.isFloat == true)) {
        
        /* Travel into the mapTable and returns a free field */
        for (unsigned int i = 0; i < this->numFpPhysicalRegisters; ++i) {
            if (this->fpFreeTable.GetIterator() != 0 &&
                this->fpFreeTable.GetElementIterator() == true) {
                newprd = this->fpFreeTable.GetIterator();
                break;
            }

            this->fpFreeTable.Next();
        }

        /*
         * There aren't float registers available.
         */
        if (newprd == 0) {
            return 1;
        }

        RobPacket request;
        request.type = RobRequestInsert;
        request.data.requestInsert.instruction = packet;
        request.data.requestInsert.newprd = newprd;
        request.data.requestInsert.oldprd = oldprd;
        request.data.requestInsert.spr1 = spr1;
        request.data.requestInsert.spr2 = spr2;
        request.data.requestInsert.isFloat = true;

        if (this->robComponent->SendRequest(this->robComponentID, &request) != 0)
            return 1;

        //deveria enviar para o scheduler tambem

        /*
         * Allocates a new physical register for this instruction.
         * Set the physical register as busy (the value isn't ready) and not
         * free.
         */
        this->fpFreeTable.ResetBin(newprd);
        this->fpBusyTable.SetBin(newprd);
        this->mapTable[rd.val] = newprd;

        return 0;
    }

    SINUCA3_DEBUG_PRINTF("A instrução %s utiliza registradores mistos\n",
                         packet.staticInfo->instMnemonic);

    return 0;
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
