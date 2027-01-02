// The part of AAudio that platform_android_audio.cpp uses, for tests/audio_output_test.cpp (which defines it) on a PC.
#pragma once
#include <cstdint>

struct AAudioStream;
struct AAudioStreamBuilder;
using aaudio_result_t = int32_t;
using aaudio_data_callback_result_t = int32_t;
using aaudio_stream_state_t = int32_t;
enum { AAUDIO_OK = 0, AAUDIO_ERROR_DISCONNECTED = -899, AAUDIO_ERROR_UNAVAILABLE = -889 };
enum { AAUDIO_CALLBACK_RESULT_CONTINUE = 0 };
enum { AAUDIO_FORMAT_PCM_I16 = 1 };
enum { AAUDIO_PERFORMANCE_MODE_LOW_LATENCY = 12 };
enum { AAUDIO_STREAM_STATE_STARTED = 4, AAUDIO_STREAM_STATE_DISCONNECTED = 13 };
using AAudioStream_dataCallback = aaudio_data_callback_result_t (*)(AAudioStream*, void*, void*, int32_t);
using AAudioStream_errorCallback = void (*)(AAudioStream*, void*, aaudio_result_t);

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder**);
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder*, AAudioStream_dataCallback, void*);
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder*, AAudioStream_errorCallback, void*);
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder*, AAudioStream**);
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder*);
aaudio_result_t AAudioStream_requestStart(AAudioStream*);
aaudio_result_t AAudioStream_requestPause(AAudioStream*);
aaudio_result_t AAudioStream_close(AAudioStream*);
aaudio_stream_state_t AAudioStream_getState(AAudioStream*);
aaudio_result_t AAudioStream_getTimestamp(AAudioStream*, int32_t clock, int64_t* frame, int64_t* ns);
int32_t AAudioStream_getFramesPerBurst(AAudioStream*);
int32_t AAudioStream_getBufferSizeInFrames(AAudioStream*);
int32_t AAudioStream_getBufferCapacityInFrames(AAudioStream*);
int32_t AAudioStream_getPerformanceMode(AAudioStream*);
