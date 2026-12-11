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
 * @brief Initial implementation skeleton for the Reorder Buffer component.
 */

#include "rob_component.hpp"

RobComponent::RobComponent() : rob(), robSize(0) {}

int RobComponent::Configure(Config config) {
    long configuredRobSize = defaultBufferSize;

    if (config.Integer("robSize", &configuredRobSize, false)) return 1;

    if (configuredRobSize <= 0)
        return config.Error("robSize", "must be > 0");

    this->robSize = (unsigned int)configuredRobSize;

    if (this->rob.Allocate((int)this->robSize)) return 1;

    this->packets.Allocate(0, sizeof(RobPacket));

    return 0;
}

void RobComponent::PacketHandler() {
    /* TODO: Process buffered requests and responses. */
    long numberOfConnections = this->GetNumberOfConnections();
    RobPacket packet;
    for (long i = 0; i < numberOfConnections; ++i) {
        while (this->ReceiveRequestFromConnection(i, &packet) == 0) {
            switch (packet.type) {
                case RobRequestInsert:
                    this->rob.Insert(packet) ;
                    break;

                case RobResponseSetExecuted:
                    this->rob.SetExecuted(packet.data.responseSetExecuted.RobIdx);
                    break;

                default:
                    SINUCA3_WARNING_PRINTF(
                        "Connection %ld send a invalid message to RoB.\n", i);
            }
        }
    }
}


void RobComponent::Clock() {
    this->PacketHandler();
}

void RobComponent::PrintStatistics() {
    /* TODO: print ROB occupation and commit statistics. */
}

RobComponent::~RobComponent() {}
