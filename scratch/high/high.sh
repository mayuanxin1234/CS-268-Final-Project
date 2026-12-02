#!/bin/bash

cd /home/yuanx/ns-allinone-3.40/ns-3.40 || exit 1

echo "Running ns3"
export NS_LOG="LteUeRrc=level_info:LteEnbRrc=level_info:LteUePhy=level_info:LteEnbPhy=level_info:SionnaSpectrumPropagationLossModel=level_all" 
./ns3 run scratch/high/high 2>&1 | tee lte-sionna.log