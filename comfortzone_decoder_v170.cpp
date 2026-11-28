#include "comfortzone_decoder.h"

#if HP_PROTOCOL == HP_PROTOCOL_1_7
#include <string.h>

namespace {
// The address is a byte offset within a bank. Panel polls can start inside
// another poll's range. Only publish fields fully contained in this reply.
struct ReadRange {
	const byte *data;
	unsigned start;
	unsigned size;
	bool decoded;

	bool read(unsigned address, unsigned width, uint32_t &value) {
		if (address < start || width > size || address - start > size - width)
			return false;

		value = 0;
		for (unsigned i = 0; i < width; ++i)
			value |= uint32_t(data[address - start + i]) << (8 * i);
		decoded = true;
		return true;
	}

	template<typename T>
	void publish(unsigned address, Subscribable<T> &field) {
		uint32_t value;
		if (read(address, sizeof(T), value))
			field = static_cast<T>(value);
	}
};
}

bool czdec::decode_read_v170(COMFORTZONE_STATUS &s, const CZ_PACKET_HEADER &frame)
{
	static const byte prefix[] = {1, 2, 3, 4, 0x0B, 0x08};
	if (frame.packet_size < sizeof(frame) + 1 || memcmp(frame.reg_num, prefix, sizeof(prefix)) != 0)
		return false;

	ReadRange r = {reinterpret_cast<const byte *>(&frame) + sizeof(frame),
	               unsigned(frame.reg_num[7]) | (unsigned(frame.reg_num[8]) << 8),
	               unsigned(frame.packet_size - sizeof(frame) - 1), false};
	if (uint32_t(r.start) + r.size > 0x10000ul)
		return false;

	uint32_t value;
	switch (frame.reg_num[6]) {
	case 0: // Settings
		if (r.read(0x000E, 2, value) && (value & 3) != 0)
			s.hot_water_priority_setting = value & 3;
		if (r.read(0x02A6, 2, value) && value >= 100 && value <= 500)
			s.room_heating_setting = value;
		if (r.read(0x0373, 2, value) && value <= 1000)
			s.hot_water_setting = value;
		if (r.read(0x03FA, 1, value) && value >= 1 && value <= 3)
			s.fan_speed = value;
		r.publish(0x0419, s.fan_time_to_filter_change);
		break;
	case 1: // Live telemetry and mode flags
		if (r.read(0x0013, 2, value))
			s.fireplace_mode_enabled = (value & 0x0400) != 0;
		if (r.read(0x0017, 2, value))
			s.extra_hot_water_setting = (value & 1) != 0;
		r.publish(0x0032, s.sensors_te0_outdoor_temp);
		r.publish(0x0034, s.sensors_te1_flow_water);
		r.publish(0x0036, s.sensors_te2_return_water);
		r.publish(0x0038, s.sensors_te3_indoor_temp);
		r.publish(0x003A, s.sensors_te4_hot_gas_temp);
		r.publish(0x003C, s.sensors_te5_exchanger_out);
		r.publish(0x003E, s.sensors_te6_evaporator_in);
		r.publish(0x0040, s.sensors_te7_exhaust_air);
		r.publish(0x0062, s.sensors_te24_hot_water_temp);
		r.publish(0x02E9, s.heatpump_current_compressor_frequency);
		r.publish(0x0313, s.heatpump_current_compressor_power);
		r.publish(0x0315, s.heatpump_current_add_power);
		r.publish(0x0319, s.heatpump_current_total_power);
		r.publish(0x0321, s.heatpump_current_compressor_input_power);
		break;
	case 5: // Lifetime energy and runtime counters
		r.publish(0x002C, s.compressor_energy);
		r.publish(0x0030, s.add_energy);
		r.publish(0x0034, s.hot_water_energy);
		r.publish(0x0038, s.compressor_runtime);
		r.publish(0x003C, s.total_runtime);
		break;
	}
	return r.decoded;
}
#endif
