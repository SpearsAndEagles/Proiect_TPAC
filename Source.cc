// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public License
// along with this program.  If not, see http://www.gnu.org/licenses/.
//

#include "Source.h"
#include <fstream>

Define_Module(Source);

Source::Source()
{
    sendMessageEvent = nullptr;
    sendingTime = 0.0;
    maxSimTime = 0;
    numSentPackets = 0;
}

Source::~Source()
{
    cancelAndDelete(sendMessageEvent);
}

void Source::initialize()
{
    int nrUsers = 3;
    cModule *parentNet = getParentModule()->getParentModule();
    if (parentNet && parentNet->hasPar("usersCount"))
    {
        nrUsers = parentNet->par("usersCount").intValue();
    }

    double netwload = par("netwload").doubleValue();
    double schedulingCycle = 0.001;
    int nr_of_channels = 10;
    int nrPackets = 1;
    int packetLength = 1;

    sendingTime = (nrUsers * nrPackets * packetLength * schedulingCycle) / (netwload * nr_of_channels);

    maxSimTime = par("maxSimTime").doubleValueInUnit("s");

    numSentPackets = 0;

    int userIndex = getParentModule()->getIndex();
    EV << "Source User[" << userIndex << "]: Initializat."
       << " nrUsers=" << nrUsers
       << ", NL=" << netwload
       << ", sendingTime=" << sendingTime << "s (" << (sendingTime * 1000.0) << " ms)"
       << ", maxSimTime=" << maxSimTime << "s" << endl;

    sendMessageEvent = new cMessage("sendMessageEvent");
    scheduleAt(simTime(), sendMessageEvent);
}

void Source::handleMessage(cMessage *msg)
{
    ASSERT(msg == sendMessageEvent);

    if (simTime() >= maxSimTime)
    {
        int userIndex = getParentModule()->getIndex();
        EV << "Source User[" << userIndex << "]: Timpul de simulare curent ("
           << simTime() << "s) >= maxSimTime (" << maxSimTime << "s). Oprim simularea." << endl;
        endSimulation();
        return;
    }

    cMessage *job = new cMessage("job");
    send(job, "txPackets");
    numSentPackets++;

    scheduleAt(simTime() + exponential(sendingTime), sendMessageEvent);
}

void Source::finish()
{
    int userIndex = getParentModule()->getIndex();
    recordScalar("packetsGenerated", (double)numSentPackets);
    EV << "=== Source User[" << userIndex << "] Finish ===" << endl;
    EV << "Total pachete generate: " << numSentPackets << endl;
    EV << "Timp final simulare: " << simTime() << " s" << endl;
    EV << "sendingTime utilizat: " << sendingTime << " s (" << (sendingTime * 1000.0) << " ms)" << endl;

    std::ofstream outFile("results_source.txt", std::ios::app);
    if (outFile.is_open())
    {
        outFile << "User[" << userIndex << "]: "
                << "PacketsGenerated=" << numSentPackets << ", "
                << "SimTime=" << simTime() << ", "
                << "sendingTime=" << sendingTime << "s" << std::endl;
        outFile.close();
    }
}
