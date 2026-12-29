#include "playback_rms_meter.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/core/math.hpp>
#elif defined(GODOT_MODULE)
#include "core/math/math_funcs.h"
#include "servers/audio_server.h"
#endif

namespace {
// A long hitch or seek would otherwise decode the whole gap at once.
constexpr int32_t MAX_MIX_FRAMES = 4096;
// A drop beyond this is a seek or loop wrap rather than timing jitter.
constexpr double SEEK_THRESHOLD = 0.1;
} //namespace

PlaybackRmsMeter::Result PlaybackRmsMeter::update(const Ref<AudioStream> &p_stream, double p_time, float &r_rms) {
	r_rms = last_rms;

	if (p_stream.is_null()) {
		const bool was_active = stream.is_valid();
		reset();
		return was_active ? CLEARED : IDLE;
	}

	if (p_stream != stream || p_time < position - SEEK_THRESHOLD) {
		_start(p_stream, p_time);
		last_rms = 0.0f;
		r_rms = 0.0f;
		// A stream without a playback cannot be metered; stay idle instead of reporting zeros.
		return playback.is_valid() ? CLEARED : IDLE;
	}

	if (playback.is_null()) {
		return IDLE;
	}

	// Jitter must not rewind the meter.
	r_rms = _measure(p_time > position ? p_time : position);
	return MEASURED;
}

void PlaybackRmsMeter::reset() {
	stream = Ref<AudioStream>();
	playback = Ref<AudioStreamPlayback>();
	position = 0.0;
	mix_rate = 0;
	last_rms = 0.0f;
}

void PlaybackRmsMeter::_start(const Ref<AudioStream> &p_stream, double p_from_time) {
	stream = p_stream;
	playback = p_stream->instantiate_playback();
	position = p_from_time;
	mix_rate = playback.is_valid() ? AudioServer::get_singleton()->get_mix_rate() : 0;

	if (playback.is_valid()) {
		playback->start(p_from_time);
	}
}

float PlaybackRmsMeter::_measure(double p_time) {
	if (playback.is_null() || mix_rate <= 0) {
		return last_rms;
	}

	const double elapsed = p_time - position;
	position = p_time;

	// AudioStreamPlaybackResampled::mix applies the global speed scale itself, and p_time already contains it.
	const float speed_scale = AudioServer::get_singleton()->get_playback_speed_scale();
	const int32_t frames = static_cast<int32_t>(elapsed * mix_rate / (speed_scale > 0.0f ? speed_scale : 1.0f));
	if (frames <= 0) {
		// Positions step per mix block, so some frames get no new samples.
		return last_rms;
	}

	if (frames > MAX_MIX_FRAMES) {
		playback->start(p_time);
		return last_rms;
	}

#ifdef GDEXTENSION
	const PackedVector2Array mixed = playback->mix_audio(1.0f, frames);
#elif defined(GODOT_MODULE)
	const Vector<AudioFrame> mixed = playback->mix_audio(1.0f, frames);
#endif

	const int64_t count = mixed.size();
	double sum = 0.0;
	for (int64_t i = 0; i < count; ++i) {
#ifdef GDEXTENSION
		sum += static_cast<double>(mixed[i].x) * mixed[i].x + static_cast<double>(mixed[i].y) * mixed[i].y;
#elif defined(GODOT_MODULE)
		sum += static_cast<double>(mixed[i].left) * mixed[i].left + static_cast<double>(mixed[i].right) * mixed[i].right;
#endif
	}

	const int64_t sample_count = count * 2;
	if (sample_count > 0) {
		last_rms = static_cast<float>(Math::sqrt(sum / sample_count));
	}
	return last_rms;
}
