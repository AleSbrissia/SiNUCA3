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
 * @file issue_queue.cpp
 * @brief Implementation of the scheduler issue queue.
 */

#include "issue_queue.hpp"

#include <cstring>

int IssueQueue::Allocate(unsigned int size) {
    if (size == 0) size = 16;

    this->entries = new SchedulerPacket[size];
    if (this->entries == NULL) return 1;

    this->capacity = size;
    this->occupation = 0;
    return 0;
}

bool IssueQueue::IsFull() const {
    return this->occupation == this->capacity;
}

bool IssueQueue::IsEmpty() const {
    return this->occupation == 0;
}

unsigned int IssueQueue::GetOccupation() const {
    return this->occupation;
}

int IssueQueue::Enqueue(const SchedulerPacket* packet) {
    if (packet == NULL || this->IsFull()) return 1;

    this->entries[this->occupation] = *packet;
    ++this->occupation;
    return 0;
}

int IssueQueue::SelectReady(SchedulerPacket* packet) {
    if (packet == NULL) return 1;

    // O(n) should improve to O(1) with a better data structure
    for (unsigned int i = 0; i < this->occupation; ++i) {
        SchedulerPacket* candidate = &this->entries[i];
        if (!candidate->data.source1Ready || !candidate->data.source2Ready)
            continue;

        *packet = *candidate;
        for (unsigned int j = i + 1; j < this->occupation; ++j)
            this->entries[j - 1] = this->entries[j];

        --this->occupation;
        return 0;
    }

    return 1;
}

int IssueQueue::UpdateQueue(const unsigned int destination) {
    if(this->IsEmpty()) return 0;

    // O(n) should improve 
    for (unsigned int i = 0; i < this->occupation; i++) {

        if (this->entries[i].data.source1 == destination) {
            this->entries[i].data.source1Ready = true;
        }
        if (this->entries[i].data.source2 == destination) {
            this->entries[i].data.source2Ready = true;
        }
    }
    
    return 0;
}

IssueQueue::~IssueQueue() {
    delete[] this->entries;
    this->entries = NULL;
    this->capacity = 0;
    this->occupation = 0;
}
