/*! \file     general_io/eeprom.c
 *  \ingroup  general_io_group
 *  \brief    EEPROM config storage routines
 *  \author   Tobias Blomberg, SM0SVX
 *  \date     2012-06-06
 *
 * This file contains functions to handle reading and writing configuration data
 * to/from the AVR internal EEPROM. You should define the file "config.h"
 * locally in your project. This file should contain a typedef for the Config
 * type and a DEFAULT_CONFIG macro that declares default initialization data
 * for the Config type.
 * There is also support for reading and writing arbirary data structures by
 * creating an own context and using the *_data functions.
 */
//    Copyright (C) 2012  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

/******************************************************************************
 *
 * Standard library includes
 *
 *****************************************************************************/

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/eeprom.h>
#include <avr/pgmspace.h>
#include <util/crc16.h>
#include <string.h>


/******************************************************************************
 *
 * Local includes
 *
 *****************************************************************************/

#include "eeprom.h"


/******************************************************************************
 *
 * Macros and type definitions
 *
 *****************************************************************************/

//! Initial value for the CRC calculations
#define CRC_INIT        0xffffu


//! The state for the EEPROM writing process
typedef enum {
  WRITE_STATE_IDLE,     //! No writing active
  WRITE_STATE_DATA,     //! Writing data to the EEPROM
  WRITE_STATE_CRC_LOW,
  WRITE_STATE_CRC_HIGH
} WriteState;


/******************************************************************************
 *
 * Global variable declarations
 *
 *****************************************************************************/

//! EEPROM config variable container
static Config EEMEM eep_cfg;
//! EEPROM CRC
static uint16_t EEMEM eep_cfg_crc;
//! Config variable container
Config cfg;
//! EEPROM context for the config reader/writer
static EepromContext cfg_ctx;

//! The CRC to write
static uint16_t crc;
//! The state of the EEPROM writer
static WriteState write_state = WRITE_STATE_IDLE;
//! Pointer into RAM to read data from when writing to the EEPROM
static size_t write_offset;
//! The active EEPROM context being written at the moment
static EepromContext *active = NULL;

/* Protect the queue from its ready ISR without masking the bus interrupts.
 * The compiler barrier also keeps RAM/context access inside this interval. */
static uint8_t pause_writer(void) {
  uint8_t enabled = EECR & _BV(EERIE);
  EECR &= ~_BV(EERIE);
  __asm__ __volatile__("" ::: "memory");
  return enabled;
}

static void resume_writer(uint8_t enabled) {
  __asm__ __volatile__("" ::: "memory");
  EECR |= enabled;
}

static void start_context(void) {
  write_offset = 0;
  crc = CRC_INIT;
  write_state = active->data_len ? WRITE_STATE_DATA : WRITE_STATE_CRC_LOW;
}


/******************************************************************************
 *
 * Public functions
 *
 *****************************************************************************/

void eeprom_read_config(void) {
  eeprom_read_data(&cfg_ctx,
                   &cfg, sizeof(cfg),
                   &eep_cfg, &eep_cfg_crc,
                   &eeprom_default_cfg);
}


void eeprom_read_data(const EepromContext *ctx,
                      void *data_ptr, const size_t data_len,
                      const void * const eep_data_ptr,
                      const void * const eep_crc_ptr,
                      const void * const default_data_ptr) {
    /* Save the state of the EEPROM Ready Interrupt and then disable it */
  uint8_t prev_eerie = pause_writer();

    /* If the current context is being written, we just copy the write buffer
     * to the read buffer. Otherwise we read the data from the EEPROM. */
  const EepromContext *queued = active;
  while (queued != NULL && queued != ctx) queued = queued->next;
  if (queued != NULL && queued->data_len == data_len) {
    if (data_len) memmove(data_ptr, queued->ram_ptr, data_len);
  }
  else {
    eeprom_read_block(data_ptr, eep_data_ptr, data_len);
    uint16_t calculated_crc = CRC_INIT;
    uint8_t *ptr = (uint8_t *)data_ptr;
    for (size_t i=0; i<data_len; ++i) {
      calculated_crc = _crc_ccitt_update(calculated_crc, *ptr++);
    }
    uint16_t crc = eeprom_read_word(eep_crc_ptr);
    if (crc != calculated_crc) {
      eeprom_set_default_data(data_ptr, default_data_ptr, data_len);
    }
  }

    /* Restore the previsously saved state for the EEPROM Ready Interrupt */
  resume_writer(prev_eerie);
}


