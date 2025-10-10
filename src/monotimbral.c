#include "state.h"
#include "send_midi_message.h"
#include "math_utils.h"

#include "tusb.h"

// Bend to match the offset of just the note to be played.
void monotimbral_bend(struct state *state, uint8_t original_note) {
  // Every single note has to have its own pitchbend message, as the previous
  // note may or may not have been bent.  The default (no bend) is 8192.
  int pitchbend = 8192;

  // Pitchbend is not needed for 1, 2, 3, 4, 6, and 12 EDO.
  if (!is_a_factor_of_twelve(state -> notes_per_octave)) {
    int total_offset = original_note - state -> central_input_note;

    // Add in the offset to ensure this is still accurate for notes below 60.
    int octave_offset = ((state -> notes_per_octave * 12) + total_offset) % state -> notes_per_octave;

    // The "root" note in the octave is always "unbent".
    if (octave_offset != 0) { 
      // On instruments with a range of +/- two semitones, this should be 4096.
      int pitchbend_per_semitone = 8192 / state -> pitchbend_range;

      // The pitchbend is designed for 12 EDO, so an octave is bent 49152 from the
      // starting point.
      int pitchbend_per_norrmal_octave = 12 * pitchbend_per_semitone;

      // Divide the octave based on our EDO to find how far we need to offset each
      // step in our scale. This should be (49152 / 24) 2048 for 24 EDO, for example.
      double pitchbend_delta_per_offset = (pitchbend_per_norrmal_octave / state -> notes_per_octave);

      // Other parts of the code will offset the note played to account for the
      // whole note portion of this, we just need the fractional note remainder.
      pitchbend = 8192 + ((int)(pitchbend_delta_per_offset * octave_offset) % pitchbend_per_semitone);
    }
  }

  // Adapted from: https://github.com/lichen-community-systems/flocking-midi/blob/main/src/core.js#L461
  uint8_t first_byte = pitchbend & 0x7F;
  uint8_t second_byte = (pitchbend >> 7) & 0x7F;
  uint8_t pitchbend_message[3] = {
      MIDI_CIN_PITCH_BEND_CHANGE << 4,
      first_byte, second_byte
  };
  send_message(pitchbend_message);
}
