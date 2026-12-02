#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/lte-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/propagation-module.h"
#include "ns3/spectrum-module.h"

#include <fstream>
#include <iostream>

using namespace ns3;

int
main(int argc, char* argv[])
{
    double simulationTime = 20.0;
    uint32_t lteBandwidthRb = 100;
    CommandLine cmd(__FILE__);
    cmd.AddValue("simulationTime", "Simulation duration in seconds", simulationTime);
    cmd.AddValue("lteBandwidthRb", "LTE bandwidth in resource blocks",
                 lteBandwidthRb);
    cmd.Parse(argc, argv);

    std::cout << "LTE + conventional ns-3 propagation-loss simulation\n";

    /*
     * Create nodes:
     *   - one LTE eNodeB
     *   - one mobile LTE UE
     *   - one remote Internet host
     */
    NodeContainer enbNodes;
    enbNodes.Create(1);

    NodeContainer ueNodes;
    ueNodes.Create(1);

    NodeContainer remoteHostNodes;
    remoteHostNodes.Create(1);
    

    /*
     * Standard ns-3 mobility configuration.
     */
    MobilityHelper enbMobility;
    enbMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    enbMobility.Install(enbNodes);

    MobilityHelper ueMobility;
    ueMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    ueMobility.Install(ueNodes);

    Ptr<ConstantPositionMobilityModel> enbPosition =
        enbNodes.Get(0)->GetObject<ConstantPositionMobilityModel>();

    Ptr<ConstantPositionMobilityModel> uePosition =
        ueNodes.Get(0)->GetObject<ConstantPositionMobilityModel>();

    enbPosition->SetPosition(Vector(465.0, -370.0, 30.0)); 
    uePosition->SetPosition(Vector(25.0, -6.0, 1.5));

    Ptr<FriisPropagationLossModel> debugLossModel =
    CreateObject<FriisPropagationLossModel>();

debugLossModel->SetAttribute(
    "Frequency",
    DoubleValue(2.6e9));

debugLossModel->SetAttribute(
    "SystemLoss",
    DoubleValue(1.0));

debugLossModel->SetAttribute(
    "MinLoss",
    DoubleValue(0.0));

double txPowerDbm = 46.0;

double rxPowerDbm =
    debugLossModel->CalcRxPower(
        txPowerDbm,
        enbPosition,
        uePosition);

double widebandLossDb =
    txPowerDbm - rxPowerDbm;

std::cout << "Distance: "
          << enbPosition->GetDistanceFrom(uePosition)
          << " m\n";

std::cout << "Friis wideband path loss: "
          << widebandLossDb
          << " dB\n";

std::cout << "Estimated received power: "
          << rxPowerDbm
          << " dBm\n";
    Ptr<LteHelper> lteHelper = CreateObject<LteHelper>();

    Ptr<PointToPointEpcHelper> epcHelper =
        CreateObject<PointToPointEpcHelper>();

    lteHelper->SetEpcHelper(epcHelper);

    /*
     * ns-3.40 creates the LTE channels internally.  Select the channel
     * implementation before installing LTE devices; the conventional
     * ns-3 loss model is attached to the created channels below.
     */
    lteHelper->SetSpectrumChannelType(
        "ns3::MultiModelSpectrumChannel");

    /* 100 resource blocks corresponds approximately to 20 MHz LTE bandwidth. */

     
    lteHelper->SetEnbDeviceAttribute(
        "DlBandwidth",
        UintegerValue(lteBandwidthRb));

    lteHelper->SetEnbDeviceAttribute(
        "UlBandwidth",
        UintegerValue(lteBandwidthRb));


    lteHelper->SetSchedulerType("ns3::PfFfMacScheduler");
    
    Config::SetDefault(
    "ns3::LteEnbPhy::TxPower",
    DoubleValue(46.0));

    lteHelper->SetSpectrumChannelType(
    "ns3::MultiModelSpectrumChannel");

lteHelper->SetPathlossModelType(
    FriisPropagationLossModel::GetTypeId());

lteHelper->SetPathlossModelAttribute(
    "Frequency",
    DoubleValue(2.6e9));

lteHelper->SetPathlossModelAttribute(
    "SystemLoss",
    DoubleValue(1.0));

lteHelper->SetPathlossModelAttribute(
    "MinLoss",
    DoubleValue(0.0));

    /*
     * Install LTE devices.
     */
    NetDeviceContainer enbDevices =
        lteHelper->InstallEnbDevice(enbNodes);

    NetDeviceContainer ueDevices =
        lteHelper->InstallUeDevice(ueNodes);


    /*
     * Install Internet stacks.
     */
    InternetStackHelper internet;
    internet.Install(ueNodes);
    internet.Install(remoteHostNodes);

    /*
     * Connect the EPC PGW to the remote host.
     */
    Ptr<Node> pgw = epcHelper->GetPgwNode();

    PointToPointHelper p2p;
    p2p.SetDeviceAttribute(
        "DataRate",
        StringValue("100Gb/s"));

    p2p.SetChannelAttribute(
        "Delay",
        TimeValue(MilliSeconds(1)));

    NetDeviceContainer internetDevices =
        p2p.Install(pgw, remoteHostNodes.Get(0));

    Ipv4AddressHelper internetIp;
    internetIp.SetBase(
        "1.0.0.0",
        "255.0.0.0");

    Ipv4InterfaceContainer internetInterfaces =
        internetIp.Assign(internetDevices);

    /*
     * Configure a route from the remote host to LTE UEs.
     */
    Ipv4StaticRoutingHelper ipv4RoutingHelper;

    Ptr<Ipv4StaticRouting> remoteHostStaticRouting =
        ipv4RoutingHelper.GetStaticRouting(
            remoteHostNodes.Get(0)->GetObject<Ipv4>());

    remoteHostStaticRouting->AddNetworkRouteTo(
        Ipv4Address("7.0.0.0"),
        Ipv4Mask("255.0.0.0"),
        1);

    /*
     * Assign UE IP address and attach UE to eNodeB.
     */
    Ipv4InterfaceContainer ueIpInterfaces =
        epcHelper->AssignUeIpv4Address(ueDevices);

    lteHelper->Attach(ueDevices, enbDevices.Get(0));

    /*
     * UDP sink on the UE.
     */
    uint16_t port = 9000;

    PacketSinkHelper sinkHelper(
        "ns3::UdpSocketFactory",
        InetSocketAddress(Ipv4Address::GetAny(), port));

    ApplicationContainer sinkApps =
        sinkHelper.Install(ueNodes.Get(0));

    sinkApps.Start(Seconds(0.5));
    sinkApps.Stop(Seconds(simulationTime));

    /*
     * UDP client on the remote host.
     */
    UdpClientHelper client(
        ueIpInterfaces.GetAddress(0),
        port);

    client.SetAttribute(
        "MaxPackets",
        UintegerValue(1000000));

    client.SetAttribute(
        "Interval",
        TimeValue(MilliSeconds(10)));

    client.SetAttribute(
        "PacketSize",
        UintegerValue(1024));

    ApplicationContainer clientApps =
        client.Install(remoteHostNodes.Get(0));

    clientApps.Start(Seconds(2.0));
    clientApps.Stop(Seconds(simulationTime));

    /*
     * FlowMonitor records:
     *   - transmitted packets
     *   - received packets
     *   - received bytes
     *   - end-to-end delay
     */
    FlowMonitorHelper flowMonitorHelper;
    Ptr<FlowMonitor> flowMonitor =
        flowMonitorHelper.InstallAll();

    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    /*
     * Calculate throughput, PDR, and latency.
     */
    flowMonitor->CheckForLostPackets();

    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(
            flowMonitorHelper.GetClassifier());

    std::ofstream results("lte-sionna-results.csv");

    results << "flowId,source,destination,txPackets,rxPackets,"
            << "pdr,throughputMbps,averageLatencyMs\n";

    auto stats = flowMonitor->GetFlowStats();

    for (const auto& flow : stats)
    {
        FlowId flowId = flow.first;
        const FlowMonitor::FlowStats& flowStats = flow.second;

        Ipv4FlowClassifier::FiveTuple tuple =
            classifier->FindFlow(flowId);

        double pdr = 0.0;
        double throughputMbps = 0.0;
        double averageLatencyMs = 0.0;

        if (flowStats.txPackets > 0)
        {
            pdr = static_cast<double>(flowStats.rxPackets) /
                  static_cast<double>(flowStats.txPackets);
        }

        if (simulationTime > 0.0)
        {
            throughputMbps =
                static_cast<double>(flowStats.rxBytes) * 8.0 /
                simulationTime / 1000000.0;
        }

        if (flowStats.rxPackets > 0)
        {
            averageLatencyMs =
                flowStats.delaySum.GetSeconds() /
                static_cast<double>(flowStats.rxPackets) *
                1000.0;
        }

        std::cout << "\nFlow " << flowId << "\n";
        std::cout << "  Source: " << tuple.sourceAddress << "\n";
        std::cout << "  Destination: " << tuple.destinationAddress << "\n";
        std::cout << "  TX packets: " << flowStats.txPackets << "\n";
        std::cout << "  RX packets: " << flowStats.rxPackets << "\n";
        std::cout << "  PDR: " << pdr * 100.0 << "%\n";
        std::cout << "  Throughput: " << throughputMbps << " Mbps\n";
        std::cout << "  Average latency: "
                  << averageLatencyMs << " ms\n";

        results << flowId << ","
                << tuple.sourceAddress << ","
                << tuple.destinationAddress << ","
                << flowStats.txPackets << ","
                << flowStats.rxPackets << ","
                << pdr << ","
                << throughputMbps << ","
                << averageLatencyMs << "\n";
    }

    results.close();

    flowMonitor->SerializeToXmlFile(
        "lte-sionna-flowmon.xml",
        true,
        true);

    Simulator::Destroy();

    std::cout << "\nResults written to:\n";
    std::cout << "  lte-sionna-results.csv\n";
    std::cout << "  lte-sionna-flowmon.xml\n";

    return 0;
}
