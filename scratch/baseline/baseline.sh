#!/bin/bash

cd /home/yuanx/ns-allinone-3.40/ns-3.40 || exit 1

echo "Running ns3"
export NS_LOG="LteUePhy=level_info:LteEnbPhy=level_info" 
./ns3 run scratch/baseline/baseline 2>&1 | tee lte-sionna.log