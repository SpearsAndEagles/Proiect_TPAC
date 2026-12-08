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

#ifndef __SCHED_TST_SCHEDULER_H_
#define __SCHED_TST_SCHEDULER_H_

#include <omnetpp.h>
#include <string>

using namespace omnetpp;

/**
 * TODO - Generated class
 */
class Scheduler : public cSimpleModule
{
public:
    Scheduler();
    virtual ~Scheduler();

private:
    enum {
        MAX_USERS = 10,
        MAX_CHANNELS = 64
    };

    cMessage *selfMsg;
    int NrUsers;
    int NrOfChannels;
    int q[MAX_USERS];                       // Lungimile raportate ale cozilor (NrUsers <= 10)
    int NrBlocks[MAX_USERS];                // Blocurile alocate in ciclul curent
    int userWeights[MAX_USERS];             // Ponderile/prioritatile utilizatorilor (WRR)
    int currentRRIndex;                     // Indexul curent pentru rotatia Round Robin (WRR)
    long totalBlocksAllocated[MAX_USERS];   // Statistici: total blocuri (pachete) primite de fiecare user
    long totalChannelsAllocated[MAX_USERS]; // Statistici: total canale radio alocate fiecarui user
    long totalCycles;                       // Statistici: numar total de cicluri de scheduling

    // Parametri si stare pentru Proportional Fair (PF) & modelul de canal radio
    std::string schedulingType;             // "WRR" sau "PF"
    bool useChannelFading;                  // Activeaza fading-ul Rayleigh (0 sau 1 pachet/canal)
    bool useWeightsInPF;                    // Activeaza Weighted PF (w_i * R_{i,c} / R_bar_i)
    double pfWindow;                        // Fereastra de mediere (tc) pentru PF
    double probGoodChannel[MAX_USERS];      // Probabilitatea ca un canal sa fie utilizabil (cap=1)
    double avgChannelQuality[MAX_USERS];    // SNR mediu Rayleigh corespunzator lui probGoodChannel
    double instChannelQuality[MAX_USERS][MAX_CHANNELS]; // SNR instantaneu pe canal
    int channelCapacity[MAX_USERS][MAX_CHANNELS];       // Capacitatea instantanee in pachete (0 sau 1)
    double avgThroughput[MAX_USERS];        // Media mobila a throughput-ului R_bar[i] pentru PF
    long totalFadedChannels;                // Statistici: canale irosite din cauza deep fade-ului

    void generateChannelRates();
    void scheduleWeightedRoundRobin();
    void scheduleProportionalFair();

protected:
    virtual void initialize() override;
    virtual void handleMessage(cMessage *msg) override;
    virtual void finish() override;
};

#endif
