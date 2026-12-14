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
 * @file scheduler.cpp
 * @brief Scheduler implementation.
 */

#include "scheduler.hpp"

#include "std_components/renaming/renaming.hpp"
#include "utils/logger.hpp"

int Scheduler::Configure(Config config) {
    long queueSize = DEFAULT_ISSUE_QUEUE_SIZE;
    long latency = DEFAULT_EXECUTION_LATENCY;
    long width = DEFAULT_ISSUE_WIDTH;

    config.Integer("issueQueueSize", &queueSize, false);
    config.Integer("executionLatency", &latency, false);
    config.Integer("issueWidth", &width, false);

    if (config.ComponentReference("Renaming", &this->renaming, true))
        return 1;

    this->renamingId = this->renaming->Connect(0);

    if (queueSize <= 0)
        return config.Error("issueQueueSize", "must be > 0");
    if (latency <= 0)
        return config.Error("executionLatency", "must be > 0");
    if (width <= 0)
        return config.Error("issueWidth", "must be > 0");

    this->executionLatency = (unsigned int)latency;
    this->issueWidth = (unsigned int)width;

    if (this->issueQueue.Allocate((unsigned int)queueSize)) return 1;
    return 0;
}

void Scheduler::PacketBuffering() {
    SchedulerPacket packet;
    long numberOfConnections = this->GetNumberOfConnections();

    for (long i = 0; i < numberOfConnections; ++i) {
        while (this->ReceiveResponse(i, &packet) == 0)
            this->packets.Enqueue(&packet);
    }
}

int Scheduler::DispatchInstructions(SchedulerPacket packet) {

    if(this->issueQueue.IsFull()) return 1;

    if (this->issueQueue.Enqueue(&packet)) {
        SINUCA3_WARNING_PRINTF(
            "Scheduler issue queue is full; request was dropped.\n");
        return 1;
    }
    ++this->numberOfInstructions;

    return 0;
}

void Scheduler::PacketHandler() {
    SchedulerPacket packet;
    bool running = true;

    while (!this->packets.IsEmpty() && running) {
        this->packets.GetFirstElement(&packet);

        switch (packet.type) {
            
            case SCHEDULER:

                if(!DispatchInstructions(packet)) {
                    this->packets.Pop();
                } 
                else {
                    running = false;
                    // Should stall the pipeline 

                }

                break;

            default:
                break;
        }
    }
}

void Scheduler::CompleteExecutions() {
    for (unsigned int i = 0; i < this->executions.size();) {
        SchedulerExecution& execution = this->executions[i];
        if (execution.remainingCycles > 0) --execution.remainingCycles;

        if (execution.remainingCycles != 0) {
            ++i;
            continue;
        }

        //logica de Wb & bypass ainda falta implementar 
        if (this->SendResponseToConnection(this->renamingId,
                                           &execution.packet) != 0) {
            
            this->issueQueue.UpdateQueue(execution.packet.data.destination) ;

            ++i;
            continue;
        }

        this->executions.erase(this->executions.begin() + i);
        ++this->numberOfExecutedInstructions;
    }
}

void Scheduler::IssueReadyInstructions() {
    unsigned int issued = 0;
    // O(n) should improve to O(1) with a better data structure
    while (issued < this->issueWidth) {
        SchedulerPacket packet;
        if (this->issueQueue.SelectReady(&packet)) break;

        SchedulerExecution execution;
        execution.packet = packet;
        execution.remainingCycles = this->executionLatency;

        execution.connectionID = this->executions.size();
        this->executions.push_back(execution);
        ++issued;
    }
}

void Scheduler::Clock() {
    this->PacketBuffering();
    this->PacketHandler();
    this->CompleteExecutions();
    this->IssueReadyInstructions();
}

void Scheduler::PrintStatistics() {
    SINUCA3_LOG_PRINTF("Scheduler instructions received: %lu\n",
                      this->numberOfInstructions);
    SINUCA3_LOG_PRINTF("Scheduler instructions executed: %lu\n",
                       this->numberOfExecutedInstructions);
}
