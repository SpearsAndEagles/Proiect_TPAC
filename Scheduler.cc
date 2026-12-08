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

#include "Scheduler.h"
#include <algorithm>
#include <cmath>
#include <fstream>

Define_Module(Scheduler);

Scheduler::Scheduler()
{
    selfMsg = nullptr;
    NrUsers = 0;
    NrOfChannels = 10;
    currentRRIndex = 0;
    totalCycles = 0;
    totalFadedChannels = 0;
    schedulingType = "WRR";
    useChannelFading = false;
    useWeightsInPF = true;
    pfWindow = 50.0;
    for (int i = 0; i < MAX_USERS; i++) {
        q[i] = 0;
        NrBlocks[i] = 0;
        userWeights[i] = 1;
        totalBlocksAllocated[i] = 0;
        totalChannelsAllocated[i] = 0;
        probGoodChannel[i] = 0.75;
        avgChannelQuality[i] = 1.0 / (-std::log(0.75));
        avgThroughput[i] = 1.0;
        for (int c = 0; c < MAX_CHANNELS; c++) {
            instChannelQuality[i][c] = 1.0;
            channelCapacity[i][c] = 1;
        }
    }
}

Scheduler::~Scheduler()
{
    cancelAndDelete(selfMsg);
}

void Scheduler::initialize()
{
    NrUsers = par("gateSize").intValue();
    if (NrUsers > MAX_USERS) {
        throw cRuntimeError("Scheduler suporta cel mult %d utilizatori, gateSize=%d", MAX_USERS, NrUsers);
    }

    NrOfChannels = hasPar("channelsCount") ? par("channelsCount").intValue() : 10;
    if (NrOfChannels > MAX_CHANNELS) {
        throw cRuntimeError("Scheduler suporta cel mult %d canale, channelsCount=%d", MAX_CHANNELS, NrOfChannels);
    }

    schedulingType = hasPar("schedulingType") ? par("schedulingType").stdstringValue() : "WRR";
    useChannelFading = hasPar("useChannelFading") ? par("useChannelFading").boolValue() : false;
    useWeightsInPF = hasPar("useWeightsInPF") ? par("useWeightsInPF").boolValue() : true;
    pfWindow = hasPar("pfWindow") ? par("pfWindow").doubleValue() : 50.0;

    if (schedulingType != "WRR" && schedulingType != "PF") {
        throw cRuntimeError("schedulingType invalid: '%s' (foloseste 'WRR' sau 'PF')", schedulingType.c_str());
    }

    // Initializam ponderile/prioritatile utilizatorilor din parametrii NED / omnetpp.ini
    for (int i = 0; i < MAX_USERS; i++) {
        userWeights[i] = 1;
        probGoodChannel[i] = 0.75;
    }
    if (NrUsers >= 1 && hasPar("weightUser0")) userWeights[0] = par("weightUser0").intValue();
    if (NrUsers >= 2 && hasPar("weightUser1")) userWeights[1] = par("weightUser1").intValue();
    if (NrUsers >= 3 && hasPar("weightUser2")) userWeights[2] = par("weightUser2").intValue();

    if (NrUsers >= 1 && hasPar("probGoodUser0")) probGoodChannel[0] = par("probGoodUser0").doubleValue();
    if (NrUsers >= 2 && hasPar("probGoodUser1")) probGoodChannel[1] = par("probGoodUser1").doubleValue();
    if (NrUsers >= 3 && hasPar("probGoodUser2")) probGoodChannel[2] = par("probGoodUser2").doubleValue();

    // Calculam SNR-ul mediu Rayleigh a.i. P(avgChannelQuality[i] * Exp(1) >= 1.0) == probGoodChannel[i]
    for (int i = 0; i < MAX_USERS; i++) {
        double p = probGoodChannel[i];
        if (p >= 0.999999) {
            avgChannelQuality[i] = 1e6;
        } else if (p <= 1e-6) {
            avgChannelQuality[i] = 1e-6;
        } else {
            avgChannelQuality[i] = 1.0 / (-std::log(p));
        }

        q[i] = 0;
        NrBlocks[i] = 0;
        totalBlocksAllocated[i] = 0;
        totalChannelsAllocated[i] = 0;
        // Initializam R_bar proportional cu ponderea astfel incat primele cicluri sa fie echilibrate
        avgThroughput[i] = useWeightsInPF ? (double)std::max(1, userWeights[i]) : 1.0;

        for (int c = 0; c < MAX_CHANNELS; c++) {
            instChannelQuality[i][c] = 1.0;
            channelCapacity[i][c] = 1;
        }
    }

    currentRRIndex = 0;
    totalCycles = 0;
    totalFadedChannels = 0;

    EV << "Scheduler Initializat: Type=" << schedulingType
       << ", useChannelFading=" << (useChannelFading ? "true" : "false")
       << ", useWeightsInPF=" << (useWeightsInPF ? "true" : "false")
       << ", NrUsers=" << NrUsers
       << ", NrOfChannels=" << NrOfChannels
       << ", schedulingPeriod=" << par("schedulingPeriod").doubleValueInUnit("s") << "s" << endl;
    for (int i = 0; i < NrUsers; i++) {
        EV << "  User[" << i << "] Weight=" << userWeights[i]
           << ", ProbGoodChannel=" << probGoodChannel[i]
           << ", AvgSNR=" << avgChannelQuality[i] << endl;
    }

    selfMsg = new cMessage("selfMsg");
    scheduleAt(simTime(), selfMsg);
}

