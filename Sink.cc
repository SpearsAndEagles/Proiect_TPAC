//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public License
// along with this program.  If not, see http://www.gnu.org/licenses/.
//

#include "Sink.h"
#include <algorithm>
#include <fstream>
#include <numeric>
#include <string>

Define_Module(Sink);

void Sink::initialize()
{
    gateSize = par("gateSize").intValue();
    totalPacketsReceived = 0;
    lifetimeSignal = registerSignal("lifetime");

    for (int i = 0; i < 10; i++)
    {
        packetsPerUser[i] = 0;
        lifetimesPerUser[i].clear();
    }
}

void Sink::handleMessage(cMessage *msg)
{
    simtime_t lifetime = simTime() - msg->getCreationTime();
    totalPacketsReceived++;

    int userIndex = -1;
    for (int i = 0; i < gateSize; i++)
    {
        if (msg->arrivedOn("rxPackets", i))
        {
            userIndex = i;
            break;
        }
    }

    if (userIndex >= 0 && userIndex < 10)
    {
        packetsPerUser[userIndex]++;
        lifetimesPerUser[userIndex].push_back(lifetime.dbl());
    }

    emit(lifetimeSignal, lifetime);

    EV << "Sink: Primit pachet de la User[" << userIndex
       << "] la T=" << simTime() << ", lifetime: " << lifetime << "s" << endl;

    delete msg;
}

void Sink::finish()
{
    EV << "=== Sink Finish ===" << endl;
    EV << "Total pachete receptionate: " << totalPacketsReceived << endl;
    recordScalar("totalPacketsReceived", (double)totalPacketsReceived);

    std::ofstream outFile("results_sink.txt");
    if (outFile.is_open())
    {
        outFile << "TotalPacketsReceived=" << totalPacketsReceived << std::endl;
    }

    for (int i = 0; i < gateSize && i < 10; i++)
    {
        double meanLatency = 0.0;
        double maxLatency = 0.0;
        if (!lifetimesPerUser[i].empty())
        {
            double sum = std::accumulate(lifetimesPerUser[i].begin(), lifetimesPerUser[i].end(), 0.0);
            meanLatency = sum / lifetimesPerUser[i].size();
            maxLatency = *std::max_element(lifetimesPerUser[i].begin(), lifetimesPerUser[i].end());
        }

        recordScalar(("meanLifetimeUser" + std::to_string(i)).c_str(), meanLatency, "s");
        recordScalar(("maxLifetimeUser" + std::to_string(i)).c_str(), maxLatency, "s");
        recordScalar(("packetsUser" + std::to_string(i)).c_str(), (double)packetsPerUser[i]);

        EV << "User[" << i << "]: packets=" << packetsPerUser[i]
           << ", meanLatency=" << (meanLatency * 1000.0) << " ms"
           << ", maxLatency=" << (maxLatency * 1000.0) << " ms" << endl;

        if (outFile.is_open())
        {
            outFile << "User[" << i << "]: Packets=" << packetsPerUser[i]
                    << ", MeanLatency_ms=" << (meanLatency * 1000.0)
                    << ", MaxLatency_ms=" << (maxLatency * 1000.0) << std::endl;
        }
    }

    if (outFile.is_open())
    {
        outFile.close();
    }
}