void eeprom_write_config(void) {
  eeprom_write_data(&cfg_ctx, &eep_cfg, &eep_cfg_crc, &cfg, sizeof(cfg));
}


void eeprom_write_data(EepromContext *ctx,
                       void *eep_data_ptr, void *eep_crc_ptr,
                       const void * const data_ptr, size_t data_len) {
  if (ctx == NULL || (data_len && data_ptr == NULL)) return;
    /* Disable the EEPROM Ready Interrupt */
  (void)pause_writer();

    /* Set up the context */
  ctx->eep_addr = (uintptr_t)eep_data_ptr;
  ctx->eep_crc_addr = (uintptr_t)eep_crc_ptr;
  ctx->ram_ptr = (const uint8_t *)data_ptr;
  ctx->data_len = data_len;

  if (active == NULL) {
      /* If no writer is active, just go */
    active = ctx;
    ctx->next = NULL;
    start_context();
  }
  else if (ctx == active) {
      /*  Restart if the active writer is the same context */
    start_context();
  }
  else {
      /* There are at least one other active job. Put our job in the queue */
    EepromContext *prev = active;
    EepromContext *it = active->next;
    while (it != NULL && it != ctx) {
      prev = it;
      it = it->next;
    }
    if (it == NULL) {
      prev->next = ctx;
      ctx->next = NULL;
    }
  }

    /* Enable the EEPROM Ready Interrupt */
  resume_writer(_BV(EERIE));
}


void eeprom_set_default_config(void) {
  eeprom_set_default_data(&cfg, &eeprom_default_cfg, sizeof(cfg));
}


void eeprom_set_default_data(void *data_ptr, const void *default_data_ptr,
                             size_t data_len) {
  if (data_len) memcpy_P(data_ptr, default_data_ptr, data_len);
}


/******************************************************************************
 *
 * Interrupt Service Routines
 *
 *****************************************************************************/

/**
 * \brief Interrupt handler for the EEPROM ready interrupt
 */
ISR(SIG_EEPROM_READY) {
  if (active == NULL) {
    EECR &= ~_BV(EERIE);
    return;
  }
  uintptr_t address;
  uint8_t data;
  switch (write_state) {
    case WRITE_STATE_DATA:
      address = active->eep_addr + write_offset;
      data = active->ram_ptr[write_offset++];
      crc = _crc_ccitt_update(crc, data);
      if (write_offset == active->data_len) write_state = WRITE_STATE_CRC_LOW;
      break;
    case WRITE_STATE_CRC_LOW:
      address = active->eep_crc_addr;
      data = (uint8_t)crc;
      write_state = WRITE_STATE_CRC_HIGH;
      break;
    case WRITE_STATE_CRC_HIGH:
      address = active->eep_crc_addr + 1;
      data = (uint8_t)(crc >> 8);
      {
        EepromContext *finished = active;
        active = active->next;
        finished->next = NULL;
        if (active != NULL) {
          start_context();
        }
        else {
          write_state = WRITE_STATE_IDLE;
          EECR &= ~_BV(EERIE);
        }
      }
      break;
    default:
      write_state = WRITE_STATE_IDLE;
      /* Fall through */
    case WRITE_STATE_IDLE:
      active = NULL;
      EECR &= ~_BV(EERIE);
      return;
  }
  /* The ready interrupt means the previous byte has finished. These calls
   * start at most one byte write, without waiting for its programming cycle. */
  if (eeprom_read_byte((const uint8_t *)address) != data)
    eeprom_write_byte((uint8_t *)address, data);
}
