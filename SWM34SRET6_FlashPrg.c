/*
 * SWM34SRET6 Flash Programming Functions
 *
 * Copyright 2026 GAMALOT
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <stdint.h>
#include "FlashOS.h"

// Internal Flash geometry (must match device datasheet/IAP expectations).
#define FLASH_BASE_ADDR     0x00000000u
#define FLASH_TOTAL_SIZE    0x00080000u
#define FLASH_SECTOR_SIZE   0x00001000u
#define FLASH_PROG_UNIT     16u
#define FLASH_PAGE_SIZE     0x00001000u
#define FLASH_KEY           0x0B11FFACu

// FMC register block base and key bitfields used by this loader. 
#define FMC_BASE            0x4004A000u
#define FMC_CACHE_CCLR_Msk  (1u << 18)
#define FMC_CFG2_UNLOCK_KEY 0x55FA64B4u

// FMC register block structure definition (simplified to only used fields).
typedef struct
{
    volatile uint32_t DATA;
    volatile uint32_t ADDR;
    volatile uint32_t ERASE;
    volatile uint32_t CACHE;
    volatile uint32_t CFG0;
    volatile uint32_t CFG1;
    volatile uint32_t CFG2;
    volatile uint32_t CFG3;
    volatile uint32_t CFG4;
    volatile uint32_t STAT;
} FMC_TypeDef;

#define FMC ((FMC_TypeDef *)FMC_BASE)

// ROM IAP API signatures used by this target.
typedef void (*IAP_Cache_Reset_t)(uint32_t cfg, uint32_t flag);
typedef int (*IAP_Flash_Param_t)(uint32_t cfg0, uint32_t cfg1, uint32_t flag);
typedef int (*IAP_Flash_Erase_t)(uint32_t sector, uint32_t flag);
typedef int (*IAP_Flash_Write_t)(uint32_t flash_addr, uint32_t ram_addr, uint32_t count, uint32_t flag);

// ROM IAP entry points (fixed addresses provided by SWM34SRET6 ROM).
static const IAP_Cache_Reset_t IAP_Cache_Reset = (IAP_Cache_Reset_t)0x11000401u;
static const IAP_Flash_Param_t IAP_Flash_Param = (IAP_Flash_Param_t)0x11000431u;
static const IAP_Flash_Erase_t IAP_Flash_Erase = (IAP_Flash_Erase_t)0x11000471u;
static const IAP_Flash_Write_t IAP_Flash_Write = (IAP_Flash_Write_t)0x110004C1u;

// Temporary staging buffer for one programming chunk.
// Size equals 4 KB page, but ProgramPage may still split by this size.
static uint32_t g_write_words[FLASH_PAGE_SIZE / sizeof(uint32_t)];

// Minimal byte-wise copy helper.
// Required because this project intentionally avoids linking libc memcpy.
// Also safe for unaligned source buffers provided by host tools.
static void byte_copy(void *dst, const void *src, uint32_t len)
{
    uint8_t *dst_u8 = (uint8_t *)dst;
    const uint8_t *src_u8 = (const uint8_t *)src;

    for (uint32_t i = 0u; i < len; i++)
    {
        dst_u8[i] = src_u8[i];
    }
}

// CMSIS FlashOS device descriptor consumed by J-Link.
// Keep geometry/timing fields aligned with real hardware characteristics.
const FlashDevice_t FlashDevice __attribute__((used, section("DevDscr"))) = {
    VERS,
    "SWM34SRET6 Internal Flash",
    ONCHIP,
    FLASH_BASE_ADDR,
    FLASH_TOTAL_SIZE,
    FLASH_PAGE_SIZE,
    0u,
    0xFFu,
    20u,
    3000u,
    {{FLASH_SECTOR_SIZE, 0x00000000u},
     {SECTOR_END, SECTOR_END}}};

// Small delay to satisfy FMC lock/unlock timing margins.
// NOP count is intentionally fixed and lightweight.
static void flash_delay_cycles(void)
{
    __asm__ volatile(
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        :
        :
        : "memory");
}

// Lock FMC write-protected configuration path.
static void flash_lock(void)
{
    flash_delay_cycles();
    FMC->CFG2 = 0u;
}

// Unlock FMC write-protected configuration path using device key.
static void flash_unlock(void)
{
    FMC->CFG2 = FMC_CFG2_UNLOCK_KEY;
    flash_delay_cycles();
}

// Clear flash cache through ROM routine so subsequent read/verify observes
// newly programmed data.
static void cache_clear(void)
{
    IAP_Cache_Reset((FMC->CACHE | FMC_CACHE_CCLR_Msk), FLASH_KEY);
}

// Configure flash timing according to HCLK frequency.
// If clock is unknown (0), default to conservative 30 MHz profile.
static void flash_set_timing(uint32_t clk_hz)
{
    uint32_t clk_mhz;

    if (clk_hz == 0u)
    {
        clk_mhz = 30u;
    }
    else
    {
        clk_mhz = (clk_hz + 999999u) / 1000000u;
    }

    if (clk_mhz <= 30u)
    {
        (void)IAP_Flash_Param(0x8949u, 0x0FA1u, FLASH_KEY);
    }
    else if (clk_mhz <= 40u)
    {
        (void)IAP_Flash_Param(0x8A49u, 0x14A9u, FLASH_KEY);
    }
    else if (clk_mhz <= 80u)
    {
        (void)IAP_Flash_Param(0xD349u, 0x294Au, FLASH_KEY);
    }
    else if (clk_mhz <= 120u)
    {
        (void)IAP_Flash_Param(0x11C89u, 0x3D6Bu, FLASH_KEY);
    }
    else
    {
        (void)IAP_Flash_Param(0x16589u, 0x4C7Cu, FLASH_KEY);
    }
}

// Erase one sector at an already-aligned address.
// Returns 0 on success, 1 on parameter or IAP failure.
static int erase_sector_aligned(uint32_t adr)
{
    if (adr >= (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE))
    {
        return 1;
    }

    if ((adr & (FLASH_SECTOR_SIZE - 1u)) != 0u)
    {
        return 1;
    }

    flash_unlock();

    if (IAP_Flash_Erase(adr / FLASH_SECTOR_SIZE, FLASH_KEY) != 0)
    {
        // Keep lock/cache state consistent on failure path as well.
        flash_lock();
        cache_clear();
        return 1;
    }

    flash_lock();
    cache_clear();

    return 0;
}

// Program one aligned chunk.
// - adr and sz must be multiples of FLASH_PROG_UNIT (16 bytes)
// - src may be unaligned; data is staged into aligned g_write_words first
// - IAP count argument is in 16-byte units (word_count / 4)
static int write_aligned_blocks(uint32_t adr, const uint8_t *src, uint32_t sz)
{
    uint32_t word_count;

    if (((adr & (FLASH_PROG_UNIT - 1u)) != 0u) || ((sz & (FLASH_PROG_UNIT - 1u)) != 0u))
    {
        return 1;
    }

    word_count = sz / sizeof(uint32_t);
    byte_copy(g_write_words, src, word_count * sizeof(uint32_t));
    flash_unlock();
    
    if (IAP_Flash_Write(adr, (uint32_t)g_write_words, word_count / 4u, FLASH_KEY) != 0)
    {
        // Failure path performs local recovery for next operation.
        flash_lock();
        cache_clear();
        return 1;
    }
    
    flash_lock();

    return 0;
}

// FlashOS entry: initialization before erase/program operations.
// adr/fnc are part of FlashOS ABI and not needed by this implementation.
int Init(uint32_t adr __attribute__((unused)), uint32_t clk, uint32_t fnc __attribute__((unused)))
{
    flash_set_timing(clk);
    cache_clear();

    return 0;
}

// FlashOS entry: deinitialization hook (currently no-op).
int UnInit(uint32_t fnc __attribute__((unused)))
{
    return 0;
}

// FlashOS entry: erase one sector.
// This implementation enforces strict input validity:
// - address must be inside flash range
// - address must already be sector-aligned
int EraseSector(uint32_t adr)
{
    if (adr >= (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE))
    {
        return 1;
    }
    if ((adr & (FLASH_SECTOR_SIZE - 1u)) != 0u)
    {
        return 1;
    }

    return erase_sector_aligned(adr);
}

// FlashOS entry: full chip erase by walking all sectors linearly.
int EraseChip(void)
{
    uint32_t adr;

    for (adr = FLASH_BASE_ADDR; adr < (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE); adr += FLASH_SECTOR_SIZE)
    {
        if (erase_sector_aligned(adr) != 0)
        {
            return 1;
        }
    }
    return 0;
}

// FlashOS entry: program data starting at adr.
// Requirements:
// - adr and sz are 16-byte aligned
// - buf is non-null when sz > 0
//
// Data is split into up to 4 KB chunks to match staging buffer size.
// Cache is cleared once after all chunks complete for better throughput.
int ProgramPage(uint32_t adr, uint32_t sz, uint8_t *buf)
{
    uint32_t cur_adr = adr;
    uint32_t remaining = sz;
    uint8_t *cur_buf = buf;
    uint32_t chunk_size;

    if ((sz == 0u) || (buf == (void *)0))
    {
        return 0;
    }

    if (((adr & (FLASH_PROG_UNIT - 1u)) != 0u) || ((sz & (FLASH_PROG_UNIT - 1u)) != 0u))
    {
        return 1;
    }

    chunk_size = sizeof(g_write_words);

    while (remaining > 0u)
    {
        uint32_t cur_chunk = remaining;

        if (cur_chunk > chunk_size)
        {
            cur_chunk = chunk_size;
        }

        if (write_aligned_blocks(cur_adr, cur_buf, cur_chunk) != 0)
        {
            return 1;
        }

        cur_adr += cur_chunk;
        cur_buf += cur_chunk;
        remaining -= cur_chunk;
    }

    // Ensure subsequent verify sees fresh flash contents.
    cache_clear();

    return 0;
}

// FlashOS entry: verify programmed bytes against provided buffer.
// Returns first failing address, or adr + sz when all bytes match.
uint32_t Verify(uint32_t adr, uint32_t sz, uint8_t *buf)
{
    uint32_t i;

    for (i = 0; i < sz; i++)
    {
        if (*((volatile uint8_t *)(adr + i)) != buf[i])
        {
            return (adr + i);
        }
    }

    return (adr + sz);
}
