// Adapted from https://github.com/infovore/pico-example-midi

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/bootrom.h"

// TODO: Make this configurable with a flag during the cmake build.
// Set the "data plus" pin for PIO USB to 16, which is what the Adafruit feather rp2040 with USB Host uses.
// #define PIO_USB_DP_PIN      16

// Waveshare RP2350 
#define PIO_USB_DP_PIN      12

#define PIO_USB_CONFIG { \
    PIO_USB_DP_PIN, \
    PIO_USB_TX_DEFAULT, \
    PIO_SM_USB_TX_DEFAULT, \
    PIO_USB_DMA_TX_DEFAULT, \
    PIO_USB_RX_DEFAULT, \
    PIO_SM_USB_RX_DEFAULT, \
    PIO_SM_USB_EOP_DEFAULT, \
    NULL, \
    PIO_USB_DEBUG_PIN_NONE, \
    PIO_USB_DEBUG_PIN_NONE, \
    false, \
    PIO_USB_PINOUT_DPDM \
}

#include "pio_usb.h"
#include "tusb.h"
#include <math.h>

#include "send_midi_message.h"
#include "monotimbral.h"
#include "multitimbral.h"

#include "state.h"

static struct state state = {
  .host_client_index = 0,
  .notes_per_octave = 5,
  .pitchbend_range = 2,
  .central_input_note = 60,
  .central_output_note = 60,
  .last_note_on = 0,
  .timbrality = MONO
};


void midi_client_task(void);
void midi_host_task(void);

void core1_main() {
  sleep_ms(10);

  pio_usb_configuration_t pio_cfg = PIO_USB_CONFIG;
  tuh_configure(1, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg);

  tuh_init(1);

  while (true) {
    tuh_task();
  }
}

int main() {
  // TODO: Display state
  // TODO: Add button controls to change the state

  // Enable USB power for client devices on the Adafruit RP2040 USB A Host unit, nicked from OGX MINI:
  // https://github.com/wiredopposite/OGX-Mini/blob/ea14d683adeea579228109d2f92a4465fb76974d/Firmware/RP2040/src/Board/board_api_private/board_api_usbh.cpp#L35
  // gpio_init(18);
  // gpio_set_dir(18, GPIO_OUT);
  // gpio_put(18, 1);

  // default 125MHz is not appropreate. Sysclock should be multiple of 12MHz.
  set_sys_clock_khz(120000, true);

  sleep_ms(10);

  multicore_reset_core1();
  multicore_launch_core1(core1_main);

  // device stack on native USB
  tud_init(0);

  while (true)
  {
    tud_task(); // tinyusb device task

    midi_client_task();
  }
}


void generate_microtonal_note_message(uint8_t* original_note_message, uint8_t* microtonal_note_message) {
  int type = original_note_message[0] >> 4;
  int channel = 0;
  int note = 0;

  int total_offset = original_note_message[1] - state.central_input_note;

  // This needs to be relative to the distance from 60, but adjusted so there are no negative values.
  int octave_offset = ((state.notes_per_octave * 127) + total_offset) % state.notes_per_octave;

  // Easy macrotonals, which are clean whole note subdivisions of the normal tuning.
  if (is_a_factor_of_twelve(state.notes_per_octave)) {

    int multiplier = 12 / state.notes_per_octave;

    note = state.central_output_note + (total_offset * multiplier);

    // We are not bending anything, so we can just watch channel zero, no
    // worries about our brain being betrayed by a 24 inch remote.
    channel = 0;

    // We need an invalid value that can safely be stored as a uint8_t.
    if (note < 0 || note > 127) {
      note = 254;
    }
  }
  // These are straightforward even subdivisions of whole notes.
  else if ((state.notes_per_octave % 12) == 0) {
    int channels = state.notes_per_octave / 12;
    double fractional_note = state.central_output_note + (total_offset / channels);

    // Round down always
    note = trunc(fractional_note);

    if (state.timbrality == MULTI) {
      // Slot us in where we belong, for example alternating for EDO 2, as in 0 % 2 = 0, 1 % 2 = 1, 2 % 2 = 0, et cetera.
      channel = octave_offset % channels;
    }
  }
  // These are where the fun happens.
  else if (state.notes_per_octave <= 16) {
    if (state.timbrality == MULTI) {
      // For these, there is one channel per note in the octave, which at least makes this part easy.
      channel = octave_offset;
    }

    double multiplier = 12.0 / state.notes_per_octave;

    note = state.central_output_note + (total_offset * multiplier);
  }

  microtonal_note_message[0] = type << 4 | channel;
  microtonal_note_message[1] = note;
  microtonal_note_message[2] = original_note_message[2];
}

