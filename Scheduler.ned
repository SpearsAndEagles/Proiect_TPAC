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

//
// TODO auto-generated module
//
simple Scheduler
{
    parameters:
        double schedulingPeriod @unit(ms) = default(1 ms);
        int channelsCount = default(10);
        int gateSize;
        string schedulingType = default("WRR"); // "WRR" sau "PF"
        bool useChannelFading = default(false); // false = canal ideal (1 pkt/ch); true = Rayleigh fading (0 sau 1 pkt/ch)
        bool useWeightsInPF = default(true);    // true = Weighted PF (foloseste ponderile userWeights); false = PF neponderat
        double pfWindow = default(50.0);        // fereastra de mediere (tc) pentru Proportional Fair
        int weightUser0 = default(3);
        int weightUser1 = default(2);
        int weightUser2 = default(1);
        double probGoodUser0 = default(0.75);   // probabilitatea ca un canal radio sa nu fie in deep fade pt User 0
        double probGoodUser1 = default(0.75);   // probabilitatea ca un canal radio sa nu fie in deep fade pt User 1
        double probGoodUser2 = default(0.75);   // probabilitatea ca un canal radio sa nu fie in deep fade pt User 2
        //@display("i=block/dispatch");

    gates:
        output txScheduling[gateSize];
        input rxInfo[gateSize];
}
