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
#include <fstream>
#include <algorithm>

Define_Module(Scheduler);

Scheduler::Scheduler()
{
    selfMsg = nullptr;
    NrUsers = 0;
    NrOfChannels = 10;
    currentRRIndex = 0;
    totalCycles = 0;
    schedulingType = "WRR";
    useChannelFading = false;
    pfWindow = 50.0;
    for (int i = 0; i < MAX_USERS; i++) {
        q[i] = 0;
        NrBlocks[i] = 0;
        userWeights[i] = 1;
        totalBlocksAllocated[i] = 0;
        totalChannelsAllocated[i] = 0;
        avgChannelQuality[i] = 1.0;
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

    if (hasPar("channelsCount")) {
        NrOfChannels = par("channelsCount").intValue();
    } else {
        NrOfChannels = 10;
    }
    if (NrOfChannels > MAX_CHANNELS) {
        throw cRuntimeError("Scheduler suporta cel mult %d canale, channelsCount=%d", MAX_CHANNELS, NrOfChannels);
    }

    schedulingType = hasPar("schedulingType") ? par("schedulingType").stdstringValue() : "WRR";
    useChannelFading = hasPar("useChannelFading") ? par("useChannelFading").boolValue() : false;
    pfWindow = hasPar("pfWindow") ? par("pfWindow").doubleValue() : 50.0;

    if (schedulingType != "WRR" && schedulingType != "PF") {
        throw cRuntimeError("schedulingType invalid: '%s' (foloseste 'WRR' sau 'PF')", schedulingType.c_str());
    }

    // Proportional Fair necesita canal radio cu calitate variabila pentru a nu degenera intr-un RR simplu
    if (schedulingType == "PF" && !useChannelFading) {
        useChannelFading = true;
    }

    // Initializam ponderile/prioritatile utilizatorilor (WRR)
    // Exemplu: User 0 (prioritate 3), User 1 (prioritate 2), User 2 (prioritate 1)
    if (NrUsers >= 3) {
        userWeights[0] = 3;
        userWeights[1] = 2;
        userWeights[2] = 1;
    }
    for (int i = 3; i < NrUsers; i++) {
        userWeights[i] = 1;
    }

    // Initializam calitatea medie a semnalului radio per utilizator (distante diferite fata de antena)
    // User 0: aproape de antena (semnal bun), User 1: distanta medie, User 2: marginea celulei (semnal slab)
    if (NrUsers >= 3) {
        avgChannelQuality[0] = 1.5;
        avgChannelQuality[1] = 1.0;
        avgChannelQuality[2] = 0.6;
    }
    for (int i = 3; i < NrUsers; i++) {
        avgChannelQuality[i] = 1.0;
    }

    for (int i = 0; i < MAX_USERS; i++) {
        q[i] = 0;
        NrBlocks[i] = 0;
        totalBlocksAllocated[i] = 0;
        totalChannelsAllocated[i] = 0;
        avgThroughput[i] = 1.0;
    }

    currentRRIndex = 0;
    totalCycles = 0;

    EV << "Scheduler Initializat: Type=" << schedulingType
       << ", useChannelFading=" << (useChannelFading ? "true" : "false")
       << ", NrUsers=" << NrUsers
       << ", NrOfChannels=" << NrOfChannels
       << ", schedulingPeriod=" << par("schedulingPeriod").doubleValue() << "s" << endl;
    for (int i = 0; i < NrUsers; i++) {
        EV << "  User[" << i << "] Pondere=" << userWeights[i]
           << ", AvgChannelQuality=" << avgChannelQuality[i] << endl;
    }

    selfMsg = new cMessage("selfMsg");
    scheduleAt(simTime(), selfMsg);
}

void Scheduler::handleMessage(cMessage *msg)
{
    // 1. Daca mesajul este o actualizare de stare a cozii (rxInfo de la user i)
    for (int i = 0; i < NrUsers; i++) {
        if (msg->arrivedOn("rxInfo", i)) {
            q[i] = (int)msg->par("ql_info").longValue();
            EV << "Scheduler Update: q[" << i << "] = " << q[i] << " la T=" << simTime() << endl;
            delete msg;
            return;
        }
    }

    // 2. Daca mesajul este timer-ul periodic de scheduling
    if (msg == selfMsg) {
        totalCycles++;

        // Generam conditiile instantanee ale canalelor radio (fading) daca este activat
        if (useChannelFading) {
            generateChannelRates();
        }

        // Rulam algoritmul de scheduling selectat
        if (schedulingType == "PF") {
            scheduleProportionalFair();
        } else {
            scheduleWeightedRoundRobin();
        }

        // Trimitem comenzile de alocare catre utilizatori
        for (int i = 0; i < NrUsers; i++) {
            if (NrBlocks[i] > 0) {
                // Actualizam estimarea interna a lungimii cozii
                q[i] = std::max(0, q[i] - NrBlocks[i]);
                totalBlocksAllocated[i] += NrBlocks[i];

                cMessage *cmd = new cMessage("cmd");
                cmd->addPar("nrBlocks");
                cmd->par("nrBlocks").setLongValue(NrBlocks[i]);
                send(cmd, "txScheduling", i);
            }
        }

        // Reprogramam ceasul la pas fix (schedulingPeriod)
        scheduleAt(simTime() + par("schedulingPeriod").doubleValue(), selfMsg);
    }
}

void Scheduler::generateChannelRates()
{
    // Model Rayleigh fading per utilizator si per canal:
    // calitatea instantanee = avgChannelQuality[i] * Exp(1)
    // Mapare simplificata AMC (CQI -> pachete transmisibile pe un canal radio):
    //   < 0.35  -> 0 pachete (deep fade / canal inutilizabil)
    //   < 1.10  -> 1 pachet  (QPSK)
    //   < 2.20  -> 2 pachete (16-QAM)
    //   >= 2.20 -> 3 pachete (64-QAM)
    for (int i = 0; i < NrUsers; i++) {
        for (int c = 0; c < NrOfChannels; c++) {
            double qInst = avgChannelQuality[i] * exponential(1.0);
            instChannelQuality[i][c] = qInst;

            if (qInst < 0.35) {
                channelCapacity[i][c] = 0;
            } else if (qInst < 1.10) {
                channelCapacity[i][c] = 1;
            } else if (qInst < 2.20) {
                channelCapacity[i][c] = 2;
            } else {
                channelCapacity[i][c] = 3;
            }
        }
    }
}

void Scheduler::scheduleWeightedRoundRobin()
{
    // Resetam alocarea pentru ciclul curent
    for (int i = 0; i < NrUsers; i++) {
        NrBlocks[i] = 0;
    }

    int channelsRemaining = NrOfChannels;

    // Verificam daca exista cerere in cozi
    int totalQueued = 0;
    for (int i = 0; i < NrUsers; i++) {
        totalQueued += q[i];
    }

    if (totalQueued == 0) {
        return; // Nu avem pachete de servit
    }

    if (!useChannelFading) {
        // Weighted Round Robin Oportunist (comportament original, 1 canal = 1 pachet):
        // In fiecare runda, utilizatorii primesc blocuri proportional cu userWeights[i],
        // limitat de cererea lor (q[i] - NrBlocks[i]) si de canalele ramase.
        // Daca un utilizator cere mai putin sau si-a golit coada, blocurile ramase sunt
        // redistribuite oportunist catre ceilalti utilizatori pana la epuizarea celor 10 canale.
        bool progress = true;
        while (channelsRemaining > 0 && progress) {
            progress = false;

            for (int k = 0; k < NrUsers; k++) {
                int i = (currentRRIndex + k) % NrUsers;

                if (channelsRemaining == 0) {
                    break;
                }

                int needed = q[i] - NrBlocks[i];
                if (needed > 0) {
                    int weight = userWeights[i] > 0 ? userWeights[i] : 1;
                    int toAllocate = std::min(needed, std::min(weight, channelsRemaining));

                    if (toAllocate > 0) {
                        NrBlocks[i] += toAllocate;
                        totalChannelsAllocated[i] += toAllocate;
                        channelsRemaining -= toAllocate;
                        progress = true;
                    }
                }
            }
        }
    } else {
        // Aceeasi logica WRR (blind la calitatea semnalului), rulata peste canale cu fading
        // pentru o comparatie directa si corecta cu Proportional Fair.
        int nextChannel = 0;
        bool progress = true;
        while (nextChannel < NrOfChannels && progress) {
            progress = false;

            for (int k = 0; k < NrUsers; k++) {
                int i = (currentRRIndex + k) % NrUsers;

                if (nextChannel >= NrOfChannels) {
                    break;
                }

                int weight = userWeights[i] > 0 ? userWeights[i] : 1;
                for (int ch = 0; ch < weight && nextChannel < NrOfChannels && (q[i] - NrBlocks[i]) > 0; ch++) {
                    int c = nextChannel++;
                    totalChannelsAllocated[i]++;
                    int cap = channelCapacity[i][c];
                    int sent = std::min(q[i] - NrBlocks[i], cap);
                    NrBlocks[i] += sent;
                    progress = true;
                }
            }
        }
        channelsRemaining = NrOfChannels - nextChannel;
    }

    // Rotim indexul Round Robin pentru urmatorul ciclu pentru a asigura echitate in timp
    currentRRIndex = (currentRRIndex + 1) % NrUsers;

    EV << "Scheduler WRR T=" << simTime() << " [Ciclu " << totalCycles << "]: Alocare=[";
    for (int i = 0; i < NrUsers; i++) {
        EV << " U" << i << ":" << NrBlocks[i] << "bl (q=" << q[i] << ",w=" << userWeights[i] << ")";
    }
    EV << " ] Canale ramase libere=" << channelsRemaining << endl;
}

void Scheduler::scheduleProportionalFair()
{
    // Resetam alocarea pentru ciclul curent
    for (int i = 0; i < NrUsers; i++) {
        NrBlocks[i] = 0;
    }

    int totalQueued = 0;
    for (int i = 0; i < NrUsers; i++) {
        totalQueued += q[i];
    }

    int channelsUsed = 0;

    if (totalQueued > 0) {
        // Proportional Fair pe fiecare canal radio:
        // Alege utilizatorul activ care maximizeaza R_i,c(t) / R_bar_i(t)
        for (int c = 0; c < NrOfChannels; c++) {
            int bestUser = -1;
            double bestMetric = -1.0;
            double bestInstQuality = -1.0;

            for (int i = 0; i < NrUsers; i++) {
                int needed = q[i] - NrBlocks[i];
                int cap = channelCapacity[i][c];
                if (needed > 0 && cap > 0) {
                    double effRate = (double)std::min(needed, cap);
                    double denom = avgThroughput[i] > 1e-3 ? avgThroughput[i] : 1e-3;
                    double metric = effRate / denom;

                    if (metric > bestMetric ||
                        (metric == bestMetric && instChannelQuality[i][c] > bestInstQuality)) {
                        bestMetric = metric;
                        bestInstQuality = instChannelQuality[i][c];
                        bestUser = i;
                    }
                }
            }

            if (bestUser != -1) {
                int needed = q[bestUser] - NrBlocks[bestUser];
                int sent = std::min(needed, channelCapacity[bestUser][c]);
                NrBlocks[bestUser] += sent;
                totalChannelsAllocated[bestUser]++;
                channelsUsed++;
            }
        }
    }

    // Actualizam media mobila exponentiala R_bar[i] pentru fiecare utilizator
    double alpha = (pfWindow > 1.0) ? (1.0 / pfWindow) : 0.02;
    for (int i = 0; i < NrUsers; i++) {
        avgThroughput[i] = (1.0 - alpha) * avgThroughput[i] + alpha * (double)NrBlocks[i];
        if (avgThroughput[i] < 1e-3) {
            avgThroughput[i] = 1e-3;
        }
    }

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
    for (int i = 0; i < NrUsers; i++) {
        double x = (double)totalBlocksAllocated[i];
        sumX += x;
        sumX2 += x * x;
        totalBlocksAll += totalBlocksAllocated[i];
    }
    double jainsIndex = (NrUsers > 0 && sumX2 > 0.0) ? ((sumX * sumX) / (NrUsers * sumX2)) : 0.0;

    EV << "=== Scheduler Finish (" << schedulingType << ") ===" << endl;
    EV << "UseChannelFading: " << (useChannelFading ? "true" : "false") << endl;
    EV << "Total cicluri de scheduling executate: " << totalCycles << endl;
    EV << "Total blocuri (pachete) alocate tuturor utilizatorilor: " << totalBlocksAll << endl;
    EV << "Jain's Fairness Index: " << jainsIndex << endl;
    for (int i = 0; i < NrUsers; i++) {
        EV << "User[" << i << "] (Pondere " << userWeights[i]
           << ", AvgChanQ=" << avgChannelQuality[i] << "): canale alocate = "
           << totalChannelsAllocated[i] << ", total blocuri alocate = "
           << totalBlocksAllocated[i] << endl;
    }

    // Salvam rezultatele intr-un fisier
    std::ofstream outFile("results_scheduler.txt");
    if (outFile.is_open()) {
        outFile << "SchedulingType=" << schedulingType << std::endl;
        outFile << "UseChannelFading=" << (useChannelFading ? "true" : "false") << std::endl;
        outFile << "TotalCycles=" << totalCycles << std::endl;
        outFile << "TotalBlocksAllocatedAll=" << totalBlocksAll << std::endl;
        outFile << "JainsFairnessIndex=" << jainsIndex << std::endl;
        for (int i = 0; i < NrUsers; i++) {
            outFile << "User[" << i << "]: Weight=" << userWeights[i]
                    << ", AvgChannelQuality=" << avgChannelQuality[i]
                    << ", TotalChannelsAllocated=" << totalChannelsAllocated[i]
                    << ", TotalBlocksAllocated=" << totalBlocksAllocated[i] << std::endl;
        }
        outFile.close();
    }
}