void Scheduler::handleMessage(cMessage *msg)
{
    for (int i = 0; i < NrUsers; i++) {
        if (msg->arrivedOn("rxInfo", i)) {
            q[i] = (int)msg->par("ql_info").longValue();
            EV << "Scheduler Update: q[" << i << "] = " << q[i] << " la T=" << simTime() << endl;
            delete msg;
            return;
        }
    }

    if (msg == selfMsg) {
        totalCycles++;

        if (useChannelFading) {
            generateChannelRates();
        }

        if (schedulingType == "PF") {
            scheduleProportionalFair();
        } else {
            scheduleWeightedRoundRobin();
        }

        for (int i = 0; i < NrUsers; i++) {
            if (NrBlocks[i] > 0) {
                q[i] = std::max(0, q[i] - NrBlocks[i]);
                totalBlocksAllocated[i] += NrBlocks[i];

                cMessage *cmd = new cMessage("cmd");
                cmd->addPar("nrBlocks");
                cmd->par("nrBlocks").setLongValue(NrBlocks[i]);
                send(cmd, "txScheduling", i);
            }
        }

        scheduleAt(simTime() + par("schedulingPeriod").doubleValueInUnit("s"), selfMsg);
    }
}

void Scheduler::generateChannelRates()
{
    // Model Rayleigh fading cu disponibilitate binara (0 sau 1 pachet per canal):
    // Puterea instantanee qInst = avgChannelQuality[i] * Exp(1).
    // Daca qInst >= 1.0 -> canal utilizabil (1 pachet); altfel -> deep fade (0 pachete).
    // Prin constructie, P(channelCapacity[i][c] == 1) = exp(-1 / avgChannelQuality[i]) = probGoodChannel[i].
    for (int i = 0; i < NrUsers; i++) {
        for (int c = 0; c < NrOfChannels; c++) {
            if (probGoodChannel[i] >= 0.999999) {
                instChannelQuality[i][c] = 1e6;
                channelCapacity[i][c] = 1;
            } else {
                double qInst = avgChannelQuality[i] * exponential(1.0);
                instChannelQuality[i][c] = qInst;
                channelCapacity[i][c] = (qInst >= 1.0) ? 1 : 0;
            }
        }
    }
}

