#include "EventDetector.h"
#include "Config.h"
#include <Arduino.h>
#include <string.h>
#include <Climbing-Events-Detection_inferencing_1500ms_train_window.h>
static_assert(
    EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == EventDetector::AXES,
    "Nieprawidlowa liczba kanalow"
);

static_assert(
    EI_CLASSIFIER_RAW_SAMPLE_COUNT == EventDetector::WINDOW,
    "Nieprawidlowa liczba probek"
);

static_assert(
    EI_CLASSIFIER_INTERVAL_MS == 50,
    "Model wymaga 20 Hz"
);
EventDetector* EventDetector::active_=nullptr;
void EventDetector::reset(){next_=0;count_=0;samplesSinceInference_=0;}
void EventDetector::addSample(const float sample[8]){
 memcpy(ring_[next_],sample,AXES*sizeof(float));next_=(next_+1)%WINDOW;
 if(count_<WINDOW)++count_;
 ++samplesSinceInference_;
}
bool EventDetector::shouldClassify()const{
 return ready() && (count_==WINDOW && samplesSinceInference_>=Config::AI_STEP_SAMPLES);
}
int EventDetector::getData(size_t offset,size_t length,float* out){
 if(!active_||offset+length>WINDOW*AXES)return -1;
 memcpy(out,active_->linear_+offset,length*sizeof(float));return 0;
}
static ClimbingEvent fromLabel(const char* label){
 if(!strcmp(label,"climbing"))return ClimbingEvent::Climbing;
 if(!strcmp(label,"block"))return ClimbingEvent::Block;
 if(!strcmp(label,"clip"))return ClimbingEvent::Clip;
 if(!strcmp(label,"fall"))return ClimbingEvent::Fall;
 if(!strcmp(label,"shortRope"))return ClimbingEvent::ShortRope;
 return ClimbingEvent::Unknown;
}
bool EventDetector::classify(ClimbingEvent& event,float& confidence,uint32_t& durationMs){
 if(!shouldClassify())return false;
 samplesSinceInference_=0;
 // Po pierwszym zapelnieniu bufora next_ wskazuje najstarsza probke.
 for(size_t i=0;i<WINDOW;i++)memcpy(linear_+i*AXES,ring_[(next_+i)%WINDOW],AXES*sizeof(float));
 active_=this;
 signal_t signal{};signal.total_length=WINDOW*AXES;signal.get_data=&EventDetector::getData;
 ei_impulse_result_t result{};
 uint32_t started=millis();
 EI_IMPULSE_ERROR err=run_classifier(&signal,&result,false);
 durationMs=millis()-started;active_=nullptr;
 if(err!=EI_IMPULSE_OK){Serial.printf("Blad modelu: %d\n",int(err));return false;}
 int best=0;
 for(int i=1;i<EI_CLASSIFIER_LABEL_COUNT;i++)
  if(result.classification[i].value>result.classification[best].value)best=i;
 confidence=result.classification[best].value;
 event=fromLabel(result.classification[best].label);
 return true;
}
