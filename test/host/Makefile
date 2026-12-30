# Testy na komputerze (bez ESP32): make -C test/host
#   logic – radio, luki, zdarzenia, format logu, protokół
#   stats – parametry przejścia (wysokość, siła, spadek, profil) – te same wyniki co w aplikacji
#   model – prawdziwy model Edge Impulse na nagraniach z src/test_data.h + logika alarmów
#   scenario – scenariusze belayer-demo przez model: czy wykrywa dokładnie zapowiadane zdarzenia
ROOT := ../..
OUT ?= /tmp/ropesync_belayer_test
EI := $(ROOT)/lib/ClimbingEvents/src
SDK := $(EI)/edge-impulse-sdk
FLAGS := -std=c++17 -O1 -I$(ROOT)/include -I$(ROOT)/src -isystem $(EI)
EIFLAGS := $(FLAGS) -w -I$(EI) -I$(SDK)/third_party/flatbuffers/include -I$(SDK)/third_party/gemmlowp \
  -I$(SDK)/third_party/ruy -DEIDSP_USE_CMSIS_DSP=0 -DEI_CLASSIFIER_TFLITE_ENABLE_CMSIS_NN=0
EISRC := $(shell find $(SDK)/classifier $(SDK)/dsp $(SDK)/tensorflow $(EI)/tflite-model \( -name '*.cpp' -o -name '*.cc' -o -name '*.c' \))
EIOBJ := $(patsubst $(EI)/%,$(OUT)/ei/%.o,$(EISRC))

all: logic stats model scenario

logic: $(OUT)/logic
	$(OUT)/logic
model: $(OUT)/model
	$(OUT)/model
stats: $(OUT)/stats
	$(OUT)/stats
scenario: $(OUT)/scenario
	$(OUT)/scenario

$(OUT)/stats: test_stats.cpp $(ROOT)/src/SessionStats.h $(ROOT)/src/EventManager.h $(ROOT)/src/LogFormat.h
	@mkdir -p $(OUT)
	@g++ $(FLAGS) -Wall -Wextra test_stats.cpp -o $@

$(OUT)/logic: test_logic.cpp $(wildcard $(ROOT)/src/*.h $(ROOT)/include/*.h) $(ROOT)/src/EventManager.cpp $(ROOT)/src/FeatureExtractor.cpp
	@mkdir -p $(OUT)
	@g++ $(FLAGS) -Wall -Wextra test_logic.cpp $(ROOT)/src/EventManager.cpp $(ROOT)/src/FeatureExtractor.cpp -o $@

$(OUT)/model: test_model.cpp ei_host.cpp $(ROOT)/src/EventManager.cpp $(ROOT)/src/EventRules.h $(ROOT)/src/EventDetector.h $(EIOBJ)
	@g++ $(EIFLAGS) test_model.cpp ei_host.cpp $(ROOT)/src/EventManager.cpp $(EIOBJ) -o $@

$(OUT)/scenario: test_scenario.cpp ei_host.cpp $(ROOT)/src/EventManager.cpp $(ROOT)/src/EventRules.h $(ROOT)/src/EventDetector.h $(EIOBJ)
	@g++ $(EIFLAGS) test_scenario.cpp ei_host.cpp $(ROOT)/src/EventManager.cpp $(EIOBJ) -o $@

$(OUT)/ei/%.o: $(EI)/%
	@mkdir -p $(dir $@)
	@$(if $(filter %.c,$<),gcc $(filter-out -std=c++17,$(EIFLAGS)),g++ $(EIFLAGS)) -c $< -o $@
.PHONY: all logic stats model scenario
