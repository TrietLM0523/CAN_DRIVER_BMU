#include "cmu_i2c.h"
#include "cell_adc.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum {
    I2C_TIMEOUT_MS = 5,
    SHT35_PERIOD_MS = 100, /* Fast local overtemperature alarm; periodic CAN ENV remains 500 ms. */
    SHT35_MEASURE_MS = 17,
    OLED_STARTUP_MS = 20,
    OLED_RETRY_MS = 1000,
    OLED_WIDTH = 128,
    OLED_PAGES = 8,
    OLED_CHUNK_BYTES = 16
};

typedef enum {
    OLED_INIT,
    OLED_WINDOW,
    OLED_PIXELS,
    OLED_ENABLE,
    OLED_IDLE
} OledPhase;

static I2C_HandleTypeDef *bus;
static CmuEnvSample env;
static uint32_t measurement_started_ms;
static uint32_t conversion_started_ms;
static bool sht35_converting;

static OledPhase oled_phase;
static bool oled_first_frame;
static bool oled_dirty;
static bool bmu_fresh;
static uint8_t bmu_state, bmu_flags;
static uint8_t balance_mask;
static uint32_t oled_wait_since_ms;
static uint32_t oled_wait_ms;
static uint16_t oled_offset;
static uint16_t oled_limit;
static uint8_t oled_text[OLED_WIDTH * OLED_PAGES];

static bool elapsed(uint32_t now, uint32_t since, uint32_t interval)
{
    return (uint32_t)(now - since) >= interval;
}

static uint8_t sht35_crc(const uint8_t *word)
{
    uint8_t crc = 0xFFu;
    for (unsigned byte = 0; byte < 2u; ++byte) {
        crc ^= word[byte];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            unsigned shifted = (unsigned)crc << 1;
            if ((crc & 0x80u) != 0u) {
                shifted ^= 0x31u;
            }
            crc = (uint8_t)shifted;
        }
    }
    return crc;
}

static void sht35_read_result(void)
{
    uint8_t data[6];
    if (HAL_I2C_Master_Receive(bus, (uint16_t)(CMU_SHT35_ADDR << 1),
                               data, sizeof data, I2C_TIMEOUT_MS) != HAL_OK) {
        env.status = CMU_ENV_I2C_ERROR;
    } else if (sht35_crc(data) != data[2] || sht35_crc(data + 3) != data[5]) {
        env.status = CMU_ENV_CRC_ERROR;
        if (env.crc_errors < UINT8_MAX) ++env.crc_errors;
    } else {
        uint32_t raw_t = ((uint32_t)data[0] << 8) | data[1];
        uint32_t raw_rh = ((uint32_t)data[3] << 8) | data[4];
        int32_t scaled_t = (int32_t)((17500u * raw_t + 32767u) / 65535u);
        env.temperature_centi_c = (int16_t)(scaled_t - 4500);
        env.humidity_centi_pct =
            (uint16_t)((10000u * raw_rh + 32767u) / 65535u);
        env.updated_ms = HAL_GetTick();
        env.status = CMU_ENV_OK;
    }
    oled_dirty = true;
}

/* Return true when this call has already used the I2C bus. */
static bool sht35_step(uint32_t now)
{
    if (sht35_converting) {
        if (!elapsed(now, conversion_started_ms, SHT35_MEASURE_MS)) {
            return false;
        }
        sht35_converting = false;
        sht35_read_result();
        return true;
    }

    if (!elapsed(now, measurement_started_ms, SHT35_PERIOD_MS)) {
        return false;
    }

    uint8_t command[] = {0x24, 0x00}; /* High repeatability, no clock stretching. */
    measurement_started_ms = now;
    if (HAL_I2C_Master_Transmit(bus, (uint16_t)(CMU_SHT35_ADDR << 1),
                                command, sizeof command, I2C_TIMEOUT_MS) == HAL_OK) {
        conversion_started_ms = HAL_GetTick();
        sht35_converting = true;
    } else {
        env.status = CMU_ENV_I2C_ERROR;
        oled_dirty = true;
    }
    return true;
}

