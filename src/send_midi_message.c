#include "send_midi_message.h"
#include <stdint.h>

#include "tusb.h"

void send_message(uint8_t* message) {
  tud_midi_stream_write(0, message, sizeof(message));
}