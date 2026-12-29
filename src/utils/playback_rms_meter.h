#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_playback.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "servers/audio/audio_stream.h"
#endif

// Drives a private playback of the stream.
struct PlaybackRmsMeter {
public:
	enum Result {
		IDLE, // Nothing to meter, so keep the current value.
		CLEARED, // The stream just ended or (re)started, so drive zero until the next measurement.
		MEASURED, // r_rms holds the current rms, held across frames without new samples.
	};

	// Meters the samples elapsed since the previous call.
	Result update(const Ref<AudioStream> &p_stream, double p_time, float &r_rms);

	void reset();

private:
	Ref<AudioStream> stream;
	Ref<AudioStreamPlayback> playback;
	double position = 0.0;
	int32_t mix_rate = 0;
	float last_rms = 0.0f;

	void _start(const Ref<AudioStream> &p_stream, double p_from_time);
	float _measure(double p_time);
};
