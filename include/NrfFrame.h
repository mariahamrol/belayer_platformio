#pragma once
#include <stdint.h>
#include <stddef.h>
// NOWA ramka radiowa, ktorej NIE MA jeszcze w Climber.
// Po stronie przyszlego nadajnika trzeba wyslac 2 ramki dla kazdej WireSample.
namespace NrfProto {
constexpr uint8_t MAGIC = 0xC7;
constexpr uint8_t VERSION = 1;
#pragma pack(push,1)
struct Frame {
 uint8_t magic;
 uint8_t version;
 uint8_t session;
 uint8_t part;       // 0: bajty 0..23, 1: bajty 24..36
 uint32_t seq;
 uint8_t payload[24];
};
#pragma pack(pop)
static_assert(sizeof(Frame)==32,"nRF24 maksymalnie 32 bajty");
}
