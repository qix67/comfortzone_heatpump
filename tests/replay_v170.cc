// Usage from the library root (FASTCRC points to vinnyspb/FastCRC):
// c++ -std=c++11 -DCZ_REPLAY_V170 -DHP_PROTOCOL=170 -include tests/host_clock.h -I. -I"$FASTCRC/src" tests/replay_v170.cc *.cpp "$FASTCRC/src/FastCRCsw.cpp" -o /tmp/replay170
#ifdef CZ_REPLAY_V170
#include "comfortzone_heatpump.h"
#include <cassert>
#include <cstdlib>
#include <vector>

struct ReplayBus : RS485Interface {
	std::vector<byte> data;
	size_t pos = 0;
	void begin() override {}
	int available() override { return data.size() - pos; }
	int read_byte() override { return data.at(pos++); }
	int write_bytes(const void *, int) override { std::abort(); }
	void flush() override {}
	void enable_receiver_mode() override {}
	void enable_sender_mode() override { std::abort(); }

	void load(const char *hex) {
		pos = 0;
		data.clear();
		while (*hex) {
			char pair[] = {hex[0], hex[1], 0};
			data.push_back(std::strtoul(pair, nullptr, 16));
			hex += 2;
		}
	}

	void checksum() {
		FastCRC8 crc;
		data.back() = crc.maxim(data.data(), data.size() - 1);
		pos = 0;
	}
};

int main() {
	ReplayBus bus;
	comfortzone_heatpump pump(&bus);
	pump.begin();
	auto &s = pump.comfortzone_status;

	// Captured EX50 panel reads. Priority changed from high to low.
	bus.load("41444452078a656fde021872010203040b08000e005341b7");
	assert(pump.process() == pump.PFT_REPLY && s.hot_water_priority_setting == 3);
	bus.load("41444452078a656fde021872010203040b08000e00514126");
	assert(pump.process() == pump.PFT_REPLY && s.hot_water_priority_setting == 1);
	// Only the low byte of the flag word arrived. Preserve the last reading.
	bus.data.erase(bus.data.end() - 2);
	--bus.data[10];
	bus.data[21] = 3;
	bus.checksum();
	assert(pump.process() == pump.PFT_UNKNOWN && s.hot_water_priority_setting == 1);

	// Captured lifetime counters in hundredths of kWh and minutes.
	bus.load("41444452078a656fde022a72010203040b08052c0062476b0074a80900e2b912007e741700d45f4300e2");
	assert(pump.process() == pump.PFT_REPLY);
	assert(s.compressor_energy == 0x6b4762 && s.add_energy == 0x09a874);
	assert(s.hot_water_energy == 0x12b9e2 && s.compressor_runtime == 0x17747e);
	assert(s.total_runtime == 0x435fd4);

	// Fireplace flag with the panel on, then off.
	bus.load("41444452078a656fde027672010203040b080104000f1b1d0e0b1a06000f1b1d00004000"
	         "440c0000280600001000000000000000000000000000000000004119fc19fc4000590105"
	         "02fc00b002220222000c0022fc22fc050122fc22fc22fc22fc22fc22fc22fc22fc22fc22"
	         "fc22fc22fc22fcf0011f");
	assert(pump.process() == pump.PFT_REPLY);
	assert(s.fireplace_mode_enabled);
	bus.load("41444452078a656fde027672010203040b080104000f16220e0b1a06000f162200004000"
	         "44000000280c00001000000000000000000000000000000000004119fc19fc43006101ef"
	         "01fc003a01f301fb00020122fc22fc050122fc22fc22fc22fc22fc22fc22fc22fc22fc22"
	         "fc22fc22fc22fcf0015e");
	assert(pump.process() == pump.PFT_REPLY);
	assert(!s.fireplace_mode_enabled);
	assert(s.sensors_te0_outdoor_temp == 67 && s.sensors_te1_flow_water == 353);

	// Extra hot water request with the panel on, then off.
	bus.load("41444452078a656fde021872010203040b08011700290c3b");
	assert(pump.process() == pump.PFT_REPLY);
	assert(s.extra_hot_water_setting);
	bus.load("41444452078a656fde027672010203040b080104000f16220e0b1a06000f162200004000"
	         "44000000280c00001000000000000000000000000000000000004119fc19fc43006101ef"
	         "01fc003a01f301fb00020122fc22fc050122fc22fc22fc22fc22fc22fc22fc22fc22fc22"
	         "fc22fc22fc22fcf0015e");
	assert(pump.process() == pump.PFT_REPLY);
	assert(!s.extra_hot_water_setting);

	// Panel showed 30 Hz and 2376 W in hot water mode.
	bus.load("41444452078a656fde02a572010203040b0801b402bc020000f90600000f000000000301"
	         "61020000000026027901e60048001f00b80025012c012c01d1feaaffabffaafd00002c01"
	         "2c012c01250100000f013403740888133601000000000000000000005e01000000000000"
	         "000000005c2b0000480900000000480900004809000002030000000000000a0f002d0000"
	         "6300000000000000302a0000e703f7000900ff002f");
	assert(pump.process() == pump.PFT_REPLY);
	assert(s.heatpump_current_compressor_frequency == 300 && s.heatpump_current_compressor_power == 2376);

	// Reject a bad CRC. Even a CRC-valid reply from another pump, or with
	// another protocol prefix, must not update this device.
	s.heatpump_current_compressor_frequency = 123;
	bus.pos = 0;
	bus.data.back() ^= 1;
	assert(pump.process() == pump.PFT_CORRUPTED);
	bus.data[6] ^= 1;
	bus.checksum();
	assert(pump.process() == pump.PFT_UNKNOWN);
	bus.data[6] ^= 1;
	bus.data[17] = 9;
	bus.checksum();
	assert(pump.process() == pump.PFT_UNKNOWN);
	assert(s.heatpump_current_compressor_frequency == 123);
}
#endif