// A "packet" consists of 4 bytes (8-bit integers):
//
// 0. contains the "cable" we're using
// 1. MIDI status byte (4 bits for the message type and 4 bits for the channel channel)
// 2. (optional) Data Byte, varies by message type.
// 3. (optional) Data Byte, varies by message type, or EOX in the case of System Exclusive messages.
//
// I still find the core of flocking-midi useful in reminding myself of the bit-packing schemes:
// https://github.com/lichen-community-systems/flocking-midi/blob/main/src/core.js

void process_incoming_packet (uint8_t *incoming_packet) {
    uint8_t midi_data[3];
    memcpy(midi_data, incoming_packet + 1, 3);
    
    // Start with the message type
    int type = midi_data[0] >> 4;

    switch (type) {
      case MIDI_CIN_NOTE_OFF:
      case MIDI_CIN_NOTE_ON:
      case MIDI_CIN_POLY_KEYPRESS:
        uint8_t microtonal_note_message[3] = { 0 };

        // For both "timbralities", we can use the same logic to translate the
        // note input into the note played.
        generate_microtonal_note_message(midi_data, microtonal_note_message);

        // Tune all channels before sending a note on message.
        if(type == MIDI_CIN_NOTE_ON) {
          if (state.timbrality == MULTI) {
            multitimbral_bend(&state);
          }
          else if (state.timbrality == MONO) {
            // Because we're bending things per note, we have to use a
            // monophonic approach, i.e. silence previous notes so they don't
            // also "bend".
            uint8_t last_note_off_message[3] = {
              MIDI_CIN_NOTE_OFF << 4,
              state.last_note_on,
              0
            };

            send_message(last_note_off_message);

            monotimbral_bend(&state, midi_data[1]);
          }
        }

        // Send our retuned note message if it's within the range of what the standard supports.
        if (microtonal_note_message[1] != 255) {
          send_message(microtonal_note_message);
        }

        state.last_note_on = microtonal_note_message[1];
        break;
      default:
        break;
    }
}

//--------------------------------------------------------------------+
// Device callbacks
//--------------------------------------------------------------------+

// Client Callbacks

// Invoked when device is mounted
void tud_mount_cb(void) {}

// Invoked when device is unmounted
void tud_umount_cb(void) {}

// Invoked when usb bus is suspended
// remote_wakeup_en : if host allow us  to perform remote wakeup
// Within 7ms, device must draw an average of current less than 2.5 mA from bus
void tud_suspend_cb(bool remote_wakeup_en)
{
  (void) remote_wakeup_en;
}

// Invoked when usb bus is resumed
void tud_resume_cb(void) {}

// Host Callbacks

// The empty placeholder callbacks would ordinarily throw warnings about unused variables, so we use the strategy outlined here:
// https://stackoverflow.com/questions/3599160/how-can-i-suppress-unused-parameter-warnings-in-c

// Invoked when device with MIDI interface is mounted.
void tuh_midi_mount_cb(__attribute__((unused)) uint8_t idx, __attribute__((unused)) const tuh_midi_mount_cb_t* mount_cb_data) {}

// Invoked when device with hid interface is un-mounted
void tuh_midi_umount_cb(__attribute__((unused)) uint8_t idx) {}

void tuh_midi_rx_cb(uint8_t idx, uint32_t xferred_bytes) {
  if (xferred_bytes == 0) {
    return;
  }

  uint8_t incoming_packet[4];
  while (tuh_midi_packet_read(idx, incoming_packet)) {
    process_incoming_packet(incoming_packet);
  }
}

void tuh_midi_tx_cb(uint8_t idx, uint32_t xferred_bytes) {
  (void) idx;
  (void) xferred_bytes;
}

// End TinyUSB Callbacks

//--------------------------------------------------------------------+
// MIDI Tasks
//--------------------------------------------------------------------+
void midi_client_task(void)
{

  // Read any incoming messages from our primary USB port.
  while (tud_midi_available()) {
    uint8_t incoming_packet[4];
    tud_midi_packet_read(incoming_packet);
    process_incoming_packet(incoming_packet);
  }
}
