#include "flash_logger.h"
#include <string.h>

#define FLASH_ERASED_WORD 0xFFFFFFFFUL

static bool write_record_to_flash(uint32_t addr, const log_record_t *rec);
static bool is_slot_erased(uint32_t addr);

uint32_t log_timestamp_pack(const ds1307_datetime_t *dt)
{
    if (dt == NULL || dt->year < 2000 || dt->year > 2063) {
        return LOG_TIMESTAMP_NONE;
    }

    return ((uint32_t)(dt->year - 2000) << 26) |
           ((uint32_t)dt->month << 22) |
           ((uint32_t)dt->date << 17) |
           ((uint32_t)dt->hour << 12) |
           ((uint32_t)dt->min << 6) |
           (uint32_t)dt->sec;
}

bool log_timestamp_unpack(uint32_t timestamp, ds1307_datetime_t *dt)
{
    if (dt == NULL || timestamp == LOG_TIMESTAMP_NONE) {
        return false;
    }

    dt->year  = (uint16_t)(2000 + (timestamp >> 26));
    dt->month = (timestamp >> 22) & 0x0F;
    dt->date  = (timestamp >> 17) & 0x1F;
    dt->hour  = (timestamp >> 12) & 0x1F;
    dt->min   = (timestamp >> 6) & 0x3F;
    dt->sec   = timestamp & 0x3F;
    return true;
}

void flash_logger_init(flash_logger_t *log)
{
    if (log == NULL) {
        return;
    }

    memset(log, 0, sizeof(*log));

    uint32_t addr = FLASH_LOG_START_ADDR;
    uint32_t valid_count = 0;

    while ((addr + sizeof(log_record_t)) <= FLASH_LOG_END_ADDR) {
        if (is_slot_erased(addr)) {
            break;
        }

        const log_record_t *rec = (const log_record_t *)addr;
        if (rec->magic == LOG_RECORD_MAGIC) {
            valid_count++;
        }
        addr += sizeof(log_record_t);
    }

    log->flash_write_addr = addr;
    log->flash_records = valid_count;
    log->flash_full = ((addr + sizeof(log_record_t)) > FLASH_LOG_END_ADDR);
}

log_push_status_t flash_logger_push(flash_logger_t *log, uint32_t timestamp, float temp_c, float press_hpa, float hum_pct)
{
    if (log == NULL) {
        return LOG_PUSH_FLASH_FULL;
    }

    if (log->flash_full) {
        return LOG_PUSH_FLASH_FULL;
    }

    if (log->count >= LOG_RING_CAPACITY) {
        return LOG_PUSH_RING_FULL;
    }

    log_record_t *slot = &log->ring[log->head];
    slot->magic = LOG_RECORD_MAGIC;
    slot->timestamp = timestamp;
    slot->temp_c_x100 = (int16_t)(temp_c * 100.0f);
    slot->hum_pct_x100 = (uint16_t)(hum_pct * 100.0f);
    slot->press_pa = (uint32_t)(press_hpa * 100.0f);

    log->head = (log->head + 1U) % LOG_RING_CAPACITY;
    log->count++;

    return LOG_PUSH_OK;
}

