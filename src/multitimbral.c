#include "multitimbral.h"
#include "send_midi_message.h"
#include "state.h"
#include "math_utils.h"

#include "tusb.h"

void multitimbral_bend(struct state* state) {
  // Channel 0 is always left alone, so we'll only ever clear out channels
  // higher than that.
  int unused_channel_start_index = 1;

  // Anything that's a clean subdivision of 12 notes can be handled without any
  // pitchbend. 
  if (is_a_factor_of_twelve(state -> notes_per_octave)) {}

  // The high-order microtonal tunings are easy, we're just breaking things into
  // halves.
  else if ((state -> notes_per_octave % 12 == 0)) {
    int channels = state -> notes_per_octave / 12;
    unused_channel_start_index = channels;

    // Channel 0 is unaltered, i.e. notes with no pitchbend. Each channel
    // beyond that represents a subdivision of the one before it.

    // On instruments with a range of +/- two semitones, this should be 4096.
    int pitchbend_per_semitone = 8192 / state -> pitchbend_range;

    // This should be 2048 for 24 EDO, for example.
    double pitchbend_delta_per_channel = (pitchbend_per_semitone / channels);

    for (int fractional_channel_index = 1; fractional_channel_index < channels; fractional_channel_index++) {
      int channel_pitchbend = 8192 +  + (pitchbend_delta_per_channel * fractional_channel_index);

      // Adapted from: https://github.com/lichen-community-systems/flocking-midi/blob/main/src/core.js#L461
      uint8_t first_byte = channel_pitchbend & 0x7F;
      uint8_t second_byte = (channel_pitchbend >> 7) & 0x7F;
      uint8_t pitchbend_message[3] = {
        MIDI_CIN_PITCH_BEND_CHANGE << 4 | fractional_channel_index,
        first_byte, second_byte
      };
      send_message(pitchbend_message);
    }
  }

  // Here are the messy tunings like 5 EDO, where we have to combine bending and
  // shifting notes around.
  else if (state -> notes_per_octave <= 16) {
    int pitchbend_per_octave = 12 * (8192 / state -> pitchbend_range);
    // Calculated separately to reduce rounding errors.
    int pitchbend_per_semitone = 8192 / state -> pitchbend_range;
    int pitchbend_delta_per_channel = pitchbend_per_octave / state -> notes_per_octave;

    unused_channel_start_index = state -> notes_per_octave;

    // Channel 0 is unaltered, i.e. notes with no pitchbend. Everything else is
    // offset by whatever fraction of a semitone is required to bend to it from
    // the nearest semitone.
    for (int offset_channel_index = 1; offset_channel_index < state -> notes_per_octave; offset_channel_index++) {
      int channel_pitchbend = 8192 + ((pitchbend_delta_per_channel * offset_channel_index) % pitchbend_per_semitone);

      // Adapted from: https://github.com/lichen-community-systems/flocking-midi/blob/main/src/core.js#L461
      uint8_t first_byte = channel_pitchbend & 0x7F;
      uint8_t second_byte = channel_pitchbend >> 7 & 0x7F;
      uint8_t pitchbend_message[3] = {
        MIDI_CIN_PITCH_BEND_CHANGE << 4 | offset_channel_index,
        first_byte, second_byte
      };
      send_message(pitchbend_message);
    }
  }

  uint8_t first_byte = 8192 & 0x7F;
  uint8_t second_byte = 8192 >> 7 & 0x7F;

  // Set the pitchbend on all unused channels to zero.
  for (int unused_channel_index = unused_channel_start_index; unused_channel_index < 16; unused_channel_index++) {
    uint8_t pitchbend_message[3] = {
      MIDI_CIN_PITCH_BEND_CHANGE << 4 | unused_channel_index,
      first_byte, second_byte
    };
    send_message(pitchbend_message);
  }
}