void Scheduler::scheduleWeightedRoundRobin()
{
    int channelsAssigned[MAX_USERS];
    for (int i = 0; i < NrUsers; i++) {
        NrBlocks[i] = 0;
        channelsAssigned[i] = 0;
    }

    int totalQueued = 0;
    for (int i = 0; i < NrUsers; i++) {
        totalQueued += q[i];
    }
    if (totalQueued == 0) {
        return;
    }

    // WRR este channel-blind (nu are feedback CQI pe subcanale):
    // Aloca utilizatorului i cel mult q[i] canale (deoarece presupune 1 canal = 1 pachet),
    // impartite in runde proportionale cu userWeights[i].
    // Apoi, pe fiecare canal alocat c, transmisia reuseste (1 pachet) doar daca
    // canalul nu este in deep fade (channelCapacity[i][c] == 1).
    int nextChannel = 0;
    bool progress = true;
    while (nextChannel < NrOfChannels && progress) {
        progress = false;

        for (int k = 0; k < NrUsers; k++) {
            int i = (currentRRIndex + k) % NrUsers;
            if (nextChannel >= NrOfChannels) {
                break;
            }

            int neededChannels = q[i] - channelsAssigned[i];
            if (neededChannels > 0) {
                int weight = userWeights[i] > 0 ? userWeights[i] : 1;
                int toAssign = std::min(neededChannels, std::min(weight, NrOfChannels - nextChannel));

                for (int ch = 0; ch < toAssign; ch++) {
                    int c = nextChannel++;
                    channelsAssigned[i]++;
                    totalChannelsAllocated[i]++;

                    int cap = useChannelFading ? channelCapacity[i][c] : 1;
                    if (cap > 0) {
                        NrBlocks[i] += 1;
                    } else {
                        totalFadedChannels++;
                    }
                }
                if (toAssign > 0) {
                    progress = true;
                }
            }
        }
    }

    currentRRIndex = (currentRRIndex + 1) % NrUsers;

    EV << "Scheduler WRR T=" << simTime() << " [Ciclu " << totalCycles << "]: Alocare=[";
    for (int i = 0; i < NrUsers; i++) {
        EV << " U" << i << ":" << NrBlocks[i] << "/" << channelsAssigned[i]
           << "ch (q=" << q[i] << ",w=" << userWeights[i] << ")";
    }
    EV << " ] Canale ramase libere=" << (NrOfChannels - nextChannel) << endl;
}

void Scheduler::scheduleProportionalFair()
{
    for (int i = 0; i < NrUsers; i++) {
        NrBlocks[i] = 0;
    }

    int totalQueued = 0;
    for (int i = 0; i < NrUsers; i++) {
        totalQueued += q[i];
    }

    double alpha = (pfWindow > 1.0) ? (1.0 / pfWindow) : 0.02;
    int channelsUsed = 0;

    if (totalQueued > 0) {
        // OFDMA Weighted Proportional Fair:
        // Pe fiecare canal radio c = 0..NrOfChannels-1, alegem utilizatorul cu pachete in asteptare
        // si canal utilizabil (cap == 1) care maximizeaza:
        //   Metric_{i,c} = w_i * cap / ((1 - alpha) * R_bar_i + alpha * NrBlocks_i)
        // Actualizarea numitorului cu NrBlocks_i deja alocate in TTI-ul curent corespunde
        // maximizarii exacte a utilitatii logaritmice sum_i w_i * ln(R_bar_i(t+1)) si previne
        // acapararea tuturor celor 10 canale de un singur utilizator in acelasi TTI.
        for (int c = 0; c < NrOfChannels; c++) {
            int bestUser = -1;
            double bestMetric = -1.0;
            double bestInstQuality = -1.0;
            bool anyBacklogged = false;

            for (int k = 0; k < NrUsers; k++) {
                int i = (currentRRIndex + k) % NrUsers;
                int needed = q[i] - NrBlocks[i];
                if (needed > 0) {
                    anyBacklogged = true;
                    int cap = useChannelFading ? channelCapacity[i][c] : 1;
                    if (cap > 0) {
                        double weight = useWeightsInPF ? (double)std::max(1, userWeights[i]) : 1.0;
                        double effAvg = (1.0 - alpha) * avgThroughput[i] + alpha * (double)NrBlocks[i];
                        if (effAvg < 1e-4) {
                            effAvg = 1e-4;
                        }
                        double metric = (weight * (double)cap) / effAvg;
                        double qInst = useChannelFading ? instChannelQuality[i][c] : 1.0;

                        if (metric > bestMetric + 1e-12 ||
                            (std::abs(metric - bestMetric) <= 1e-12 && qInst > bestInstQuality)) {
                            bestMetric = metric;
                            bestInstQuality = qInst;
                            bestUser = i;
                        }
                    }
                }
            }

            if (bestUser != -1) {
                NrBlocks[bestUser] += 1;
                totalChannelsAllocated[bestUser]++;
                channelsUsed++;
            } else if (anyBacklogged) {
                // Toti utilizatorii care aveau pachete in coada erau in deep fade pe canalul c
                totalFadedChannels++;
            }
        }
    }

    // Actualizam media mobila exponentiala R_bar[i] la finalul TTI-ului
    for (int i = 0; i < NrUsers; i++) {
        avgThroughput[i] = (1.0 - alpha) * avgThroughput[i] + alpha * (double)NrBlocks[i];
        if (avgThroughput[i] < 1e-4) {
            avgThroughput[i] = 1e-4;
        }
    }

    currentRRIndex = (currentRRIndex + 1) % NrUsers;

    EV << "Scheduler PF T=" << simTime() << " [Ciclu " << totalCycles << "]: Alocare=[";
    for (int i = 0; i < NrUsers; i++) {
        EV << " U" << i << ":" << NrBlocks[i] << "bl (q=" << q[i]
           << ",Rbar=" << avgThroughput[i] << ")";
    }
    EV << " ] Canale ramase libere=" << (NrOfChannels - channelsUsed) << endl;
}