log_flush_status_t flash_logger_flush(flash_logger_t *log, size_t *flushed_out)
{
    if (flushed_out != NULL) {
        *flushed_out = 0;
    }

    if (log == NULL) {
        return LOG_FLUSH_HAL_ERR;
    }

    if (log->flash_full) {
        return LOG_FLUSH_FLASH_FULL;
    }

    if (log->count == 0) {
        return LOG_FLUSH_EMPTY;
    }

    if (HAL_FLASH_Unlock() != HAL_OK) {
        return LOG_FLUSH_HAL_ERR;
    }

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    size_t flushed = 0;
    log_flush_status_t status = LOG_FLUSH_OK;

    while (log->count > 0) {
        if ((log->flash_write_addr + sizeof(log_record_t)) > FLASH_LOG_END_ADDR) {
            log->flash_full = true;
            status = LOG_FLUSH_FLASH_FULL;
            break;
        }

        const log_record_t *rec = &log->ring[log->tail];
        if (!write_record_to_flash(log->flash_write_addr, rec)) {
            status = LOG_FLUSH_HAL_ERR;
            break;
        }

        log->flash_write_addr += sizeof(log_record_t);
        log->flash_records++;
        log->tail = (log->tail + 1U) % LOG_RING_CAPACITY;
        log->count--;
        flushed++;

        if ((log->flash_write_addr + sizeof(log_record_t)) > FLASH_LOG_END_ADDR) {
            log->flash_full = true;
            status = LOG_FLUSH_FLASH_FULL;
            break;
        }
    }

    HAL_FLASH_Lock();

    if (flushed_out != NULL) {
        *flushed_out = flushed;
    }

    return status;
}

bool flash_logger_erase(flash_logger_t *log)
{
    if (log == NULL) {
        return false;
    }

    if (HAL_FLASH_Unlock() != HAL_OK) {
        return false;
    }

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    FLASH_EraseInitTypeDef erase_cfg = {
        .TypeErase = FLASH_TYPEERASE_SECTORS,
        .VoltageRange = FLASH_VOLTAGE_RANGE_3,
        .Sector = FLASH_LOG_SECTOR,
        .NbSectors = 1,
    };

    uint32_t sector_error = 0;
    HAL_StatusTypeDef res = HAL_FLASHEx_Erase(&erase_cfg, &sector_error);
    HAL_FLASH_Lock();

    if (res != HAL_OK || sector_error != 0xFFFFFFFFUL) {
        return false;
    }

    log->head = 0;
    log->tail = 0;
    log->count = 0;
    log->flash_write_addr = FLASH_LOG_START_ADDR;
    log->flash_records = 0;
    log->flash_full = false;

    return true;
}

bool flash_logger_read(const flash_logger_t *log, uint32_t index, log_record_t *rec_out)
{
    if (log == NULL || rec_out == NULL || index >= log->flash_records) {
        return false;
    }

    uint32_t addr = FLASH_LOG_START_ADDR + (index * sizeof(log_record_t));
    if ((addr + sizeof(log_record_t)) > FLASH_LOG_END_ADDR) {
        return false;
    }

    memcpy(rec_out, (const void *)addr, sizeof(log_record_t));
    return rec_out->magic == LOG_RECORD_MAGIC;
}

size_t flash_logger_ring_count(const flash_logger_t *log)
{
    return (log != NULL) ? log->count : 0;
}

uint32_t flash_logger_flash_count(const flash_logger_t *log)
{
    return (log != NULL) ? log->flash_records : 0;
}

uint32_t flash_logger_flash_capacity(void)
{
    return (uint32_t)(FLASH_LOG_SIZE_BYTES / sizeof(log_record_t));
}

bool flash_logger_is_full(const flash_logger_t *log)
{
    return (log != NULL) ? log->flash_full : true;
}

static bool write_record_to_flash(uint32_t addr, const log_record_t *rec)
{
    uint32_t words[sizeof(log_record_t) / sizeof(uint32_t)];
    memcpy(words, rec, sizeof(words));

    for (size_t i = 0; i < (sizeof(words) / sizeof(words[0])); i++) {
        uint32_t target = addr + (uint32_t)(i * sizeof(uint32_t));
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, target, words[i]) != HAL_OK) {
            return false;
        }
    }

    return true;
}

static bool is_slot_erased(uint32_t addr)
{
    const uint32_t *words = (const uint32_t *)addr;
    for (size_t i = 0; i < (sizeof(log_record_t) / sizeof(uint32_t)); i++) {
        if (words[i] != FLASH_ERASED_WORD) {
            return false;
        }
    }
    return true;
}
