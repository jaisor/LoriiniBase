#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_BUZZER

#include <mutex>
#ifdef LORIINI_SPEAKER
  #include <atomic>
  #include <driver/i2s_std.h>
#else
  #include <esp_timer.h>
#endif

// One step of a sound: frequency in Hz (0 = silence) for ms milliseconds
struct buzzer_note_t {
  uint16_t freq;
  uint16_t ms;
};

enum class BuzzerSound : uint8_t {
  CLICK = 0,
  DOUBLE_CLICK,
  LONG_PRESS,
  POWER_OFF,
  COUNT
};

// Button sounds and gadgets' notes. They play in the background, so timing doesn't depend on how long the
// main loop takes (e.g. a display flush). Volume is configuration.buzzerVolume (0 mutes), read at each note.
//   Buzzer.cpp:  passive buzzer on BUZZER_PIN, driven with LEDC PWM; an esp_timer steps through the notes
//   Speaker.cpp: speaker behind an ES8311 codec (LORIINI_SPEAKER); a task sends the notes as sine waves over
//                I2S, with the amplifier on only around sounds and input
class CBuzzer {

public:
  CBuzzer();
  ~CBuzzer();

  // After the backlight PWM is attached (see BUZZER_IDLE_HZ) and BOARD_begin()
  void begin();

  // A sound may follow soon (a button is down, the screen touched): wakes the speaker's amplifier, so that
  // the sound isn't late or cut short. Called from the main loop, as often as it likes.
  #ifdef LORIINI_SPEAKER
  void prepare();
  #else
  void prepare() {}
  #endif

  void play(BuzzerSound sound);
  // notes must stay valid while playing (static data); replaces whatever is playing
  void play(const buzzer_note_t *notes, uint8_t count);
  void stop();
  bool isPlaying() const { return playing; }

private:
  bool ready;
  std::mutex lock;

  const buzzer_note_t *notes;
  uint8_t count;
  volatile bool playing;

  #ifdef LORIINI_SPEAKER
  i2s_chan_handle_t channel;
  TaskHandle_t task;
  std::atomic<uint32_t> request;   // Bumped by each play() and stop(): what is playing gives way
  unsigned long tsPrepare;

  static void taskEntry(void *arg);
  [[noreturn]] void run();
  bool playNotes(const buzzer_note_t *n, uint8_t c, uint32_t id);
  bool playSilence(uint8_t blocks);
  bool writeBlock();
  #else
  esp_timer_handle_t timer;
  uint8_t index;
  int64_t tsNoteEnd;    // esp_timer time the current note ends

  void startNote();   // Called with lock held
  void silence();
  static void onTimer(void *arg);
  #endif
};

#endif
