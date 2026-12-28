#include "FeatureExtractor.h"
#include "Config.h"
#include <math.h>
bool FeatureExtractor::calibrated()const{
 return isfinite(Config::LOAD_COUNTS_PER_N)&&Config::LOAD_COUNTS_PER_N>0.0f&&
        isfinite(Config::PRESSURE_REFERENCE_PA)&&Config::PRESSURE_REFERENCE_PA>30000.0f&&
        (Config::LOAD_DIRECTION==1.0f||Config::LOAD_DIRECTION==-1.0f);
}
bool FeatureExtractor::convert(const Proto::WireSample &s,float out[8])const{
 if(!calibrated())return false;
 constexpr uint8_t needed=Proto::StatusBits::LOAD_OK|Proto::StatusBits::IMU_OK|Proto::StatusBits::BARO_OK;
 if((s.status&needed)!=needed||!isfinite(s.pressure_pa)||s.pressure_pa<=0.0f)return false;
 // Dokladnie 8 kanalow z EI_CLASSIFIER_FUSION_AXES_STRING
 out[0]=s.ax/Proto::ACCEL_LSB_PER_MS2;
 out[1]=s.ay/Proto::ACCEL_LSB_PER_MS2;
 out[2]=s.az/Proto::ACCEL_LSB_PER_MS2;
 out[3]=s.gx/Proto::GYRO_LSB_PER_DPS;
 out[4]=s.gy/Proto::GYRO_LSB_PER_DPS;
 out[5]=s.gz/Proto::GYRO_LSB_PER_DPS;
 out[6]=(float)((int64_t)s.load_raw-(int64_t)Config::LOAD_TARE_RAW) /
          Config::LOAD_COUNTS_PER_N * Config::LOAD_DIRECTION;
 // Przyblizenie barometryczne. ZWERYFIKUJ wzor uzyty w treningu!
 out[7]=44330.0f*(1.0f-powf(s.pressure_pa/Config::PRESSURE_REFERENCE_PA,0.19029495f));
 for(int i=0;i<8;i++)if(!isfinite(out[i]))return false;
 return true;
}
