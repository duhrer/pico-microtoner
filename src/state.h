#ifndef _STATE_H_
#define _STATE_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef enum {
  MONO,
  MULTI
} TIMBRALITY;

struct state {
  uint8_t host_client_index;

  int notes_per_octave;
  int pitchbend_range; 

  int central_input_note;
  int central_output_note;

  uint8_t last_note_on;

  TIMBRALITY timbrality;
};


#ifdef __cplusplus
}
#endif

#endif /* _STATE_H_ */