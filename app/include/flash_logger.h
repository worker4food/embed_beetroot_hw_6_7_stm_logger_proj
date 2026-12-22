#pragma once

#include "ds1307_task.h"
#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FLASH_LOG_SECTOR        FLASH_SECTOR_7
#define FLASH_LOG_START_ADDR    0x08060000UL
#define FLASH_LOG_SIZE_BYTES    (128UL * 1024UL)
#define FLASH_LOG_END_ADDR      (FLASH_LOG_START_ADDR + FLASH_LOG_SIZE_BYTES)

#define LOG_RECORD_MAGIC        0x4C4F4731UL // "LOG1"
#define LOG_RING_CAPACITY       64
#define LOG_TIMESTAMP_NONE      0UL // RTC time was not available

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t magic;
    uint32_t timestamp; // packed date and time, see log_timestamp_pack()
    int16_t  temp_c_x100;
    uint16_t hum_pct_x100;
    uint32_t press_pa;
} log_record_t;

_Static_assert(sizeof(log_record_t) == 16, "log_record_t must be 16 bytes");

typedef enum {
    LOG_PUSH_OK = 0,
    LOG_PUSH_RING_FULL,
    LOG_PUSH_FLASH_FULL,
} log_push_status_t;

typedef enum {
    LOG_FLUSH_OK = 0,
    LOG_FLUSH_EMPTY,
    LOG_FLUSH_FLASH_FULL,
    LOG_FLUSH_HAL_ERR,
} log_flush_status_t;

typedef struct {
    log_record_t ring[LOG_RING_CAPACITY];
    size_t head;
    size_t tail;
    size_t count;
    uint32_t flash_write_addr;
    uint32_t flash_records;
    bool flash_full;
} flash_logger_t;

// Bits: year-2000 [31:26], month [25:22], date [21:17], hour [16:12], min [11:6], sec [5:0].
// Packed values sort chronologically. Years 2000..2063.
uint32_t log_timestamp_pack(const ds1307_datetime_t *dt);
bool log_timestamp_unpack(uint32_t timestamp, ds1307_datetime_t *dt); // false for LOG_TIMESTAMP_NONE

void flash_logger_init(flash_logger_t *log);
log_push_status_t flash_logger_push(flash_logger_t *log, uint32_t timestamp, float temp_c, float press_hpa, float hum_pct);
log_flush_status_t flash_logger_flush(flash_logger_t *log, size_t *flushed_out);
bool flash_logger_erase(flash_logger_t *log);
bool flash_logger_read(const flash_logger_t *log, uint32_t index, log_record_t *rec_out);
size_t flash_logger_ring_count(const flash_logger_t *log);
uint32_t flash_logger_flash_count(const flash_logger_t *log);
uint32_t flash_logger_flash_capacity(void);
bool flash_logger_is_full(const flash_logger_t *log);
