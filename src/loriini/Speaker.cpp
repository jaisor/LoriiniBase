#include "loriini/Buzzer.h"

#ifdef LORIINI_SPEAKER

#include <ArduinoLog.h>

#include "loriini/BoardIO.h"

// Matches the codec's setup (BOARD_beginCodec())
#define SAMPLE_RATE 24000
// Samples are written a DMA buffer at a time: 10ms, 4 of them queued. Whole buffers only, as the driver would
// put the next sound's start into the rest of a partly filled one, which has been sent by then.
#define BLOCK_FRAMES 240
#define BLOCK_COUNT 4
#define WRITE_TIMEOUT_MS 200
#define RAMP_SAMPLES 36             // Notes fade in and out over 1.5ms, or their ends click
#define BLOCK_MS (BLOCK_FRAMES * 1000 / SAMPLE_RATE)
#define AMP_START_MS 80             // Silence while the amplifier starts. Its datasheet (NS4150B) says 35ms,
                                    // typically; at 40ms single clicks went missing
#define AMP_HOLD_MS 1000            // It stays on this long after a sound or prepare(). A click is reported up to
                                    // 350ms after the button's release, and queued blocks have to play out
#define PREPARE_INTERVAL_MS 100     // prepare() calls passed on to the task while a button is held

#define SPEAKER_TASK_STACK 4096
#define SPEAKER_TASK_PRIORITY 3     // Above the main loop: a display flush would drain the queue

static int16_t block[BLOCK_FRAMES * 2];   // Left and right, the same: the codec plays one of them

CBuzzer::CBuzzer()
: ready(false), notes(nullptr), count(0), playing(false), channel(nullptr), task(nullptr), request(0), tsPrepare(0) {
}

CBuzzer::~CBuzzer() {
  // Not reached: CDevice lives as long as the firmware runs
}

void CBuzzer::begin() {
  // The clocks and silence run all the time, as the codec takes its clock from them
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  chan.dma_desc_num = BLOCK_COUNT;
  chan.dma_frame_num = BLOCK_FRAMES;
  chan.auto_clear = true;   // Silence when nothing is written, instead of the last blocks again
  i2s_std_config_t std = {};
  std.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  std.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  std.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  std.gpio_cfg.bclk = (gpio_num_t)I2S_BCLK;
  std.gpio_cfg.ws = (gpio_num_t)I2S_WS;
  std.gpio_cfg.dout = (gpio_num_t)I2S_DOUT;
  std.gpio_cfg.din = I2S_GPIO_UNUSED;
  esp_err_t err = i2s_new_channel(&chan, &channel, nullptr);
  if (err == ESP_OK) err = i2s_channel_init_std_mode(channel, &std);
  if (err == ESP_OK) err = i2s_channel_enable(channel);
  if (err != ESP_OK) {
    Log.errorln("Speaker I2S setup failed: %s", esp_err_to_name(err));
    return;
  }
  if (!BOARD_beginCodec()) {
    Log.errorln("Speaker codec setup failed: no sounds");
    return;
  }
  if (xTaskCreate(taskEntry, "speaker", SPEAKER_TASK_STACK, this, SPEAKER_TASK_PRIORITY, &task) != pdPASS) {
    Log.errorln("Speaker task setup failed");
    return;
  }
  ready = true;
  Log.infoln("Speaker initialized");
}

void CBuzzer::prepare() {
  if (!ready || configuration.buzzerVolume == 0 || millis() - tsPrepare < PREPARE_INTERVAL_MS) return;
  tsPrepare = millis();
  xTaskNotifyGive(task);   // Without a new request, the task only sees to the amplifier
}

void CBuzzer::play(const buzzer_note_t *n, uint8_t c) {
  if (!ready || !n || !c || configuration.buzzerVolume == 0) return;
  {
    std::lock_guard<std::mutex> guard(lock);
    notes = n;
    count = c;
    playing = true;
    request++;
  }
  xTaskNotifyGive(task);
}