void Scheduler::finish()
{
    double sumX = 0.0;
    double sumX2 = 0.0;
    long totalBlocksAll = 0;
    long totalChannelsAll = 0;
    for (int i = 0; i < NrUsers; i++) {
        double x = (double)totalBlocksAllocated[i];
        sumX += x;
        sumX2 += x * x;
        totalBlocksAll += totalBlocksAllocated[i];
        totalChannelsAll += totalChannelsAllocated[i];
    }
    double jainsIndex = (NrUsers > 0 && sumX2 > 0.0) ? ((sumX * sumX) / (NrUsers * sumX2)) : 0.0;

    recordScalar("totalCycles", (double)totalCycles);
    recordScalar("totalBlocksAllocatedAll", (double)totalBlocksAll);
    recordScalar("totalChannelsAllocatedAll", (double)totalChannelsAll);
    recordScalar("totalFadedChannels", (double)totalFadedChannels);
    recordScalar("jainsFairnessIndex", jainsIndex);
    for (int i = 0; i < NrUsers; i++) {
        recordScalar(("blocksAllocatedUser" + std::to_string(i)).c_str(), (double)totalBlocksAllocated[i]);
        recordScalar(("channelsAllocatedUser" + std::to_string(i)).c_str(), (double)totalChannelsAllocated[i]);
    }

    EV << "=== Scheduler Finish (" << schedulingType << ") ===" << endl;
    EV << "UseChannelFading: " << (useChannelFading ? "true" : "false") << endl;
    EV << "Total cicluri: " << totalCycles
       << ", Canale folosite/incercate: " << totalChannelsAll
       << ", Blocuri livrate: " << totalBlocksAll
       << ", Canale pierdute in fade: " << totalFadedChannels << endl;
    EV << "Jain's Fairness Index: " << jainsIndex << endl;

    std::ofstream outFile("results_scheduler.txt");
    if (outFile.is_open()) {
        outFile << "SchedulingType=" << schedulingType << std::endl;
        outFile << "UseChannelFading=" << (useChannelFading ? "true" : "false") << std::endl;
        outFile << "UseWeightsInPF=" << (useWeightsInPF ? "true" : "false") << std::endl;
        outFile << "TotalCycles=" << totalCycles << std::endl;
        outFile << "TotalChannelsAllocatedAll=" << totalChannelsAll << std::endl;
        outFile << "TotalBlocksAllocatedAll=" << totalBlocksAll << std::endl;
        outFile << "TotalFadedChannels=" << totalFadedChannels << std::endl;
        outFile << "JainsFairnessIndex=" << jainsIndex << std::endl;
        for (int i = 0; i < NrUsers; i++) {
            outFile << "User[" << i << "]: Weight=" << userWeights[i]
                    << ", ProbGoodChannel=" << probGoodChannel[i]
                    << ", TotalChannelsAllocated=" << totalChannelsAllocated[i]
                    << ", TotalBlocksAllocated=" << totalBlocksAllocated[i] << std::endl;
        }
        outFile.close();
    }
}
