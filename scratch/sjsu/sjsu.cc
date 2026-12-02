#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/lte-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/spectrum-module.h"

#include "ns3/sionna-helper.h"
#include "ns3/sionna-mobility-model.h"
#include "ns3/sionna-propagation-cache.h"
#include "ns3/sionna-propagation-delay-model.h"
#include "ns3/sionna-propagation-loss-model.h"
#include "ns3/sionna-spectrum-propagation-loss-model.h"

#include <fstream>
#include <iostream>

using namespace ns3;

int
main(int argc, char* argv[])
{
    std::string environment = "sjsu/sjsu.xml";
    double simulationTime = 20.0;
    double carrierFrequency = 2600;
    uint32_t lteBandwidthRb = 100;
    bool enableCaching = true;

    CommandLine cmd(__FILE__);
    cmd.AddValue("environment", "Sionna XML scene", environment);
    cmd.AddValue("simulationTime", "Simulation duration in seconds", simulationTime);
    cmd.AddValue("carrierFrequency", "LTE carrier frequency in MHz",
                 carrierFrequency);
    cmd.AddValue("lteBandwidthRb", "LTE bandwidth in resource blocks",
                 lteBandwidthRb);
    cmd.AddValue("enableCaching", "Enable Sionna propagation caching",
                 enableCaching);
    cmd.Parse(argc, argv);

    std::cout << "LTE + Sionna ray-tracing simulation\n";
    std::cout << "Environment: " << environment << "\n";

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
     * Configure Sionna.
     */
    SionnaHelper sionnaHelper(environment, "tcp://localhost:5555");

    Ptr<SionnaPropagationCache> propagationCache =
        CreateObject<SionnaPropagationCache>();

    propagationCache->SetSionnaHelper(sionnaHelper);
    propagationCache->SetCaching(enableCaching);

    /*
     * Mobility configuration.
     */
    MobilityHelper enbMobility;
    enbMobility.SetMobilityModel("ns3::SionnaMobilityModel");
    enbMobility.Install(enbNodes);

    MobilityHelper ueMobility;
    ueMobility.SetMobilityModel(
        "ns3::SionnaMobilityModel",
        "Model",
        EnumValue(SionnaMobilityModel::MODEL_RANDOM_WALK),
        //EnumValue(SionnaMobilityModel::MODEL_CONSTANT_POSITION),
        "Speed",
        StringValue("ns3::ConstantRandomVariable[Constant=1]"),
        "Wall",
        BooleanValue(true));
    ueMobility.Install(ueNodes);

    Ptr<SionnaMobilityModel> enbPosition =
        enbNodes.Get(0)->GetObject<SionnaMobilityModel>();

    Ptr<SionnaMobilityModel> uePosition =
        ueNodes.Get(0)->GetObject<SionnaMobilityModel>();

    enbPosition->SetPosition(Vector(465.0, -370.0, 30.0)); 
    uePosition->SetPosition(Vector(25.0, -6.0, 1.5));
    
        /*
    enbPosition->SetPosition(Vector(100.0, 0.0, 10.0));
    uePosition->SetPosition(Vector(0.0, 0.0, 1.5));
    */

    Ptr<LteHelper> lteHelper = CreateObject<LteHelper>();

    Ptr<PointToPointEpcHelper> epcHelper =
        CreateObject<PointToPointEpcHelper>();

    lteHelper->SetEpcHelper(epcHelper);

    /*
     * ns-3.40 creates the LTE channels internally.  Select the channel
     * implementation before installing LTE devices; the Sionna models are
     * attached to the created channels below.
     */
    lteHelper->SetSpectrumChannelType(
        "ns3::MultiModelSpectrumChannel");

    /*
     * Configure LTE bandwidth.
     * 100 resource blocks corresponds approximately to 20 MHz LTE bandwidth.
     */

     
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

    /*
     * Install LTE devices.
     */
     std::cout << "LTE bandwidth RBs: "
          << lteBandwidthRb << std::endl;
    NetDeviceContainer enbDevices =
        lteHelper->InstallEnbDevice(enbNodes);

    NetDeviceContainer ueDevices =
        lteHelper->InstallUeDevice(ueNodes);

    /*
     * Attach the Sionna propagation models to both LTE channels.
     * These accessors are part of the ns-3 LTE helper API.
     */
auto configureSionnaChannel =
    [&](Ptr<SpectrumChannel> channel)
{
    Ptr<MultiModelSpectrumChannel> multiModelChannel =
        DynamicCast<MultiModelSpectrumChannel>(channel);

    NS_ABORT_MSG_IF(
        multiModelChannel == nullptr,
        "LTE channel is not a MultiModelSpectrumChannel");

    Ptr<SionnaSpectrumPropagationLossModel> spectrumLossModel =
        CreateObject<SionnaSpectrumPropagationLossModel>();

    spectrumLossModel->SetPropagationCache(propagationCache);

    multiModelChannel->AddSpectrumPropagationLossModel(
        spectrumLossModel);

    Ptr<SionnaPropagationDelayModel> delayModel =
        CreateObject<SionnaPropagationDelayModel>();

    delayModel->SetPropagationCache(propagationCache);
    channel->SetPropagationDelayModel(delayModel);
};

    configureSionnaChannel(lteHelper->GetDownlinkSpectrumChannel());
    configureSionnaChannel(lteHelper->GetUplinkSpectrumChannel());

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
     * Configure Sionna.
     *
     * LTE uses:
     *   - 20 MHz bandwidth
     *   - 2048-point FFT
     *   - 15 kHz subcarrier spacing
     */
    uint32_t sionnaBandwidthMHz = 20;
    uint32_t sionnaFftSize = 2048;
    uint32_t subcarrierSpacingHz = 15000;
    uint32_t minimumCoherenceTimeMs = 10;

    sionnaHelper.Configure(
        carrierFrequency,
        sionnaBandwidthMHz,
        sionnaFftSize,
        subcarrierSpacingHz,
        minimumCoherenceTimeMs);

    sionnaHelper.SetMode(SionnaHelper::MODE_P2P);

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

    /*
     * Start Sionna server connection.
     */
    sionnaHelper.Start();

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

    propagationCache->PrintStats();

    sionnaHelper.Destroy();

    std::cout << "\nResults written to:\n";
    std::cout << "  lte-sionna-results.csv\n";
    std::cout << "  lte-sionna-flowmon.xml\n";

    return 0;
}