void CBuzzer::stop() {
  if (!ready) return;
  {
    std::lock_guard<std::mutex> guard(lock);
    count = 0;
    playing = false;
    request++;
  }
  xTaskNotifyGive(task);
}

void CBuzzer::taskEntry(void *arg) {
  static_cast<CBuzzer*>(arg)->run();
}

void CBuzzer::run() {
  bool ampOn = false;
  unsigned long tsAmpOn = 0;
  uint32_t played = 0;
  for (;;) {
    if (!ulTaskNotifyTake(pdTRUE, ampOn ? pdMS_TO_TICKS(AMP_HOLD_MS) : portMAX_DELAY)) {
      if (ampOn) {
        ampOn = !BOARD_amplifier(false);   // Tried again after another AMP_HOLD_MS if it failed
      }
      continue;
    }
    const buzzer_note_t *n;
    uint8_t c;
    uint32_t id;
    {
      std::lock_guard<std::mutex> guard(lock);
      n = notes;
      c = count;
      id = request;
    }
    const bool requested = id != played;
    played = id;
    if (requested && !c) continue;   // stop()

    if (!ampOn) {
      ampOn = BOARD_amplifier(true);
      tsAmpOn = millis();
    }
    if (!requested) continue;        // prepare(), or a sound's notification that came after it was picked up

    if (!ampOn) {
      Log.warningln("Speaker amplifier couldn't be switched on");
    } else {
      // Silence until the amplifier is up; one block at least, to keep the sound's start clear of the buffer
      // being sent
      const unsigned long on = millis() - tsAmpOn;
      const uint8_t silence = on < AMP_START_MS ? (AMP_START_MS - on + BLOCK_MS - 1) / BLOCK_MS : 1;
      if (!playSilence(silence) || !playNotes(n, c, id)) {
        Log.warningln("Speaker I2S write failed");
      }
    }
    std::lock_guard<std::mutex> guard(lock);
    if (request == id) {
      playing = false;
    }
  }
}

bool CBuzzer::writeBlock() {
  return i2s_channel_write(channel, block, sizeof(block), nullptr, WRITE_TIMEOUT_MS) == ESP_OK;
}

bool CBuzzer::playSilence(uint8_t blocks) {
  memset(block, 0, sizeof(block));
  while (blocks--) {
    if (!writeBlock()) return false;
  }
  return true;
}

// Integer math only, the C5 has no FPU. Stops early when another request came in; false if writing failed.
bool CBuzzer::playNotes(const buzzer_note_t *n, uint8_t c, uint32_t id) {
  uint16_t filled = 0;
  for (uint8_t i = 0; i < c; i++) {
    const int32_t samples = (int32_t)n[i].ms * SAMPLE_RATE / 1000;
    const int32_t ramp = max<int32_t>(min<int32_t>(RAMP_SAMPLES, samples / 2), 1);
    const bool rest = n[i].freq == 0 || n[i].freq >= SAMPLE_RATE / 2;
    const int32_t amplitude = rest ? 0 : 32767 * constrain((int32_t)configuration.buzzerVolume, 0, 100) / 100;
    const uint32_t step = ((uint64_t)n[i].freq << 32) / SAMPLE_RATE;   // 2^32 = a whole period
    uint32_t phase = 0;
    for (int32_t s = 0; s < samples; s++) {
      // A sine approximated by parabolas (4% distortion), +-32768
      const int32_t x = (int16_t)(phase >> 16);
      const int32_t sine = (x * (32768 - abs(x))) >> 13;
      const int32_t envelope = min<int32_t>(min<int32_t>(s, samples - 1 - s), ramp);
      const int16_t value = ((sine * amplitude) >> 15) * envelope / ramp;
      phase += step;
      block[filled * 2] = value;
      block[filled * 2 + 1] = value;
      if (++filled == BLOCK_FRAMES) {
        filled = 0;
        if (request != id) return true;
        if (!writeBlock()) return false;
      }
    }
  }
  if (!filled || request != id) return true;
  memset(block + filled * 2, 0, (BLOCK_FRAMES - filled) * 2 * sizeof(block[0]));
  return writeBlock();
}

#endif