static void oled_draw_line(unsigned first_page, const char *message, unsigned scale)
{
    static const uint8_t digits[10][5] = {
        {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00},
        {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4B, 0x31},
        {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
        {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
        {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1E}
    };
    static const struct {
        char character;
        uint8_t columns[5];
    } symbols[] = {
        {'S', {0x46, 0x49, 0x49, 0x49, 0x31}},
        {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
        {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}},
        {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
        {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
        {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}},
        {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
        {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}},
        {'W', {0x7F, 0x20, 0x18, 0x20, 0x7F}},
        {'N', {0x7F, 0x02, 0x04, 0x08, 0x7F}},
        {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}},
        {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
        {'*', {0x14, 0x08, 0x3E, 0x08, 0x14}},
        {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
        {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
        {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
        {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
        {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}},
        {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
        {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
        {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
        {'Y', {0x03, 0x04, 0x78, 0x04, 0x03}},
        {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}},
        {'%', {0x63, 0x13, 0x08, 0x64, 0x63}},
        {'.', {0x00, 0x60, 0x60, 0x00, 0x00}},
        {'-', {0x08, 0x08, 0x08, 0x08, 0x08}}
    };
    uint8_t *top = oled_text + first_page * OLED_WIDTH;
    uint8_t *bottom = top + OLED_WIDTH;

    for (unsigned x = 0; *message != '\0' && x + 6u * scale <= OLED_WIDTH;
         x += 6u * scale, ++message) {
        const uint8_t *glyph = NULL;
        if (*message >= '0' && *message <= '9') {
            glyph = digits[*message - '0'];
        } else {
            for (unsigned i = 0; i < sizeof symbols / sizeof symbols[0]; ++i) {
                if (symbols[i].character == *message) {
                    glyph = symbols[i].columns;
                    break;
                }
            }
        }
        if (glyph == NULL) {
            continue; /* Space or unsupported glyph. */
        }

        for (unsigned col = 0; col < 5u; ++col) {
            if (scale == 1u) {
                top[x + col] = glyph[col];
                continue;
            }
            uint16_t doubled = 0;
            for (unsigned bit = 0; bit < 7u; ++bit) {
                if ((glyph[col] & (1u << bit)) != 0u) {
                    doubled |= (uint16_t)(3u << (2u * bit));
                }
            }
            unsigned left = x + col * 2u;
            top[left] = (uint8_t)doubled;
            top[left + 1u] = top[left];
            bottom[left] = (uint8_t)(doubled >> 8);
            bottom[left + 1u] = bottom[left];
        }
    }
}

static void oled_render(void)
{
    memset(oled_text, 0, sizeof oled_text);
    char line[24];
    const char *reason = "";
    if (bmu_flags & WARN_E2E) reason = "E2E";
    else if (bmu_flags & WARN_CAN) reason = "CAN";
    else if (bmu_flags & WARN_SENSOR) reason = "SENSOR";
    else if (bmu_flags & WARN_HOT) reason = "HOT";
    else if (bmu_flags & WARN_HIGH) reason = "HIGH V";
    else if (bmu_flags & WARN_LOW) reason = "LOW V";
    else if (bmu_flags & WARN_DEW) reason = "DEW";
    else if (bmu_flags & WARN_BALANCE) reason = "BALANCE";
    static const char *const states[] = {"INIT","CHECK","STANDBY","PRECHARGE","ACTIVE","WARNING","FAULT"};
    const char *state = bmu_state <= BMU_FAULT ? states[bmu_state] : "WAIT";
    if (bmu_flags && bmu_state != BMU_FAULT) state = "WARNING";
    (void)snprintf(line, sizeof line, "%s %s", state, reason);
    oled_draw_line(4, bmu_fresh ? line : "CAN LOST", 1);
    const char *contact = !bmu_fresh ? "UNKNOWN" :
        (bmu_state == BMU_ACTIVE || bmu_state == BMU_WARNING ? "CLOSED" : "OPEN");
    (void)snprintf(line, sizeof line, "%s  SIM RELAY %s", CellSource ? "SIM" : "ADC", contact);
    oled_draw_line(5, line, 1);
    if (CmuCells.valid || CellSource) {
        for (unsigned i = 0; i < CELL_COUNT; i += 2u) {
            unsigned a = CellTxMv[i], b = CellTxMv[i + 1u];
            (void)snprintf(line, sizeof line, "C%u%c%u.%03uV  C%u%c%u.%03uV",
                           i + 1u, balance_mask & (1u<<i) ? '*' : ' ', a/1000u, a%1000u,
                           i + 2u, balance_mask & (2u<<i) ? '*' : ' ', b/1000u, b%1000u);
            oled_draw_line(6u + i / 2u, line, 1);
        }
    } else if (CmuCells.active) {
        oled_draw_line(6, "ADC ERR", 1);
    }
    if (env.status != CMU_ENV_OK) {
        oled_draw_line(0, "SHT35", 2);
        switch (env.status) {
        case CMU_ENV_I2C_ERROR: oled_draw_line(2, "I2C ERR", 2); break;
        case CMU_ENV_CRC_ERROR: oled_draw_line(2, "CRC ERR", 2); break;
        default:                oled_draw_line(2, "WAIT", 2);    break;
        }
        return;
    }

    int t = env.temperature_centi_c;
    unsigned magnitude = (unsigned)(t < 0 ? -t : t);
    unsigned rh = env.humidity_centi_pct;
    (void)snprintf(line, sizeof line, "T %s%u.%02uC",
                   t < 0 ? "-" : "", magnitude / 100u, magnitude % 100u);
    oled_draw_line(0, line, 2);
    (void)snprintf(line, sizeof line, "RH %u.%02u%%", rh / 100u, rh % 100u);
    oled_draw_line(2, line, 2);
}

static bool oled_send(uint8_t *packet, uint16_t length)
{
    if (HAL_I2C_Master_Transmit(bus, (uint16_t)(CMU_SSD1306_ADDR << 1),
                                packet, length, I2C_TIMEOUT_MS) == HAL_OK) {
        return true;
    }

    oled_first_frame = true;
    oled_phase = OLED_INIT;
    oled_wait_since_ms = HAL_GetTick();
    oled_wait_ms = OLED_RETRY_MS;
    return false;
}

static void oled_step(uint32_t now)
{
    switch (oled_phase) {
    case OLED_INIT: {
        if (!elapsed(now, oled_wait_since_ms, oled_wait_ms)) {
            return;
        }
        uint8_t init[] = {
            0x00,             /* I2C command stream. */
            0xAE,             /* Display off while controller RAM is being cleared. */
            0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
            0x8D, 0x14,       /* Internal charge pump. */
            0x20, 0x00,       /* Horizontal addressing mode. */
            0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x7F,
            0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E
        };
        if (oled_send(init, sizeof init)) {
            oled_phase = OLED_WINDOW;
        }
        break;
    }
    case OLED_IDLE:
        if (!oled_dirty) {
            break;
        }
        oled_phase = OLED_WINDOW;
        /* fall through */
    case OLED_WINDOW: {
        uint8_t window[] = {0x00, 0x21, 0, OLED_WIDTH - 1u,
                            0x22, 0, OLED_PAGES - 1u};
        oled_render();
        oled_dirty = false;
        if (oled_send(window, sizeof window)) {
            oled_offset = 0;
            oled_limit = sizeof oled_text;
            oled_phase = OLED_PIXELS;
        }
        break;
    }
    case OLED_PIXELS: {
        uint8_t packet[1 + OLED_CHUNK_BYTES] = {0x40};
        if (oled_offset < sizeof oled_text) {
            memcpy(packet + 1, oled_text + oled_offset, OLED_CHUNK_BYTES);
        }
        if (oled_send(packet, sizeof packet)) {
            oled_offset += OLED_CHUNK_BYTES;
            if (oled_offset == oled_limit) {
                oled_phase = oled_first_frame ? OLED_ENABLE : OLED_IDLE;
            }
        }
        break;
    }
    case OLED_ENABLE: {
        uint8_t on[] = {0x00, 0xAF};
        if (oled_send(on, sizeof on)) {
            oled_first_frame = false;
            oled_phase = OLED_IDLE;
        }
        break;
    }
    }
}

void CmuI2c_Init(I2C_HandleTypeDef *i2c)
{
    bus = i2c;
    env = (CmuEnvSample){.status = CMU_ENV_WAITING};
    uint32_t now = HAL_GetTick();
    measurement_started_ms = now - SHT35_PERIOD_MS;
    sht35_converting = false;
    oled_phase = OLED_INIT;
    oled_first_frame = true;
    oled_dirty = true;
    oled_wait_since_ms = now;
    bmu_fresh = false;
    oled_wait_ms = OLED_STARTUP_MS;
}

void CmuI2c_Task(void)
{
    if (bus == NULL) {
        return;
    }

    uint32_t now = HAL_GetTick();
    if (!sht35_step(now)) {
        oled_step(now);
    }
}

void CmuI2c_SetStatus(bool fresh, uint8_t state, uint8_t flags, uint8_t balanceMask)
{
    if (!fresh || (state != BMU_WARNING && state != BMU_ACTIVE)) balanceMask = 0;
    if (bmu_fresh != fresh || bmu_state != state || bmu_flags != flags || balance_mask != balanceMask) {
        balance_mask = balanceMask;
        bmu_fresh = fresh;
        bmu_state = state;
        bmu_flags = flags;
        oled_dirty = true;
    }
}

const CmuEnvSample *CmuI2c_GetEnv(void)
{
    return &env;
}
