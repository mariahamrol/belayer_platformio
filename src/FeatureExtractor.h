#pragma once
#include "Protocol.h"
class FeatureExtractor{
public:
 bool calibrated()const;
 bool convert(const Proto::WireSample &sample,float out[8])const;
};
