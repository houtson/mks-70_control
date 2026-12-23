#pragma once

#include "name_store.hpp"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

extern "C" uint8_t __flash_binary_end;

namespace bench {
// Navigation runs only on core 0. The SDK restores XIP before IRQs resume.
// The image, including any future growth, must end below the name sectors.
struct NameFlash {
    static_assert(NameStore::pageSize == FLASH_PAGE_SIZE && NameStore::sectorSize == FLASH_SECTOR_SIZE);
    static constexpr uint32_t start = PICO_FLASH_SIZE_BYTES - NameStore::sectors * FLASH_SECTOR_SIZE;
    bool available() const {
        return reinterpret_cast<uintptr_t>(&__flash_binary_end) <= XIP_BASE + start;
    }
    const uint8_t* read(unsigned slot) const {
        return reinterpret_cast<const uint8_t*>(XIP_BASE + start + slot * FLASH_SECTOR_SIZE);
    }
    void erase(unsigned slot) {
        const auto interrupts = save_and_disable_interrupts();
        flash_range_erase(start + slot * FLASH_SECTOR_SIZE, FLASH_SECTOR_SIZE);
        restore_interrupts(interrupts);
    }
    void program(unsigned slot, unsigned offset, const uint8_t* data) {
        const auto interrupts = save_and_disable_interrupts();
        flash_range_program(start + slot * FLASH_SECTOR_SIZE + offset, data, FLASH_PAGE_SIZE);
        restore_interrupts(interrupts);
    }
};
} // namespace bench
